# /// script
# requires-python = ">=3.11"
# dependencies = ["cryptography>=42", "pyserial==3.5"]
# ///
"""Read the foreground sleep counters on a paired InkCard. No writes."""
import json
import struct
import sys


def parse(raw: bytes) -> dict:
    if len(raw) != 192 or raw[:5] != bytes([68, 0, 17, 1, 1]):
        raise ValueError("未收到休眠统计，请使用 4.0.17 或更新的显示固件。")
    if raw[5] > 2 or raw[6] > 1 or raw[7] > 1 or raw[44] > 4 or raw[45] > 1:
        raise ValueError("无法识别省电模式。")
    period = None
    if raw[46] == 1:
        if raw[47] > 2:
            raise ValueError("无法识别电池统计区间。")
        if raw[47]:
            times = struct.unpack_from("<10Q", raw, 48)
            total = sum(times[:7])
            if max(times[7:]) > total or total > 2**53 - 1:
                raise ValueError("电池统计超过了记录时长。")
            period = {
                "ongoing": raw[47] == 1,
                "total_ms": total,
                "mode_ms": dict(zip(
                    ("regular", "eco", "stable", "tracking", "reserve", "other", "reading"),
                    times[:7], strict=True,
                )),
                "wifi_requested_ms": times[7],
                "drive_ms": times[8],
                "sleep_allowed_ms": times[9],
                "activations": struct.unpack_from("<I", raw, 128)[0],
            }
    values = struct.unpack_from("<5IQII", raw, 8)
    wake = None
    if raw[132:136] == b"WAK1":
        wake = dict(zip((
            "key_irqs", "actions", "level_edges", "usb_irqs",
            "samples", "timing_warnings", "max_late_ms",
            "battery_samples", "battery_timing_warnings", "battery_max_late_ms",
            "battery_actions",
        ), struct.unpack_from("<11I", raw, 136), strict=True))
    return {
        "since_boot": wake,
        "battery_period": period,
        "mode": ("节能监测", "持续联网", "长时阅读")[raw[5]],
        "display": ("常规", "节能", "稳定", "变化跟随", "低电量")[raw[44]],
        "reserve": bool(raw[45]),
        "slow_refresh": bool(raw[6]), "monitor_suspended": bool(raw[7]),
        "votes": values[0], "setup_aborted": values[1], "rtc_events": values[2],
        "last_ms": values[3], "longest_ms": values[4], "voted_ms": values[5],
        "uptime_ms_32": values[6], "usb_present": bool(values[7] & 1),
    }


def main() -> int:
    from jukebox import adapter, load_identity, usb_command, Failure
    from cryptography.exceptions import InvalidTag
    try:
        port = adapter()
        if not port:
            raise ValueError("没有找到已登记的卡片 USB 接口。")
        raw = usb_command(port, load_identity(create=False), bytes([68, 17]).ljust(192, b"\0"))
        print(json.dumps(parse(raw), ensure_ascii=False, indent=2))
    except (Failure, OSError, ValueError, InvalidTag) as exc:
        print(f"未读取到统计。{exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
