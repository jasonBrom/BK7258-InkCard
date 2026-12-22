"""Audit HP-354 gas endpoints. Inputs contain no identities or odour labels.
The UART record named NO2 is a versioned nose result, never an NO2 reading."""
from pathlib import Path
from datetime import datetime
from collections import Counter
import zlib,struct,json,sys,csv
from air_records import stats,write_csv

TEMP=[320,100,100,100,200,200,200,320,320,320]
TICKS=[5,2,10,30,5,5,5,5,5,5]
def payload(pts):
    data=bytearray()
    for p in pts:
        data+=struct.pack('<HIhH',p['cycle'],p['uptime_ms'],p['temp_centi'],p['rh_centi'])
        data+=p['pressure_pa'].to_bytes(3,'little')+struct.pack('<IBBB',p['ohm'],p['step'],p['meas'],0)
    return data
def audit(path):
    points=[];records={};cycles={};bursts=[];fields=0;broken=[];faults=0
    for n,line in enumerate(Path(path).read_text(encoding='utf8').splitlines(),1):
        stamp,_,line=line.partition(' ')
        if line=='FAULT':faults+=1
        if not line.startswith(('GP2=','NO2=','SN2=')):continue
        code,v=line.split('=',1)
        try:
            data=list(map(int,v.split(',')))
            if code=='SN2':
                ms,state,delay,k,good,dropped,rc=data
                if state==2:bursts.append(dict(burst=len(bursts)+1,utc=stamp,ms=ms,start=k,end=0))
                elif state==0:bursts[-1]['end']=k
            elif code=='NO2':
                ms,k,good,dropped,rc,v1,v2,check=data
                if k in records:raise ValueError('duplicate cycle')
                records[k]=(ms,good,dropped,rc,v1,v2,check)
            else:
                ms,k,step,idx,t,h,p,g,adc,span,flags,usable,filled,rc=data
                fields+=1
                if flags&0xa0!=0xa0:continue
                point=dict(utc=stamp,burst=len(bursts),cycle=k,step=step,meas=idx,uptime_ms=ms,
                    heater_c=TEMP[step],ticks=TICKS[step],temp_centi=t,rh_centi=h,pressure_pa=p,
                    ohm=g,adc=adc,gas_range=span,flags=flags,stable=int(bool(flags&16)),
                    at_edge=int(adc in(0,1023)),usable=usable,code=rc)
                points.append(point);cycles.setdefault(k,[]).append(point)
        except (IndexError,ValueError) as e:broken.append([n,str(e)])
    out=[]
    for k,pts in sorted(cycles.items()):
        complete=[p['step']for p in pts]==list(range(10))
        timed=complete and all(abs(b['uptime_ms']-a['uptime_ms']-140*b['ticks'])<=115+140*b['ticks']//8 and
            (b['meas']-a['meas'])%256==b['ticks']for a,b in zip(pts,pts[1:]))
        ok=timed and all(p['usable'] and p['stable'] and not p['at_edge'] and p['adc']<1023 and p['ohm']>0 for p in pts)
        rec=records.get(k)
        if ok!=bool(rec):broken.append([k,"accept mismatch"])
        check=zlib.crc32(payload(pts))if complete else None
        if rec and (rec[6]!=check or rec[0]!=pts[-1]['uptime_ms']):broken.append([k,'CRC or time'])
        if rec and (rec[1]+rec[2]!=k or rec[1]!=1+sum(row['complete']for row in out)):broken.append([k,'count'])
        decision=bool(rec and rec[3]==0 and min(rec[4:6])>=0 and 995<=sum(rec[4:6])<=1005)
        reason='ok'if ok else 'missing'if not complete else 'timing'if not timed else 'adc'if any(p['at_edge']for p in pts)else 'heater'if any(not p['stable'] for p in pts)else 'status'
        row=dict(utc=pts[0]['utc'],burst=pts[0]['burst'],cycle=k,complete=int(ok),reason=reason,
            crc=check if ok else None,inferred=int(decision),reference_1_per_mille=rec[4]if decision else None,
            reference_2_per_mille=rec[5]if decision else None,label=0)
        row.update({'r'+str(i):next((p['ohm'] for p in pts if p['step']==i),None) for i in range(10)})
        for p in pts:p['cycle_ok']=int(ok)
        out.append(row)
    if len(records)!=sum(row['complete'] for row in out):broken.append([0,'non-unique matched CRC'])
    if not out:raise ValueError('no gas endpoints')
    timing=[b['uptime_ms']-a['uptime_ms'] for a,b in zip(points,points[1:])if a['burst']==b['burst'] and a['step']==9 and b['step']==0]
    endpoints=[p for p in points if p['step']==9]
    interval=[b['uptime_ms']-a['uptime_ms'] for a,b in zip(endpoints,endpoints[1:])if a['burst']==b['burst']]
    summary=dict(start=points[0]['utc'],end=points[-1]['utc'],fields=fields,gas_endpoints=len(points),ignored=fields-len(points),
        bursts=len(bursts),complete_bursts=sum(bool(b['end']) for b in bursts),cycles=len(out),
        complete=sum(x['complete']for x in out),classified=sum(x['inferred']for x in out),
        predicted_1=sum(x['inferred'] and x['reference_1_per_mille']>=750 for x in out),
        predicted_2=sum(x['inferred'] and x['reference_2_per_mille']>=750 for x in out),
        crc=len(records),reasons=dict(Counter(x['reason']for x in out)),errors=broken,faults=faults,
        unstable_steps=dict(Counter(x['step'] for x in points if not x['stable'])),adc_edges=sum(x['at_edge']for x in points),
        duration_ms=stats(interval),step0_ms=stats(timing),heater_c=TEMP,ticks=TICKS)
    return points,out,summary,bursts
def to_studio(points,rows,identity,dest):
    # bench.inc calls hp_start(...,1,1,1,0). The three fields are local
    # aliases only. The CRC uses the exact 20 original bytes of each step.
    board,sensor,session=identity
    if not (0<board<=0xffffffff and 0<sensor<0x7fffffff and 0<session<=0xffffffff):
        raise ValueError("bad local identity")
    crcs={r['cycle']:r['crc'] for r in rows if r['complete']}
    with dest.open('w',encoding='ascii',newline='') as f:
        w=csv.writer(f)
        for p in points:
            if p['cycle_ok']:
                w.writerow([board,sensor,session,p['cycle'],p['step'],p['meas'],p['uptime_ms'],
                    p['temp_centi'],p['rh_centi'],p['pressure_pa'],p['ohm'],0,crcs[p['cycle']]])
def main():
    import argparse
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("src",type=Path)
    parser.add_argument("dest",type=Path)
    parser.add_argument("--aliases",nargs=3,type=int,metavar=("BOARD","SENSOR","SESSION"),
        help="导出 HP354.CSV 时使用的本地编号，一次实验中保持唯一。标签 0 表示未标记")
    opt=parser.parse_args()
    src,dest=opt.src,opt.dest
    dest.mkdir(exist_ok=True,parents=True)
    pts,rows,summary,bursts=audit(src)
    for name,data in [('hp_points',pts),('hp_cycles',rows),('hp_bursts',bursts)]:write_csv(dest/(name+'.csv'),data)
    (dest/'hp.json').write_text(json.dumps(summary,indent=2,ensure_ascii=False),encoding='utf8')
    if opt.aliases and not summary['errors'] and not summary['faults']:
        to_studio(pts,rows,opt.aliases,dest/'HP354.CSV')
    print(json.dumps(summary,ensure_ascii=False))
    return int(bool(summary['errors']))
if __name__=='__main__':raise SystemExit(main())
