#!/usr/bin/env bash
set -euo pipefail
release=$(cd "$(dirname "$0")" && pwd)
sdk=$(cd "${SDK_DIR:?Set SDK_DIR to the bk_avdk_smp checkout}" && pwd)
export PATH="/opt/gcc-arm-none-eabi-10.3-2021.10/bin:$PATH"
expected=c3b560f3b972db7bf3883edaffa3b49060a865cd
[[ $(git -C "$sdk" rev-parse HEAD) == "$expected" ]] || { echo "Expected SDK $expected" >&2; exit 1; }
mode=${1:-both}
case "$mode" in
    both) variants=(diagnostic display) ;;
    diagnostic|display) variants=("$mode") ;;
    *) echo "Usage: bash build.sh [diagnostic|display|both]" >&2; exit 2 ;;
esac
mkdir -p "${BUILD_ROOT:-/tmp}"
root=$(mktemp -d "${BUILD_ROOT:-/tmp}/pcb1.XXXXXXXX")
echo "Build directory $root"
export INK_BSEC_STAGE="$root/bosch"
export INK_READER_STAGE="$root/reader"
python3 "$release/tools/prepare_reader.py" "$INK_READER_STAGE" --sdk "$sdk"
python3 "$release/tools/prepare_bsec.py" "${BSEC_DIR:?Set BSEC_DIR to your licensed BSEC 3.3.0.1 directory}" "$INK_BSEC_STAGE"
for variant in "${variants[@]}"; do
    stage="$root/pcb1_$variant"
    cp -R "$release/project" "$stage"
    # The CP bootstrap belongs to the SDK and is not redistributed.
    cp "$sdk/projects/app/cp/config/bk7258/sub.bin" "$stage/cp/config/bk7258/sub.bin"
    enabled=0
    if [[ $variant == display ]]; then enabled=1; fi
    printf '#pragma once\n#define BADGE_EPD_ENABLE %d\n' "$enabled" > "$stage/ap/build_variant.h"
    log="$root/$variant.log"
    if ! make -C "$sdk" bk7258 PROJECT_DIR="$stage" BUILD_DIR="$root/build" > "$log" 2>&1; then
        tail -60 "$log" >&2
        exit 1
    fi
    package="$root/build/bk7258/pcb1_$variant/package"
    test -s "$package/all-app.bin"
    test -s "$package/build_summary.txt"
    python3 "$release/tests/verify_build.py" "$(dirname "$package")" "$variant" "$release/project" "$stage" > "$root/$variant-verified.json"
    mkdir -p "$release/bin/$variant" "$release/verification"
    cp "$package/all-app.bin" "$release/bin/$variant/all-app.bin.tmp"
    if [[ $variant == display ]]; then
        test -s "$package/app_pack.rbl"
        cp "$package/app_pack.rbl" "$release/bin/$variant/app_pack.rbl"
    fi
    mv "$release/bin/$variant/all-app.bin.tmp" "$release/bin/$variant/all-app.bin"
    cp "$root/$variant-verified.json" "$release/verification/$variant-build.json"
    cp "$log" "$release/verification/$variant-build.log"
    cp "$package/build_summary.txt" "$release/verification/$variant-memory.txt"
    if [[ $variant == display ]]; then python3 "$release/tools/ota_package.py"; fi
    (cd "$release" && sha256sum "bin/$variant/all-app.bin") | tee "$release/verification/$variant.sha256"
done
