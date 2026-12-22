#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
ulimit -c 0
b="$BSEC_DIR/release_bin/Sel_IAQ"
cfg="$b/config/bme690/bme690_sel_33v_3s_4d"
td=$(mktemp -d)
trap 'rm -f "$td/factory_odor.inc" "$td/standard" "$td/settings" "$td/trial_data.h" "$td/infer" "$td/m33"; rmdir "$td"' EXIT
flags=(-std=c11 -Wall -Wextra -Werror -Itests/mock -Iproject/ap -I"$b/inc" -I"$cfg" -I"$td")
# Build a temporary two-label test package from the user's licensed config.
# Never export a training file, a model or vendor data as a test artifact.
source_file="${INK_ICM:-}"
if [[ -z $source_file ]]; then
    if test -e project/ap/factory_odor.inc; then
        echo "For a private factory image, set INK_ICM to its matching two-class ICM3." >&2
        exit 2
    fi
    gcc -std=c11 -Wall -Wextra -Werror -I"$b/inc" -I"$cfg" "$cfg/bsec_selectivity.c" -x c - -o "$td/standard" <<'EOF'
#include <stdio.h>
#include <stdint.h>
#include "bsec_selectivity.h"
int main(void) {
    return fwrite(bsec_config_selectivity,1,sizeof bsec_config_selectivity,stdout)!=sizeof bsec_config_selectivity;
}
EOF
    "$td/standard" > "$td/settings"
    echo "Testing the reference configuration with synthetic labels"
else
    echo "Testing a local two-class package"
fi
python3 - "$td" "$source_file" <<'PY'
from pathlib import Path
import sys,struct,zlib
td=Path(sys.argv[1])
if sys.argv[2]:
    data=Path(sys.argv[2]).read_bytes()
else:
    config=(td/'settings').read_bytes()
    assert len(config)==2001
    body=struct.pack('<4sBBH32s32s64x',b'ICM3',2,0,len(config),b'Sample A',b'Sample B')+config
    data=body+struct.pack('<I',zlib.crc32(body))
assert len(data)==2141 and data.startswith(b'ICM3\x02')
crc=zlib.crc32(data[:-4])
assert crc==int.from_bytes(data[-4:],'little')
def header(file,macro,variable):
    (td/file).write_text(f'#define {macro} 0x{crc:08x}u\nstatic const unsigned char {variable}[] = {{'+','.join(map(str,data))+'};\n')
header('trial_data.h','TRIAL_ID','real_model')
header('factory_odor.inc','INK_FACTORY_ID','ink_factory_model')
PY
gcc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -no-pie -Itests/mock -Iproject/ap -I"$td" tests/test_trial.c project/ap/{air_usb,model_slot,hp354,badge_core}.c -lm -o "$td/infer"
"$td/infer"
src=(tests/test_trial_inference.c project/ap/inference.c project/ap/hp354.c project/ap/badge_core.c "$cfg/bsec_selectivity.c")
gcc -DBSEC_LINUX_TEST -O1 -no-pie -fsanitize=address,undefined "${flags[@]}" "${src[@]}" "$b/bin/gcc/Linux/m64/libalgobsec.a" -lm -o "$td/infer"
"$td/infer"
arm-none-eabi-gcc -mcpu=cortex-m33+nodsp -mfpu=fpv5-sp-d16 -mfloat-abi=hard -mthumb -fshort-enums \
    -Os -ffunction-sections -fdata-sections -Ttests/an505.ld -nostartfiles --specs=rdimon.specs \
    -Wl,--gc-sections "${flags[@]}" tests/an505.c "${src[@]}" "$b/bin/gcc/Cortex_M33F/libalgobsec.a" -lm -lc -lrdimon -o "$td/m33"
timeout 45 qemu-system-arm -machine mps2-an505 -nographic -monitor none -serial none -semihosting-config enable=on,target=native -kernel "$td/m33"
