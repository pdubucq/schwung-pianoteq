#!/bin/bash
# Builds the libraries the Pianoteq standalone needs to run headless on the
# Move, for activation only. Runs inside a debian:bookworm container (see
# deploy.sh).
#
#   $1  the ARM standalone binary   $2  output directory
#
# Output:
#   libcurl.so.4        real curl (OpenSSL only), with the CURL_OPENSSL_4
#                       symbol versions Pianoteq links against -- activation
#                       talks to Modartt's server
#   libGL.so.1 libEGL.so.1 libfreetype.so.6 libfontconfig.so.1
#                       inert stubs: the standalone is linked BIND_NOW, so
#                       every symbol it imports must resolve even though a
#                       headless run never draws anything
set -euo pipefail
trap 'echo "build_libs.sh: failed at line $LINENO: $BASH_COMMAND" >&2' ERR
SA="$1"
OUT="$2"
CURL_VERSION=8.11.1
CURL_SHA256=c7ca7db48b0909743eaef34250da02c19bc61d4f1dcedd6603f109409536ab56
MOVE_GLIBC_MINOR=35   # the Move runs glibc 2.35

dpkg --add-architecture arm64
apt-get update -qq
apt-get install -y -qq --no-install-recommends gcc-aarch64-linux-gnu libc6-dev-arm64-cross \
    binutils-aarch64-linux-gnu libssl-dev:arm64 make curl ca-certificates xz-utils >/dev/null
mkdir -p "$OUT" /build
cd /build

gen_stub() { # $1 soname, $2 symbol regex, $3 return value
    {
        echo "/* generated from the symbols the standalone imports */"
        aarch64-linux-gnu-readelf -W --dyn-syms "$SA" | awk '$7=="UND" {print $8}' \
            | sed 's/@.*//' | grep -E "$2" | sort -u \
            | while read -r s; do echo "long $s(void) { return $3; }"; done
    } > "stub_$1.c"
    aarch64-linux-gnu-gcc -O2 -fPIC -shared -Wl,-soname,"$1" "stub_$1.c" -o "$OUT/$1"
}
gen_stub libGL.so.1 '^gl' 0
gen_stub libEGL.so.1 '^egl' 0
gen_stub libfreetype.so.6 '^FT_' 1
gen_stub libfontconfig.so.1 '^Fc' 0

curl -sSL -o curl.tar.xz "https://curl.se/download/curl-$CURL_VERSION.tar.xz"
echo "$CURL_SHA256  curl.tar.xz" | sha256sum -c --quiet -
tar xJf curl.tar.xz
cd "curl-$CURL_VERSION"
./configure -q --host=aarch64-linux-gnu --with-openssl --enable-versioned-symbols \
    --enable-shared --disable-static --disable-ldap --disable-manual --disable-docs \
    --without-libpsl --without-brotli --without-zstd --without-libidn2 --without-nghttp2 \
    --without-librtmp --without-libssh2 --without-zlib \
    --with-ca-bundle=/etc/ssl/certs/ca-certificates.crt \
    ac_cv_func_arc4random=no >/dev/null   # arc4random needs glibc 2.36
make -s -j"$(nproc)" -C lib >/dev/null
cp -L lib/.libs/libcurl.so.4 "$OUT/"

# The libraries must load on the Move: right symbol versions, no newer glibc.
syms=$(aarch64-linux-gnu-readelf -W --dyn-syms "$OUT/libcurl.so.4")
case "$syms" in
    *curl_easy_init@@CURL_OPENSSL_4*) ;;
    *) echo "libcurl lacks CURL_OPENSSL_4 symbol versions"; exit 1 ;;
esac
for f in "$OUT"/*.so*; do
    need=$(aarch64-linux-gnu-readelf -W -V "$f" | { grep -o 'GLIBC_2\.[0-9]*' || true; } | cut -d. -f2 | sort -n | tail -n 1)
    if [ -n "$need" ] && [ "$need" -gt "$MOVE_GLIBC_MINOR" ]; then
        echo "$f needs glibc 2.$need, the Move has 2.$MOVE_GLIBC_MINOR"; exit 1
    fi
done
if [ -n "${HOST_UID:-}" ]; then chown -R "$HOST_UID" "$OUT"; fi
ls -la "$OUT"
