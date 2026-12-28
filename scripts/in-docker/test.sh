#!/bin/bash
# Container side of scripts/test.sh. Environment: FIX (--fix or empty), FULL (1
# when /ptq holds a Pianoteq download and /presets.tsv a preset table).
set -euo pipefail
cd /work
M=/tmp/mod
mkdir -p "$M/lib"
printf 'CURL_OPENSSL_4 { global: curl_*; local: *; };\n' > /tmp/curl.map
gcc -O2 -fPIC -shared -DSTUB_CURL -Wl,-soname,libcurl.so.4 -Wl,--version-script=/tmp/curl.map \
    src/pianoteq/stubs.c -o "$M/lib/libcurl.so.4"
gcc -O2 -fPIC -shared -DSTUB_FT -Wl,-soname,libfreetype.so.6 src/pianoteq/stubs.c -o "$M/lib/libfreetype.so.6"
gcc -O2 -fPIC -shared -DSTUB_FC -Wl,-soname,libfontconfig.so.1 src/pianoteq/stubs.c -o "$M/lib/libfontconfig.so.1"
gcc -O2 -Wall -Wextra -Werror -shared -fPIC -Wl,-z,nodelete -Isrc src/pianoteq/pianoteq_plugin.c \
    -o "$M/dsp.so" -ldl -lm -lpthread
gcc -O2 -Wall -Werror -Isrc tests/host_test.c -o /tmp/host_test -ldl -lm

echo "--- contract"
/tmp/host_test --contract "$M/dsp.so" "$M" 2>/dev/null > /tmp/contract.json
python3 tests/check_contract.py /tmp/contract.json src/pianoteq/module.json ${FIX:-}

if [ "${FULL:-0}" != 1 ]; then
    echo "(put your Pianoteq download in pianoteq_binaries/ to also run the full test against Pianoteq)"
    exit 0
fi

echo "--- full test against the x86-64 Pianoteq"
P=/data/UserData/pianoteq
mkdir -p "$P/velocity"
bundle=$(find /ptq/x86-64bit -maxdepth 1 -type d -name '*.lv2' | head -n 1)
[ -n "$bundle" ] || { echo "FAIL: no x86-64bit/*.lv2 in PIANOTEQ_DIR"; exit 1; }
cp -r "$bundle" "$P/pianoteq.lv2"
cp /presets.tsv "$P/presets.tsv"
# Velocity curves in both accepted forms, plus a file with none in it.
printf '<state enabled="1">\n  <noteon x="0, 1" y="0, 0.15"/>\n</state>\n' > "$P/velocity/soft.txt"
printf '0 127\n0 127\n' > "$P/velocity/linear.txt"
printf 'no curve in here\n' > "$P/velocity/junk.txt"
HOME=/ MALLOC_CHECK_=3 MALLOC_PERTURB_=165 /tmp/host_test "$M/dsp.so" "$M" "$P/presets.tsv"
