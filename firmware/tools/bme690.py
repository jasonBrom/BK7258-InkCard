# /// script
# requires-python = ">=3.11"
# dependencies = ["cryptography>=42", "pyserial==3.5"]
# ///
"""Read InkCard environment status, or request one local HP-354 scan."""
import argparse,json,struct,time,sys
from jukebox import adapter,usb_command,load_identity

KEYS=("ticket fresh serial published_ms env_valid temp_centi rh_centi pressure_pa gas_ohm "
      "iaq_x10 accuracy tvoc_eq_ppb tvoc_accuracy stabilized run_in restored odor_state "
      "gas_change_x1000 change_limit_x1000 events scan_state complete rejected usable "
      "reference channel error votes").split()
STATES=("等待","扫描中","识别完成","模型读取失败","模型格式异常","配置无效","曲线不匹配",
        "传感器异常","缺少完整轮次","未能确认","电量不足","已取消","采集完成")
ODOR=("等待读数","学习背景","接近背景","变化待确认","气阻下降","气阻上升","温湿度波动","回到背景")
def decode(buf):
    if len(buf)!=192 or buf[0]!=ord("A") or buf[2]!=2:raise RuntimeError("需要 InkCard 2.0 监测固件")
    v=dict(zip(KEYS,struct.unpack_from("<28i",buf,4),strict=True))
    for k in ("ticket","serial","published_ms","events"):v[k]&=0xffffffff
    v.update(status=buf[1],can_scan=bool(buf[3]),capture_max=buf[188],capture_goal=buf[189],capture_tag=buf[190],gas_profile=list(struct.unpack_from("<10I",buf,116)))
    if not 0<=v["scan_state"]<len(STATES) or not 0<=v["odor_state"]<len(ODOR):
        raise RuntimeError("状态格式错误")
    v["scan"]=STATES[v["scan_state"]]
    v["odor"]=ODOR[v["odor_state"]]
    v["result"]=buf[156:188].split(b"\0",1)[0].decode("utf8") if v["scan_state"]==2 else None
    v["iaq"]=v["iaq_x10"]/10 if v["iaq_x10"]>=0 else None
    if v["tvoc_eq_ppb"]<0:v["tvoc_eq_ppb"]=None
    return v
def request(scan=False):
    port=adapter()
    if not port:raise RuntimeError("未找到已配对的卡片 USB 接口")
    return decode(usb_command(port,load_identity(),b"A"+bytes([int(scan)])+bytes(190)))
def output(v):print(json.dumps(v,ensure_ascii=False),flush=True)
def main():
    p=argparse.ArgumentParser(description="读取空气质量和最近一次气味扫描，仅读已配对 USB")
    p.add_argument("--scan",action="store_true",help="在空气主页启动一次十步识别，暂时中断 IAQ")
    p.add_argument("--wait",action="store_true",help="等待本次扫描完成")
    a=p.parse_args()
    if a.wait and not a.scan:p.error("--wait requires --scan")
    first=request(a.scan);output(first)
    if first["status"]:return 1
    if not a.wait:return 0
    until=time.monotonic()+112
    last=(-1,-1)
    while time.monotonic()<until:
        time.sleep(2.5)
        v=request()
        if v["ticket"]==first["ticket"]:continue
        state=v["scan_state"],v["complete"]
        if state!=last:output(v);last=state
        if state[0]>1:return 0 if state[0]==2 else 2
    raise RuntimeError("十步识别没有及时返回结果")
if __name__=="__main__":
    try:raise SystemExit(main())
    except Exception as e:print(str(e),file=sys.stderr);raise SystemExit(1)
