"""Create the paired-LAN client manifest from this display release only."""
import json,sys,zlib,hashlib,re,struct
from pathlib import Path
root=Path(__file__).resolve().parents[1]
d=root/'bin/display'
p=d/'app_pack.rbl'
r=p.read_bytes()
def require(value):
    if not value:raise ValueError('Invalid display build/partition or RBL')
version=int(re.search(r'UP_VERSION=0x([0-9a-fA-F]+)',(root/'project/ap/ink_update.h').read_text('utf8'))[1],16)
meta=json.loads((root/'verification/display-build.json').read_text())
require(meta['variant']=='display' and hashlib.sha256((d/'all-app.bin').read_bytes()).hexdigest()==meta['sha256'])
require(96<len(r)<=3400*1024 and r[:6]==b'RBL\x00\x02\x01' and r[12:16]==b'app\x00')
body,_,raw,n,head=struct.unpack_from('<5I',r,76)
require(n+96==len(r) and 1280*1024<raw<=4160*1024 and head==zlib.crc32(r[:92]) and body==zlib.crc32(r[96:]))
require('ota,,3400K,data' in (root/'project/partitions/bk7258/auto_partitions.csv').read_text())
result=dict(target='INK-BK7258-462000-RBL1',version=version,file=p.name,bytes=len(r),sha256=hashlib.sha256(r).hexdigest(),image=meta['sha256'])
(d/'ota.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf8')
print('OTA',version,len(r),result['sha256'])
