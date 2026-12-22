"""Join the temperature / humidity / pressure actually released by the board.

AQ2 contains raw compensation outputs including provisional values. AQK is
a diagnostic with no separate CRC, so only attach a single plausible AQK with
the same serial number and adjacent host receive timestamp to a checked AQ2.
Never join by serial alone across a disconnect or reboot.
"""
from collections import defaultdict
from datetime import datetime
from pathlib import Path
import re

PAIR=re.compile(r'AQK=(\d{1,10}),([012]),([01]),(-?\d{1,5}),(\d{1,5}),(\d{1,6}),(\d{1,2})',re.ASCII)
def decode(body):
    m=PAIR.fullmatch(body)
    if not m: raise ValueError("AQK format")
    seq,state,power,t,rh,pa,flags=map(int,m.groups())
    if not (0<=seq<=0xffffffff and -4000<=t<=8500 and rh<=10000 and pa<=110000 and flags<=63):
        raise ValueError("AQK range")
    if (state<2 and pa<30000) or (state==0 and (flags&3)!=3) or (flags&32 and state!=0):
        raise ValueError("AQK flags")
    return seq,state,power,t,rh,pa,flags

def timing(path):
    if not path:return
    with Path(path).open(encoding='utf-8-sig') as f:
        for line in f:
            stamp,_,body=line.strip().partition(" ")
            if body.startswith('AQK='):yield stamp,body

def bind(rows,side,extra=None):
    by=defaultdict(list)
    strict=extra is not None
    errors=[]
    # Side log only, or in-band, never both for the same record.
    # Pending offsets are reset at each host lifecycle marker.
    segments=[]
    for stamp,body in side:
        if body.startswith(('OPEN','CLOSE','PORT_','INKCARD-','FAULT')):
            try:segments.append(datetime.fromisoformat(stamp).timestamp())
            except (ValueError,OverflowError,OSError):continue
            if body.startswith(('INKCARD-BK7258 3.0.9 ','INKCARD-BK7258 3.0.10 ','INKCARD-BK7258 3.0.11 ','INKCARD-BK7258 3.0.12 ','INKCARD-BK7258 3.0.13 ','INKCARD-BK7258 4.0.')):strict=True
    segments.sort()
    from bisect import bisect_right
    for stamp,body in (timing(extra) if extra is not None else side):
        if not body.startswith('AQK='):continue
        strict=True
        try:
            v=decode(body)
            ts=datetime.fromisoformat(stamp)
            if not ts.tzinfo:raise ValueError("AQK zone")
            by[v[0]].append((ts.timestamp(),v))
        except (ValueError,OverflowError,OSError) as e:
            errors.append((stamp,str(e)))
    for r in rows:
        r.update(board_status='legacy',board_temp_centi=None,board_rh_centi=None,
                 board_pa=None,board_flags=None,board_transition=None)
        if not strict:continue
        r['climate_usable']=0
        r['board_status']='missing'
        utc=datetime.fromisoformat(r['utc'])
        if not utc.tzinfo:continue
        when=utc.timestamp()
        # The normal order in the device task is AQK, then AQ2.
        # Files can be concatenated, but no offset can span a reset.
        hits=[v for stamp,v in by.get(r['serial'],()) if 0<=when-stamp<=1
              and bisect_right(segments,stamp)==bisect_right(segments,when)]
        if not hits: continue
        if len(hits)!=1:
            r['board_status']='ambiguous';continue
        _,state,power,t,rh,pa,flags=hits[0]
        r.update(board_flags=flags,board_transition=power)
        if state:
            r['board_status']='waiting' if state==2 else 'held'
            continue
        if (not 30000<=r['pressure_pa']<=110000 or abs(pa-r['pressure_pa'])>1500 or
            not -4000<=r['raw_temp_centi']<=8500 or not 0<=r['raw_rh_centi']<=10000 or
            r['bsec_code']<0 or (flags&8 and r['iaq'] is not None)):
            r['board_status']='inconsistent';continue
        r.update(board_status='climate_only' if flags&8 else 'live',
                 board_temp_centi=t,board_rh_centi=rh,board_pa=pa,climate_usable=1)
    return errors

def value(row,field):
    """A qualified pair on new images, the prior BSEC field on legacy logs."""
    if not row['climate_usable']:return None
    if row.get('board_status','legacy')=='legacy':return row[field]
    return row[{'temp_centi':'board_temp_centi','rh_centi':'board_rh_centi',
                'pressure_pa':'board_pa'}[field]]
