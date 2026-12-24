# /// script
# requires-python = ">=3.11"
# dependencies = ["cryptography>=42", "pyserial==3.5"]
# ///
"""Inspect local Home Assistant values without enabling advertising or saving data."""
from importlib import util
import json
from pathlib import Path
import sys
from uuid import UUID


def protocol():
    file = Path(__file__).resolve().parents[2] / "custom_components" / "inkcard" / "protocol.py"
    spec = util.spec_from_file_location("inkcard_preview", file)
    wire = util.module_from_spec(spec)
    sys.modules[spec.name] = wire
    spec.loader.exec_module(wire)
    return wire


def decode(raw, wire):
    if len(raw) != 192 or raw[0] != 68 or raw[2:4] != bytes([18, 1]):
        raise ValueError("设备回包格式不正确。")
    if raw[1] == 1:
        raise ValueError("暂时没有可用的环境数据，请等待采样恢复。")
    if raw[1] or raw[4] != 1 or raw[5] > 2 or raw[6:8] != bytes([3, 31]):
        raise ValueError("请连接已配对的 USB 设备，使用 4.0.17 或更新的显示固件。")
    serial = int.from_bytes(raw[8:12], "little")
    age = int.from_bytes(raw[12:16], "little")
    if not serial or age > 15000:
        raise ValueError("样本已过期。")
    fields, payloads = {}, []
    for i in range(3):
        ad = raw[16+i*31:47+i*31]
        if ad[:5] != bytes([2, 1, 6, 27, 33]) or str(UUID(bytes=ad[5:21][::-1])) != wire.SERVICE_UUID:
            raise ValueError("广播头校验失败。")
        packet = wire.parse(ad[21:])
        if packet is None or packet.page != i or packet.sequence != ((serial*3+i) & 255):
            raise ValueError("分帧或数值校验失败。")
        fields.update(packet.fields)
        payloads.append(ad[21:])
    return fields, payloads


def main():
    from jukebox import adapter, load_identity, usb_command, Failure
    from cryptography.exceptions import InvalidTag
    try:
        port = adapter()
        if not port:
            raise ValueError("没有找到已登记的卡片 USB 接口。")
        raw = usb_command(port, load_identity(create=False), bytes([68, 18]).ljust(192, b"\0"))
        fields, _ = decode(raw, protocol())
        print("USB 预览，广播设置未改。空值表示本次无有效读数。")
        print(json.dumps(fields, ensure_ascii=False, indent=2))
    except (Failure, OSError, ValueError, InvalidTag) as exc:
        print(f"预览失败。{exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
