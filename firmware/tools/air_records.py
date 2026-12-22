"""InkCard 2.0–3.0 LP UART records. Standard library only. IAQ accuracy=0 stays blank in exports."""
from pathlib import Path
from datetime import datetime
import statistics,json,sys,csv,zlib,re
from collections import Counter
import air_analysis,ambient_log

FIELDS=("serial uptime_ms duration_ms late_ms heater_c heater_ms raw_temp_centi raw_rh_centi "
        "pressure_pa gas_ohm adc gas_range flags gas_state temp_centi rh_centi iaq_x10 accuracy stabilized "
        "run_in tvoc_eq_ppb tvoc_accuracy tvoc_valid comp_x1000 comp_valid iaq_valid odor_state "
        "delta_x1000 threshold_x1000 baseline_x1000 events event_s generation restored save_errors control_code bsec_code").split()
ODORS=("等待读数","学习背景","接近背景","变化待确认","气阻下降","气阻上升","温湿度波动","回到背景")
assert len(FIELDS)==37
def parse(line):
    """Decode an AQ2= packet. The CRC spans exactly the 37 decimal fields."""
    nums=line.split("AQ2=",1)[-1].strip()
    body,check=nums.rsplit(",",1)
    if not check.isdecimal() or zlib.crc32(body.encode("ascii"))!=int(check):raise ValueError("CRC")
    r=dict(zip(FIELDS,map(int,body.split(",")),strict=True))
    if not (0<=r["accuracy"]<=3 and 0<=r["tvoc_accuracy"]<=3 and 0<=r["iaq_x10"]<=5000
            and 0<=r["odor_state"]<len(ODORS) and 0<=r["adc"]<=1024):raise ValueError("Range")
    if not all(r[k] in(0,1)for k in ("stabilized","run_in","tvoc_valid","comp_valid","iaq_valid","restored")):
        raise ValueError("Flag")
    if not (0<=r["serial"]<=0xffffffff and 0<=r["uptime_ms"]<=0xffffffff and
            0<=r["gas_range"]<=15 and 0<=r["flags"]<=255 and 0<=r["gas_state"]<=5):
        raise ValueError("Record range")
    gas=bool(r["gas_state"]==3 and r["flags"]&176==176 and 0<r["adc"]<1023 and 0<r["gas_ohm"]<=110000000)
    iaq=bool(gas and r["iaq_valid"] and r["accuracy"] and r["run_in"] and r["stabilized"] and r["bsec_code"]>=0)
    tvoc=bool(iaq and r["tvoc_valid"] and r["tvoc_accuracy"])
    if r["iaq_valid"] and not gas:raise ValueError("Gas gate")
    if gas and not (-4000<=r["raw_temp_centi"]<=8500 and 0<=r["raw_rh_centi"]<=10000
                    and 30000<=r["pressure_pa"]<=110000):
        raise ValueError("Environment")
    # LP reconditioning can have good raw resistance but *no* BSEC
    # environment result. Preserve the exact on-wire integers in CSV.
    # Derived charts and rollups deliberately leave a gap for those rows.
    paired=bool(gas and (r["iaq_valid"] or r["comp_valid"]) and r["bsec_code"]>=0 and
                -4000<=r["temp_centi"]<=8500 and 0<=r["rh_centi"]<=10000)
    r.update(climate_usable=int(paired),gas_usable=int(gas),iaq=r["iaq_x10"]/10 if iaq else None,
             tvoc=r["tvoc_eq_ppb"]if tvoc else None,odor=ODORS[r["odor_state"]],crc32=int(check))
    return r
def parse_equivalent(msg):
    """The *estimate* comes from an independent, CRC protected BSEC output."""
    m=re.fullmatch(r"AQE=([0-9]{1,10}),([0-9]{1,7}),([1-3]),([0-9]{1,10})",msg)
    if not m:raise ValueError("AQE format")
    seq,ppm,grade,crc=map(int,m.groups())
    if not(0<=seq<=0xffffffff and 1<=ppm<=1000000):raise ValueError("AQE range")
    if zlib.crc32(msg[4:].rsplit(",",1)[0].encode("ascii"))!=crc:raise ValueError("AQE CRC")
    return seq,ppm,grade
def load(paths,timing_path=None):
    paths=list(paths)
    if timing_path is not None and len(paths)!=1:raise ValueError("一个时序文件只能匹配一份原始记录")
    data=[]; bad=[]; side=[]
    for p in paths:
        first,begin=len(data),len(side)
        pending=None
        with Path(p).open(encoding="utf-8-sig")as f:
            for no,line in enumerate(f,1):
                stamp,_,msg=line.strip().partition(" ")
                # AQE precedes its own AQ2 on the UART. Never join a value
                # across a boot, file, lost packet, stale frame or unavailable IAQ.
                if msg.startswith("AQE="):
                    previous=pending
                    pending=None
                    try:
                        seq,ppm,grade=parse_equivalent(msg)
                        if previous and previous[0]==seq:raise ValueError("AQE duplicate")
                        pending=(seq,ppm,grade,datetime.fromisoformat(stamp))
                    except (ValueError,UnicodeError)as e:
                        bad.append(dict(file=Path(p).name,line=no,error=str(e)))
                    continue
                if msg.startswith(("OPEN","CLOSE","PORT_","INKCARD-","FAULT")):pending=None
                if not msg.startswith("AQ2="):
                    side.append((stamp,msg))
                    continue
                eq,pending=pending,None
                try:
                    ts=datetime.fromisoformat(stamp)
                    row=parse(msg)
                    row.update(eco2_ppm=None,eco2_accuracy=None)
                    if eq and eq[0]==row["serial"] and row["iaq"] is not None and ts.tzinfo==eq[3].tzinfo and 0<=(ts-eq[3]).total_seconds()<=2:
                        row.update(eco2_ppm=eq[1],eco2_accuracy=eq[2])
                    data.append(dict(utc=stamp,**row))
                except (ValueError,UnicodeError)as e:
                    bad.append(dict(file=Path(p).name,line=no,error=str(e)))
        for when,error in ambient_log.bind(data[first:],side[begin:],timing_path):
            bad.append(dict(file=Path(timing_path or p).name,line=when,error=error))
    return data,bad,side
def stats(vals):
    x=sorted(v for v in vals if v is not None)
    if not x:return dict(count=0)
    return dict(count=len(x),minimum=x[0],median=statistics.median(x),
                p95=x[round((len(x)-1)*.95)],maximum=x[-1],
                mean=round(statistics.mean(x),4))
def aggregate(data,bad,side):
    n=len(data)
    a=dict(records=n,corrupt=len(bad),fault_markers=sum(m=="FAULT" for _,m in side),
        offline=sum(m=='PORT_OFFLINE'for _,m in side),opens=sum(m=="OPEN" for _,m in side),
        boots=sum('INKCARD-BK' in m for _,m in side),
        epd_ok=sum(m=='EPD=OK' for _,m in side),epd_retry=sum(m=='EPD=RETRY' for _,m in side),
        air_write_errors=sum('AIR2.CSV' in m for _,m in side),
        tf_write_status=dict(Counter(m.split("=")[1]for _,m in side if m.startswith('TF_log='))),
        overflow=sum('overflow' in m for _,m in side))
    if not n:return a
    diff=[];missed=0;resets=0;gaps=[]
    for prior,r in zip(data,data[1:]):
        d=r["serial"]-prior["serial"]
        if d<=0:resets+=1;continue
        elapsed=(r["uptime_ms"]-prior["uptime_ms"])%2**32
        missed+=d-1
        if d!=1 or elapsed<2812 or elapsed>3188:
            gaps.append(dict(utc=r["utc"],serial=r["serial"],elapsed_ms=elapsed,missed=d-1))
        diff.append(elapsed)
    def first(condition):
        return next((r["utc"] for r in data if condition(r)),None)
    a.update(start=data[0]["utc"],end=data[-1]["utc"],
        span_s=round((datetime.fromisoformat(data[-1]["utc"])-datetime.fromisoformat(data[0]["utc"])).total_seconds(),3),
        missed=missed,nonincreasing=resets,interval_ms=stats(diff),irregular=len(gaps),first_irregular=gaps[:15],
        gas_usable=sum(r["gas_usable"] for r in data),
        edge=sum(r["adc"] in (0,1023) and bool(r["flags"]&32) for r in data),
        no_adc=sum(r["adc"]==1024 for r in data),unstable=sum(bool(r["flags"]&32) and not r["flags"]&16 for r in data),
        gas_states=dict(Counter(r["gas_state"]for r in data)),
        accuracy=dict(Counter(r["accuracy"]for r in data)),
        run_in=first(lambda r:r["run_in"]),first_iaq=first(lambda r:r["iaq"] is not None),
        first_acc3=first(lambda r:r["accuracy"]==3 and r["iaq"] is not None),
        eco2_rows=sum(r.get("eco2_ppm") is not None for r in data),
        eco2_ppm=stats(r.get("eco2_ppm") for r in data if r.get("eco2_ppm") is not None),
        eco2_accuracy=dict(Counter(r["eco2_accuracy"] for r in data if r.get("eco2_ppm") is not None)),
        first_tvoc=first(lambda r:r["tvoc"] is not None),
        control_codes=dict(Counter(r["control_code"] for r in data)),
        bsec_codes=dict(Counter(r["bsec_code"] for r in data)),
        save_errors=max(r["save_errors"]for r in data),generation=data[-1]["generation"],
        restored=any(r["restored"]for r in data),
        odor_states=dict(Counter(r["odor"]for r in data)),events=max(r["events"]for r in data))
    a["climate_status"]=dict(Counter(r.get("board_status","legacy") for r in data))
    for k in ["temp_centi","rh_centi","pressure_pa"]:
        a[k]=stats(ambient_log.value(r,k) for r in data)
    for k in ["duration_ms","late_ms","heater_ms","iaq","tvoc","gas_ohm","adc","delta_x1000"]:
        a[k]=stats(r[k] for r in data if k in ("duration_ms","late_ms","heater_ms") or r["gas_usable"])
    return a
def write_csv(path,rows):
    if not rows:raise ValueError("No valid rows")
    with Path(path).open("w",encoding="utf-8-sig",newline="")as f:
        w=csv.DictWriter(f,fieldnames=list(rows[0]));w.writeheader();w.writerows(rows)
def main():
    import argparse
    p=argparse.ArgumentParser(description="校验并导出本地 BME690 采样数据")
    p.add_argument("logs",nargs="+",type=Path);p.add_argument("--out",type=Path)
    p.add_argument("--timing-log",type=Path,help="同一次启动单独记录的 AQK 时序文件，可省略内嵌 AQK 的单文件")
    a=p.parse_args()
    rows,bad,side=load(a.logs,a.timing_log);s=aggregate(rows,bad,side)
    if a.out:
        a.out.mkdir(parents=True,exist_ok=True)
        if rows:
            write_csv(a.out/"air.csv",rows)
            air_analysis.write(a.out,rows,side,stats,write_csv)
        (a.out/"air.json").write_text(json.dumps(s,ensure_ascii=False,indent=2),encoding="utf8")
        if bad:write_csv(a.out/"rejected.csv",bad)
    print(json.dumps(s,ensure_ascii=False,indent=2))
    return int(not rows or bool(bad))
if __name__=="__main__":raise SystemExit(main())
