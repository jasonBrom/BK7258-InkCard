# /// script
# requires-python = ">=3.11"
# dependencies = ["cryptography>=42", "pyserial==3.5"]
# ///
"""通过已配对的 USB 读取 TF 目录。可选校验两份短日志，不写卡。"""
import argparse
import struct
import sys
import zlib

LOGS = {7: "AIR2.CSV", 8: "BADGE.CSV"}
LIMIT = 4096  # USB has one exchange per 176 bytes. Keep this check short.


def command(send, op, kind=0, pos=0, size=0, crc=0):
    if not (op in (0, 3, 10) and kind == 0 or op in (7, 8) and kind in LOGS):
        raise ValueError("只允许查看状态、目录和两份系统日志。")
    frame = struct.pack("<4BIII", 68, op, kind, 0, pos, size, crc).ljust(192, b"\0")
    data = send(frame)
    if len(data) != 192 or data[0] != 68 or data[2:4] != bytes([op, 1]):
        raise ValueError("设备回包不完整或命令不匹配。")
    if data[1]:
        if op == 3 and data[1] == 6 and data[88:91] == b"TF\x01":
            raise ValueError("检测到了卡，初始化命令连续超时。尚未读到分区。")
        raise ValueError({
            1: "卡片忙，请稍后重试。",
            3: "没有检测到卡。",
            4: "没有找到指定的日志。",
            6: "TF 读写失败，未确认具体原因。",
            7: "卡槽状态已改变，请重新检查。",
            15: "另一个客户端正在传输文件。",
        }.get(data[1], f"设备返回错误 {data[1]}。"))
    return data


def read_crc(send, kind, expected):
    if kind not in LOGS or not 0 < expected <= LIMIT:
        raise ValueError("只校验不超过 4 KiB 的短日志。")
    reply = command(send, 7, kind)
    try:
        size, crc = struct.unpack_from("<II", reply, 8)
        if size != expected:
            raise ValueError("日志大小已变化，可能刚追加了记录。请重新检查。")
        value = 0
        for pos in range(0, size, 176):
            packet = command(send, 8, kind, pos, size, crc)
            if struct.unpack_from("<III", packet, 4) != (pos, size, crc):
                raise ValueError("日志分块顺序或版本不一致。")
            value = zlib.crc32(packet[16:16 + min(size - pos, 176)], value)
        if value != crc:
            raise ValueError("日志传输校验失败。")
        return crc
    finally:
        command(send, 10)  # Release only the buffer from the successful GET.


def status(send):
    data = command(send, 0)
    version = int.from_bytes(data[4:8], "little")
    if not 0x40009 <= version < 0x50000:
        raise ValueError("请使用 4.0.9 或更新的 4.x 固件。")
    if not data[20] & 8:
        raise ValueError("未检测到卡。请完全断电后检查卡槽。")
    if not data[20] & 1 or data[64:66] != bytes(2) or data[16] & 192 or data[79] == 1:
        raise ValueError("请保持 USB 供电，等任务结束后回到空气主页。")
    return version, int.from_bytes(data[124:128], "little"), int.from_bytes(data[8:12], "little")


def inspect_tf(send, verify=False):
    version, epoch, sample = status(send)
    listing = command(send, 3)
    if int.from_bytes(listing[8:12], "little") != epoch:
        raise ValueError("读目录期间卡槽状态发生变化。")
    lines = ["卡片 %d.%d.%d 读目录成功。" % (version >> 16, version >> 8 & 255, version & 255)]
    for kind, name in LOGS.items():
        size = struct.unpack_from("<I", listing, 32 + kind * 4)[0]
        note = f"{size} B" if size else "空文件或尚未生成"
        if verify and size:
            if size > LIMIT:
                note += "，超过 4 KiB，跳过读取"
            else:
                note += f"，传输 CRC32 匹配 {read_crc(send, kind, size):08X}"
        lines.append(f"{name}  {note}")
    final = status(send)
    if final[:2] != (version, epoch) or final[2] < sample:
        raise ValueError("检查期间卡槽状态改变或板子重启，请重查。")
    return lines


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("--verify", action="store_true", help="读取不超过 4 KiB 的系统日志，核对 CRC32，不保存内容")
    args = parser.parse_args()
    import serial
    from cryptography.exceptions import InvalidTag
    from jukebox import adapter, load_identity, usb_exchange, Failure
    try:
        port = adapter()
        if not port:
            raise ValueError("未找到已登记的 USB 接口。")
        key = load_identity(create=False)
        link = serial.Serial(port=None, baudrate=115200, timeout=.15, write_timeout=1)
        link.port = port
        link.dtr = link.rts = False
        with link:
            lines = inspect_tf(lambda q: usb_exchange(link, key, q), args.verify)
    except (Failure, OSError, ValueError, InvalidTag) as e:
        print(f"检查未完成。{e}", file=sys.stderr)
        return 1
    print(*lines, sep="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
