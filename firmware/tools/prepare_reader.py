"""Prepare read-only SDK inflate sources and the GBK mapping outside the checkout."""
from pathlib import Path
import argparse
import shutil

def stage(dest: Path, sdk: Path | None = None):
    dest.mkdir(parents=True, exist_ok=True)
    table = []
    for first in range(129,255):
        for second in range(64,255):
            if second == 127:
                continue
            try:
                value = ord(bytes([first,second]).decode('gbk'))
            except UnicodeDecodeError:
                value = 0
            table.append(str(value))
    assert len(table) == 126 * 190
    lines = [','.join(table[i:i+20]) for i in range(0,len(table),20)]
    (dest/'ink_gbk.inc').write_text('static const uint16_t ink_gbk[126*190]={\n'+',\n'.join(lines)+'\n};\n',
                                     encoding='ascii')
    if not sdk:
        return
    z = sdk/'ap/components/bk_thirdparty/zlib/zlib_v1_3_1'
    for path in z.glob('*.h'):
        shutil.copyfile(path,dest/path.name)
    if not (dest/'zconf.h').exists():
        shutil.copyfile(z/'zconf.h.included',dest/'zconf.h')
    for name in ('adler32','crc32','inffast','inflate','inftrees','zutil'):
        shutil.copyfile(z/(name+'.c'),dest/(name+'.c'))
    jpeg=sdk/'ap/components/lvgl/lvgl_v9/src/libs/tjpgd'
    shutil.copyfile(jpeg/'tjpgd.c',dest/'tjpgd.c')
    shutil.copyfile(jpeg/'LICENSE.txt',dest/'TJpgDec-LICENSE.txt')
    config=(jpeg/'tjpgdcnf.h').read_text()
    (dest/'tjpgdcnf.h').write_text(config)
    header=(jpeg/'tjpgd.h').read_text()
    symbols='jd_prepare jd_decomp jd_restart jd_mcu_load jd_mcu_output'.split()
    defs=['#define LV_USE_TJPGD 1']+['#define '+s+' ink_'+s for s in symbols]
    (dest/'tjpgd.h').write_text(header.replace('#include "../../lv_conf_internal.h"','\n'.join(defs)))


if __name__ == '__main__':
    cli=argparse.ArgumentParser()
    cli.add_argument('destination',type=Path)
    cli.add_argument('--sdk',type=Path)
    args=cli.parse_args()
    stage(args.destination,args.sdk)
