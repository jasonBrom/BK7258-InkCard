"""Stage only the licensed build inputs from a separately supplied Bosch package."""
from pathlib import Path
import hashlib,sys,shutil,json
source=Path(sys.argv[1])/'release_bin'/'Sel_IAQ'
dest=Path(sys.argv[2])
config=source/'config/bme690/bme690_sel_33v_3s_4d'
paths=[source/'inc/bsec_interface.h',source/'inc/bsec_datatypes.h',config/'bsec_selectivity.h',
       config/'bsec_selectivity.c',source/'bin/gcc/Cortex_M33F/libalgobsec.a']
dest.mkdir(parents=True,exist_ok=True)
hashes={p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in paths}
if hashes!=json.loads(Path(__file__).with_name('bsec-sha256.json').read_text('utf8')):
    raise SystemExit('Unexpected library/config. Expected compatible licensed Bosch BSEC 3.3.0.1 build inputs.')
for p in paths:shutil.copyfile(p,dest/p.name)
print('Staged Bosch Sel_IAQ 3.3.0.1 / ARM hard-float / BME690 3.3V 3s 4d')
