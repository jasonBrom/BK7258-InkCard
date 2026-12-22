from pathlib import Path
import subprocess,tempfile
r=Path(__file__).resolve().parents[1]
ap=r/'project/ap'
src=(ap/'ink_update.inc').read_text()
with tempfile.TemporaryDirectory() as d:
    root=Path(d)
    (root/'store.inc').write_text(src[src.index('static bool up_layout'):src.index('static bool up_reply')])
    subprocess.run(['gcc','-O2','-Wall','-Wextra','-Werror','-std=c11','-DBOOK_HOST_TEST','-I'+str(ap),'-I'+d,str(r/'tests/test_ota_store.c'),str(ap/'badge_core.c'),'-o',d+'/check'],check=True)
    subprocess.run([d+'/check',str(r/'bin/display/app_pack.rbl')],check=True)
