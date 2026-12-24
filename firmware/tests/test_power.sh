#!/usr/bin/env bash
# Real licensed BSEC LP on Linux. No serial connection or network.
set -euo pipefail
cd "$(dirname "$0")/.."
ulimit -c 0
lib="${BSEC_DIR:?Set BSEC_DIR to your local BSEC 3.3.0.1 directory}/release_bin/Sel_IAQ"
cfg="$lib/config/bme690/bme690_sel_33v_3s_4d"
build=$(mktemp -d)
trap 'rm -f "$build/lp" "$build/monitor"; rmdir "$build"' EXIT
opts=(-std=c11 -Wall -Wextra -Werror -Iproject/ap -I"$lib/inc" -I"$cfg" -DBSEC_LINUX_TEST
      -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -O1
      -ffunction-sections -fdata-sections -Wl,--gc-sections)
core=(project/ap/air.c project/ap/badge_core.c "$cfg/bsec_selectivity.c" "$lib/bin/gcc/Linux/m64/libalgobsec.a" -lm)
gcc "${opts[@]}" tests/test_bsec_lp.c "${core[@]}" -o "$build/lp"
"$build/lp"
gcc "${opts[@]}" -Itests/mock tests/test_monitor.c project/ap/{air_usb,terminal,hp354}.c "${core[@]}" -o "$build/monitor"
"$build/monitor"
