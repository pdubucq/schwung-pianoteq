#!/bin/bash
# Container side of scripts/build.sh: cross-compiles into dist/pianoteq/.
set -euo pipefail
cd /work
CC=aarch64-linux-gnu-gcc
OUT=dist/pianoteq
mkdir -p "$OUT/lib"
# -z nodelete: Pianoteq keeps pointers into this library (URID map, features),
# so Schwung unloading the module must not unmap it.
$CC -O2 -Wall -Wextra -Werror -shared -fPIC -Wl,-z,nodelete -Isrc \
    src/pianoteq/pianoteq_plugin.c -o "$OUT/dsp.so" -ldl -lm -lpthread
printf 'CURL_OPENSSL_4 { global: curl_*; local: *; };\n' > /tmp/curl.map
$CC -O2 -fPIC -shared -DSTUB_CURL -Wl,-soname,libcurl.so.4 -Wl,--version-script=/tmp/curl.map \
    src/pianoteq/stubs.c -o "$OUT/lib/libcurl.so.4"
$CC -O2 -fPIC -shared -DSTUB_FT -Wl,-soname,libfreetype.so.6 src/pianoteq/stubs.c -o "$OUT/lib/libfreetype.so.6"
$CC -O2 -fPIC -shared -DSTUB_FC -Wl,-soname,libfontconfig.so.1 src/pianoteq/stubs.c -o "$OUT/lib/libfontconfig.so.1"
need=$(aarch64-linux-gnu-readelf -W -V "$OUT/dsp.so" | { grep -o 'GLIBC_2\.[0-9]*' || true; } | cut -d. -f2 | sort -n | tail -n 1)
[ "${need:-0}" -le 35 ] || { echo "FAIL: dsp.so needs glibc 2.$need, the Move has 2.35"; exit 1; }
