#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -f "$out/transcript" "$out/wire"; rmdir "$out"' EXIT
base=${CJSON_ROOT:-/usr}
lib="$base/lib/$(gcc -dumpmachine)"
gcc -std=gnu11 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -no-pie \
    -Iproject/ap -I"$base/include/cjson" tests/test_transcript.c project/ap/badge_core.c -L"$lib" -Wl,-rpath,"$lib" -lcjson -o "$out/transcript"
"$out/transcript"

gcc -std=gnu11 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -no-pie \
    -Iproject/ap tests/test_wire.c -o "$out/wire"
"$out/wire"
