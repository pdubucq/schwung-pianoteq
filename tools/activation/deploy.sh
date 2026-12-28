#!/usr/bin/env bash
# Prepares activation on the Move: builds the helper libraries from your
# licensed download and copies them, the ARM standalone and activate.sh to
# /data/UserData/pianoteq/activation/. Then run activate.sh on the Move. See
# LICENSE_ACTIVATION.md.
#
# Run it where `ssh ableton@<move>` works. On Windows that is Git Bash, which
# has no Docker of its own: the build then runs in WSL's Docker.
#
# Usage: tools/activation/deploy.sh ["<path to the licensed 'Pianoteq 9' folder>"]
#   (no argument: pianoteq_binaries/, the default - see scripts/pianoteq_dir.sh)
#   DEVICE         the Move, as user@address (default ableton@move.local)
#   PIANOTEQ_BIN   the standalone's file name in arm-64bit/, if it cannot be found
#   WSL_DISTRO     the WSL distribution with Docker (default Ubuntu)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
. "$HERE/../../scripts/pianoteq_dir.sh"
PTQ_DIR="$(pianoteq_dir "${1:-}")"
DEVICE="${DEVICE:-ableton@move.local}"
DEST=/data/UserData/pianoteq/activation
. "$HERE/../../scripts/docker.sh"

BIN="${PIANOTEQ_BIN:-$(cd "$PTQ_DIR/arm-64bit" && find . -maxdepth 1 -type f ! -name '*.*' -printf '%f\n' | head -n 1)}"
[ -n "$BIN" ] && [ -f "$PTQ_DIR/arm-64bit/$BIN" ] || { echo "no ARM standalone in $PTQ_DIR/arm-64bit"; exit 1; }
echo "standalone: arm-64bit/$BIN"

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
echo "building libraries (a few minutes)..."
run_docker run --rm -v "$(docker_path "$PTQ_DIR")":/ptq:ro -v "$(docker_path "$HERE")":/tools:ro \
    -v "$(docker_path "$WORK")":/out debian:bookworm bash /tools/build_libs.sh "/ptq/arm-64bit/$BIN" /out

echo "copying to $DEVICE:$DEST..."
ssh "$DEVICE" "mkdir -p $DEST/lib"
scp -q "$WORK"/*.so* "$DEVICE:$DEST/lib/"
scp -q "$PTQ_DIR/arm-64bit/$BIN" "$DEVICE:$DEST/pianoteq-standalone"
scp -q "$HERE/activate.sh" "$HERE/rpc.py" "$DEVICE:$DEST/"
ssh "$DEVICE" "chmod +x $DEST/pianoteq-standalone $DEST/activate.sh"
echo
echo "Ready. Make sure no Pianoteq is loaded on the Move (LICENSE_ACTIVATION.md, step 2), then run:"
echo "  ssh -t $DEVICE sh $DEST/activate.sh"
