# /// script
# requires-python = ">=3.11"
# dependencies = ["cryptography>=42", "pyserial==3.5"]
# ///
"""PCB1 TF supply check. USB only. With no flags just report the current state."""
import argparse
import sys


def decode(raw, op):
    if len(raw) != 192 or raw[:1] != b"D" or raw[2:4] != bytes([op, 1]):
        raise ValueError("设备回包格式不正确。")
    if raw[1]:
        raise ValueError({
            1: "设备忙，请等任务完成并回到空气主页。",
            8: "供电条件不满足，或引脚没有稳定拉高。请先移开表笔。",
            14: "此功能需要 USB 连接和 4.0.12 或更新的固件。",
        }.get(raw[1], f"设备返回错误 {raw[1]}。"))
    return raw


def measure(send, action):
    """One edge per explicit invocation. Never repeat a start, even on timeout."""
    mode = {"off": 0, "empty": 1, "loaded": 1, "status": 2}[action]
    if mode == 1:
        state = decode(send(b"D".ljust(192, b"\0")), 0)
        version = int.from_bytes(state[4:8], "little")
        if not 0x4000C <= version < 0x50000:
            raise ValueError("请先核对固件，工具支持 4.0.12 起的 4.x 版本。")
        if not state[20] & 1 or state[64:66] != bytes(2) or state[16] & 192 or state[79] == 1:
            raise ValueError("请确认 USB 供电，停止采集，在空气主页重试。")
        if bool(state[20] & 8) != (action == "loaded"):
            raise ValueError("卡槽与指定状态不一致。请勿带电拔插。")
    request = (bytes([68, 14, mode, 0]) + b"TF-RAIL1").ljust(192, b"\0")
    a = decode(send(request), 14)
    left = int.from_bytes(a[8:12], "little")
    if (a[4] > 1 or a[5] > 1 or bool(a[4]) != bool(left) or left > 60000
            or (mode == 0 and left) or (mode == 1 and not left)):
        raise ValueError("未确认测试状态。请移开表笔，等待绿灯熄灭后查状态。")
    if mode == 1 and bool(a[5]) != (action == "loaded"):
        # The socket changed between preflight and the command. Send only
        # a stop, never a second start. Report a missing stop reply normally.
        measure(send, "off")
        raise ValueError("卡槽状态刚刚改变，已提前结束。请先移开表笔。")
    return bool(a[5]), left


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    choices = parser.add_mutually_exclusive_group()
    choices.add_argument("--empty", action="store_true", help="空槽供电，最多 60 秒")
    choices.add_argument("--loaded", action="store_true", help="已插卡供电，最多 60 秒")
    choices.add_argument("--off", action="store_true", help="提前结束诊断")
    args = parser.parse_args()
    action = next((k for k, v in vars(args).items() if v), "status")
    from jukebox import adapter, load_identity, usb_command, Failure
    from cryptography.exceptions import InvalidTag
    try:
        port = adapter()
        if not port:
            raise ValueError("没有找到已登记的卡片 USB 接口。")
        key = load_identity(create=False)
        inserted, left = measure(lambda q: usb_command(port, key, q), action)
    except (Failure, OSError, ValueError, InvalidTag) as e:
        print(f"无法确认供电状态。{e} 请先移开表笔，不要带电拔插。", file=sys.stderr)
        return 1
    print("检测到卡。" if inserted else "空槽。", end="")
    if left:
        print(f"限时供电中，剩余约 {(left + 999) // 1000} 秒。只用直流电压档。绿灯灭后停止。")
    else:
        print("限时供电已关闭。正常读写时仍会自动上电。")
    return 0


if __name__ == "__main__":
    sys.exit(main())
