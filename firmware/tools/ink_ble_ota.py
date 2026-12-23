"""Paired InkCard Bluetooth OTA. No network, COM port or implicit install."""
import argparse
import asyncio
import secrets
import struct
import sys
import time
from pathlib import Path

from cryptography.exceptions import InvalidTag
from ink_ota import BLOCK, ROOT, Problem, load_bundle, manifest, need, result, version
from jukebox import Failure, load_identity, seal

SERVICE = "52a80000-6386-45a5-94a2-a768b77e55b1"
CHANNEL = "52a80008-6386-45a5-94a2-a768b77e55b1"
FIRST = 0x040003


class Transport:
    """Keep 18-byte management records. Only authenticated U requests open
    the larger, explicitly addressed lane. A read fence after each 4 KiB
    reports a contiguous prefix. Replays transmit identical ciphertext.
    """
    def __init__(self, device, handle, reliable=False):
        self.device = device
        self.handle = handle
        self.ident = secrets.randbelow(255) + 1
        self.response = reliable or "write-without-response" not in handle.properties
        self.width = min(244, device.mtu_size - 3)
        if not self.response:
            self.width = min(self.width, handle.max_write_without_response_size)
        need(self.width >= 20, "蓝牙 MTU 太小")
        self.saved = None
        self.retries = 0

    async def control(self, data):
        for pos in range(0, len(data), 18):
            packet = bytes((self.ident, pos // 18)) + data[pos:pos+18]
            await asyncio.wait_for(self.device.write_gatt_char(self.handle, packet, response=True), 10)

    async def read(self, end):
        remaining = end - time.monotonic()
        need(remaining > 0, "等待蓝牙响应超时")
        if self.saved is not None:
            part, self.saved = self.saved, None
            return part
        return bytes(await asyncio.wait_for(
            self.device.read_gatt_char(self.handle, use_cached=False), remaining))

    async def receive(self, length, timeout=15, *, opening=False):
        data = bytearray()
        end = time.monotonic() + timeout
        while len(data) < length:
            part = await self.read(end)
            # 4.0.3–5 can expose block zero before the opening receipt
            # is ready. Wait only for this exact, empty progress marker.
            early = opening and not data and part == struct.pack("<BBBBHH", 0, 85, self.ident, 1, 0, 0)
            if early or part in (b"", b"\0\0"):
                await asyncio.sleep(0.025)
                continue
            need(part[:2] == bytes((self.ident, len(data)//18)) and
                 len(part) == min(20, length-len(data)+2), "蓝牙响应顺序或长度有误")
            data.extend(part[2:])
        return bytes(data)

    async def exchange(self, key, command):
        self.ident = self.ident % 255 + 1
        await self.control(b"ICM1")
        cipher, packet = seal(key, await self.receive(69), command)
        await self.control(packet)
        return cipher

    async def status(self, key):
        cipher = await self.exchange(key, b"D".ljust(192, b"\0"))
        response = cipher.decrypt(b"S" + bytes(11), await self.receive(208), None)
        need(response[:4] == b"D\0\0\1", "请回到空气主页，等待卡片空闲")
        return dict(version=int.from_bytes(response[4:8], "little"),
                    external=bool(response[20] & 1),
                    idle=response[64:66] == bytes(2) and not response[16] & 192 and response[79] != 1)

    async def block(self, seq, ciphertext, last):
        pos = retries = 0
        end = time.monotonic() + 42
        width = self.width - 6
        while True:
            while pos < len(ciphertext):
                data = ciphertext[pos:pos+width]
                packet = struct.pack("<BBHH", 0, self.ident, seq, pos) + data
                await asyncio.wait_for(self.device.write_gatt_char(
                    self.handle, packet, response=self.response), 10)
                pos += len(data)
            reply = await self.read(end)
            if reply in (b"", b"\0\0"):
                await asyncio.sleep(.012)
                continue
            if reply[0] == self.ident:
                # Final phase or an early, authenticated error.
                self.saved = reply
                return True
            need(len(reply) == 8 and reply[:4] == bytes((0, 85, self.ident, 1)),
                 "升级进度应答无效")
            index, have = struct.unpack_from("<HH", reply, 4)
            if index == seq + 1 and have == 0 and not last:
                return False
            need(index == seq and have <= pos, "蓝牙分块序号不一致")
            if have == len(ciphertext):
                await asyncio.sleep(.008)
                continue
            retries += 1
            self.retries += 1
            need(retries <= 12, "蓝牙连续丢包，请靠近卡片或使用 --reliable 重试")
            pos = have
            if retries >= 3:
                self.response = True
                width = min(width, 14)
            await asyncio.sleep(.02)

    async def update(self, key, op, target, image, progress=None):
        need(op in (1, 2), "升级模式有误")
        raw, digest = manifest(op, target, image)
        cipher = await self.exchange(key, raw)

        async def stage(i, timeout=15):
            reply = cipher.decrypt(bytes((82, i)) + bytes(10), await self.receive(48, timeout, opening=i == 0), None)
            return result(reply, i, len(image))

        info = await stage(0)
        need(info["version"] >= FIRST, "蓝牙 OTA 需要 4.0.3 及以上固件")
        if op == 2:
            need(info["external"] and target > info["version"], "请接外部供电并选择更高版本")
        for at in range(0, len(image), BLOCK):
            part = image[at:at+BLOCK]
            end = at + len(part)
            data = cipher.encrypt(b"D"+bytes(7)+struct.pack("!I", at), part, None)
            try:
                early = await self.block(at//BLOCK, data, end == len(image))
            except Problem:
                raise
            except Exception as exc:
                # The installation acknowledgement is a separate message
                # below. A dropped data block cannot have sent it.
                raise Problem(f"蓝牙分块传输中断，已确认 {at}/{len(image)} 字节。"
                              "未发送安装确认。请检查供电与蓝牙连接后重新传包。") from exc
            if early:
                info = await stage(1)
                need(end == len(image), "蓝牙传输提前结束")
            if progress is not None:
                progress(end, len(image), self.retries)
        need(early, "未收到整包校验回执")
        if op == 1:
            return info
        need(info["external"] and target > info["version"], "安装前供电或版本发生变化")
        try:
            await self.control(cipher.encrypt(b"A"+bytes(11), digest, None))
            return await stage(2, 240)
        except Exception as exc:
            raise Problem("已尝试提交安装。请保持供电，检查启动版本，勿重复提交。"
                          + (str(exc) if isinstance(exc, Problem) else "")) from exc


async def run(args):
    from bleak import BleakClient, BleakScanner
    key = load_identity()
    if not args.status:
        target, image = load_bundle(args.bundle)
        need(not args.install or args.install == version(target), "指定的安装版本与包不符")
    print("等待已配对卡片开启蓝牙管理…", flush=True)
    device = await BleakScanner.find_device_by_filter(
        lambda d, a: SERVICE in a.service_uuids and a.local_name == "InkCard" and
        (not args.device or d.address.casefold() == args.device.casefold()),
        timeout=20, service_uuids=[SERVICE])
    need(device is not None, "未发现 InkCard，请在卡片上开启蓝牙管理")
    async with BleakClient(device, services=[SERVICE], timeout=18,
                           winrt={"use_cached_services": False}) as client:
        handle = client.services.get_characteristic(CHANNEL)
        need(handle is not None, "缺少设备管理服务")
        link = Transport(client, handle, args.reliable)
        info = await link.status(key)
        print("运行", version(info["version"]), "外部供电" if info["external"] else "电池",
              "每包", link.width, "字节", "逐包确认" if link.response else "分块确认", flush=True)
        if args.status:
            return
        need(info["version"] >= FIRST, "这版卡片仅支持 Wi-Fi OTA，请先通过 USB 或 Wi-Fi 更新到 4.0.3 以上")
        need(info["idle"], "请结束采集或播放，回到空气主页")
        if args.install:
            need(info["external"] and target > info["version"], "请接外部供电并选择更高版本")
        print("安装" if args.install else "仅试传", version(target), len(image), "字节", flush=True)
        start = time.monotonic()
        tick = -1

        def report(done, total, retry):
            nonlocal tick
            marker = done*20//total
            if marker > tick:
                tick = marker
                print(f"{100*done/total:.1f}%  {done} 字节  补传 {retry} 次  "
                      f"{time.monotonic()-start:.1f} 秒", flush=True)

        await link.update(key, 2 if args.install else 1, target, image, report)
        print("暂存区已回读。保持供电直到重启，再核对版本。" if args.install
              else "RAM 整包校验通过，未写 Flash，未重启。", flush=True)


def main():
    parser = argparse.ArgumentParser(description="InkCard 蓝牙升级。默认仅试传至 RAM。")
    parser.add_argument("--bundle", type=Path, default=ROOT/"bin/display/ota.json")
    parser.add_argument("--reliable", action="store_true", help="使用逐包写确认")
    parser.add_argument("--device", help="仅选择指定的 InkCard 蓝牙地址或系统设备 ID")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--status", action="store_true")
    group.add_argument("--install", metavar="版本号", help="明确安装新版本，例如 4.0.9")
    try:
        asyncio.run(run(parser.parse_args()))
    except (Failure, Problem, OSError, ValueError, KeyError, TypeError, InvalidTag) as exc:
        sys.exit(str(exc) or "请检查蓝牙、配对和设备管理窗口")
    except ImportError as exc:
        sys.exit("请安装 bleak、cryptography 和 pyserial。"+str(exc))
    except Exception as exc:
        sys.exit("蓝牙连接异常，请先检查卡片版本和管理窗口，再决定是否重试。"+type(exc).__name__)


if __name__ == "__main__":
    main()
