"""Derived timelines and resource counters for InkCard 2.0.

The wall time in a UART file is measured by the host. Measurement scheduling
uses the device tick and sequence number. Avoid a false continuity claim after
a restart, a lost record, or an unsupported operating mode.
"""
import csv, json, re
from collections import Counter
from datetime import datetime,timezone,timedelta
from itertools import groupby
import ambient_log

def continuous(a,b):
    dt = (b["uptime_ms"]-a["uptime_ms"])%2**32
    return b["serial"] == a["serial"]+1 and 2812 <= dt <= 3188

def events(data):
    result=[]
    open_event=None
    prior=None
    for r in data:
        state=r["odor_state"]
        link=prior is not None and continuous(prior,r)
        if open_event is not None:
            reason=""
            if not link:reason="采样间断"
            elif state==6:reason="温湿度波动"
            elif state==0:reason="等待读数"
            elif r["events"]!=open_event["event"] or state!=open_event["state"]:
                reason="低于解除阈值" if state in (2,3,7) else "状态变化"
            if reason:
                open_event["end"]=r["utc"] if link else prior["utc"]
                open_event["end_reason"]=reason
                open_event=None
        if state in (4,5):
            if open_event is None:
                open_event=dict(event=r["events"],state=state,direction=r["odor"],start=r["utc"],end=r["utc"],
                    end_reason="记录截止时仍在持续",duration_s=0,first_serial=r["serial"],last_serial=r["serial"],
                    starts_before_range=int(bool(r["event_s"])),peak_delta_x1000=0,
                    peak_at=r["utc"],limit_at_peak=0,max_iaq=None,peak_tvoc=None,first_accuracy=r["accuracy"])
                result.append(open_event)
            e=open_event
            e["end"]=r["utc"]
            e["duration_s"]=max(e["duration_s"],r["event_s"])
            e["last_serial"]=r["serial"]
            if abs(r["delta_x1000"])>abs(e["peak_delta_x1000"]):
                e.update(peak_delta_x1000=r["delta_x1000"],peak_at=r["utc"],limit_at_peak=r["threshold_x1000"])
            for k,j in [("iaq","max_iaq"),("tvoc","peak_tvoc")]:
                if r[k] is not None:e[j]=max(e[j] or 0,r[k])
        prior=r
    return result

def changes(data,key):
    prior=None
    result=[]
    for r in data:
        state=r[key]
        if prior!=state:
            result.append([r["utc"],r["serial"],state])
            prior=state
    return result

def clock_span(a,b):
    return round((datetime.fromisoformat(b)-datetime.fromisoformat(a)).total_seconds(),3)

def iaq_periods(data):
    """Navigation aid, independent of firmware odour states. Display band
    above 100 for >=60s of consecutive measured time. No extrapolation."""
    result=[]
    first=None
    def close(last,reason):
        if first is None:return
        a,z=data[first],data[last]
        elapsed=(z['uptime_ms']-a['uptime_ms'])%2**32
        if elapsed<60000:return
        top=max(range(first,last+1),key=lambda i:data[i]['iaq_x10'])
        peak=data[top];part=data[first:last+1]
        result.append(dict(start_utc=a['utc'],end_utc=z['utc'],first_index=first,last_index=last,
            first_serial=a['serial'],last_serial=z['serial'],samples=len(part),duration_ms=elapsed,
            peak_index=top,peak_utc=peak['utc'],peak_iaq=peak['iaq'],peak_accuracy=peak['accuracy'],
            lowest_accuracy=min(row['accuracy']for row in part),highest_accuracy=max(row['accuracy']for row in part),
            tvoc_at_peak=peak['tvoc'],temp_centi_at_peak=ambient_log.value(peak,'temp_centi'),
            rh_centi_at_peak=ambient_log.value(peak,'rh_centi'),
            gas_ohm_at_peak=peak['gas_ohm'],odor_at_peak=peak['odor'],odor_seen=int(any(
            row['odor_state']in (4,5)for row in part)),climate_seen=int(any(row['odor_state']==6 for row in part)),
            end_reason=reason))
    for i,r in enumerate(data):
        if first is not None and not continuous(data[i-1],r):
            close(i-1,'采样间断');first=None
        if r['iaq']is not None and (r['iaq_x10']+5)//10>100:
            if first is None:first=i
        elif first is not None:
            close(i-1,'无有效读数'if r['iaq']is None else '回落至较低档位')
            first=None
    close(len(data)-1,'截至记录末尾')
    return result

def derive(data,side,stats):
    events_list=events(data)
    fmt=("uptime_ms total_ram free_ram minimum_ram total_psram free_psram minimum_psram tf").split()
    heaps=[]
    displays=[]
    lost=0
    for stamp,line in side:
        if line.startswith("AQF="):
            try:
                fields=dict(zip(fmt,map(int,line[4:].split(",")),strict=True))
                if fields["free_ram"]>fields["total_ram"] or fields["free_psram"]>fields["total_psram"]:raise ValueError
                heaps.append(dict(utc=stamp,**fields))
            except ValueError:lost+=1
        elif line.startswith("paint "):
            if line=="paint skip":
                displays.append((stamp,"skip",0,0,0,0,1))
            else:
                a=re.fullmatch(r"paint (fast|full|local) windows=(\d+) bytes=(\d+) drive=(\d+) total=(\d+) ok=(\d)",line)
                if a:displays.append((stamp,a[1],*map(int,a.groups()[1:])))
                else:lost+=1
    timings={}
    for kind in ("local","fast","full","skip"):
        v=[r for r in displays if r[1]==kind]
        timings[kind]=dict(count=len(v),failed=sum(1-r[6]for r in v),
            total_ms=stats(r[5] for r in v),bytes=stats(r[3] for r in v))
    metrics={k:stats(r[k]for r in heaps)for k in ("free_ram","free_psram","minimum_ram","minimum_psram")}
    regular=[(b["uptime_ms"]-a["uptime_ms"])%2**32 for a,b in zip(data,data[1:]) if continuous(a,b)]
    calibration=changes(data,"accuracy")
    iaq_histogram=Counter()
    for r in data:
        if r["iaq"] is not None:
            v=(r["iaq_x10"]+5)//10
            iaq_histogram[next(k for k,x in enumerate((50,100,150,200,250,350,500))if v<=x)]+=1
    first_bg=next((r["utc"]for r in data if r["odor_state"]>=2),None)
    info=dict(regular_intervals=stats(regular),heap=metrics,health_packets=len(heaps),
        corrupt_health=lost,paints=timings,accuracy_changes=calibration,generation_changes=changes(data,"generation"),
        iaq_bands=[iaq_histogram[i]for i in range(7)],segments=len(events_list),
        background_ready=first_bg,first_serial=data[0]["serial"],last_serial=data[-1]["serial"],
        starting_utc=data[0]["utc"],ending_utc=data[-1]["utc"])
    if heaps:
        info.update(health_first=heaps[0],health_last=heaps[-1])
    info['checkpoints'] = [dict(utc=cur["utc"],serial=cur["serial"],generation=cur["generation"],
        elapsed_ms=cur["duration_ms"],accuracy=cur["accuracy"])for prev,cur in zip(data,data[1:])
        if cur["generation"]>prev["generation"]]
    return info,events_list,heaps

def hourly(data,stats):
    """Group only observed frames by UTC+8 clock hour. No imputation."""
    bj=timezone(timedelta(hours=8))
    def key(x):
        dt=datetime.fromisoformat(x['utc'])
        if dt.tzinfo is None:raise ValueError('UTC offset is required')
        return dt.astimezone(bj).replace(minute=0,second=0,microsecond=0).isoformat()
    out=[];start=0
    for hour,values in groupby(data,key):
        rows=list(values);end=start+len(rows)-1
        def summary(k,gas=False):
            if k in ('temp_centi','rh_centi','pressure_pa'):
                return stats(ambient_log.value(x,k) for x in rows)
            return stats(x[k] for x in rows if not gas or x['gas_usable'])
        iaq,tvoc=summary('iaq'),summary('tvoc')
        peak=next((i for i in range(start,end+1) if data[i]['iaq'] is not None and
                   data[i]['iaq']==iaq.get('maximum')),None)
        changes=gaps=0
        for i in range(max(1,start),end+1):
            if not continuous(data[i-1],data[i]):gaps+=1
            elif data[i]['events']>data[i-1]['events']:changes+=1
        out.append(dict(hour_bjt=hour,first_utc=rows[0]['utc'],last_utc=rows[-1]['utc'],
            first_index=start,last_index=end,peak_index=peak,peak_utc=None if peak is None else data[peak]['utc'],
            count=len(rows),usable_gas=sum(x['gas_usable']for x in rows),
            adc_edges=sum(bool(x['flags']&32)and x['adc']in(0,1023)for x in rows),irregular=gaps,
            iaq_valid=iaq['count'],iaq_min=iaq.get('minimum'),iaq_median=iaq.get('median'),iaq_p95=iaq.get('p95'),
            iaq_max=iaq.get('maximum'),iaq_level_2_3=sum(x['iaq']is not None and x['accuracy']>=2 for x in rows),
            iaq_level_3=sum(x['iaq']is not None and x['accuracy']==3 for x in rows),
            tvoc_valid=tvoc['count'],tvoc_median_ppb=tvoc.get('median'),tvoc_p95_ppb=tvoc.get('p95'),
            temp_median_centi=summary('temp_centi',True).get('median'),
            rh_median_centi=summary('rh_centi',True).get('median'),
            pressure_median_pa=summary('pressure_pa',True).get('median'),
            gas_median_ohm=summary('gas_ohm',True).get('median'),
            changes=changes,climate_samples=sum(x['odor_state']==6 for x in rows)))
        start=end+1
    return out

def write(path,data,side,stats,write_csv):
    info,episodes,heaps=derive(data,side,stats)
    for name,items in [("air_detail",info),("events",episodes)]:
        (path/(name+".json")).write_text(json.dumps(items,ensure_ascii=False,indent=2),encoding="utf8")
    if episodes:write_csv(path/"events.csv",episodes)
    if heaps:write_csv(path/"resources.csv",heaps)
    if data:write_csv(path/"hourly.csv",hourly(data,stats))
    high=iaq_periods(data)
    (path/"iaq_periods.json").write_text(json.dumps(high,indent=2,ensure_ascii=False),encoding="utf8")
    if high:write_csv(path/"iaq_periods.csv",high)
    return info
