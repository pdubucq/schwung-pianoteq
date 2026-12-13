#!/usr/bin/env bash
# Tests the module on this machine (x86-64), in Docker.
#
#   ./scripts/test.sh            contract check: builds the module natively, asks
#                                it for its ui_hierarchy and chain_params, and
#                                checks src/pianoteq/module.json agrees. Needs no
#                                Pianoteq.
#   ./scripts/test.sh --fix      same, rewriting module.json's copy of the hierarchy
#
#   PIANOTEQ_DIR="<your Pianoteq folder>" PRESETS=<presets.tsv> ./scripts/test.sh
#                                also runs tests/host_test.c against the x86-64
#                                Pianoteq plugin from your download: presets,
#                                knobs, effect switches, amp, velocity curves,
#                                saved state, reloads and exit.
set -euo pipefail
cd "$(dirname "$0")/.."
REPO="$(pwd)"
. scripts/docker.sh
IMAGE="$(builder_image "$REPO")"
FIX=""
[ "${1:-}" = "--fix" ] && FIX="--fix"

# plugin_api_v1.h must stay identical to Schwung's (header drift between a
# module and the host has boot-looped a Move before). Checked when a Schwung
# checkout sits next to this repo, or SCHWUNG_ROOT points at one.
SCHWUNG="${SCHWUNG_ROOT:-$REPO/../schwung}"
if [ -f "$SCHWUNG/src/host/plugin_api_v1.h" ]; then
    diff -q <(tr -d '\r' < src/host/plugin_api_v1.h) <(tr -d '\r' < "$SCHWUNG/src/host/plugin_api_v1.h") > /dev/null \
        || { echo "FAIL: src/host/plugin_api_v1.h differs from $SCHWUNG's"; exit 1; }
    echo "plugin_api_v1.h matches Schwung's"
elif [ -n "${SCHWUNG_ROOT:-}" ]; then
    echo "FAIL: no plugin_api_v1.h under SCHWUNG_ROOT=$SCHWUNG_ROOT"; exit 1
fi

MOUNTS=(-v "$(docker_path "$REPO")":/work)
FULL=0
if [ -n "${PIANOTEQ_DIR:-}" ]; then
    [ -n "${PRESETS:-}" ] || { echo "FAIL: PIANOTEQ_DIR needs PRESETS=<presets.tsv> too"; exit 1; }
    MOUNTS+=(-v "$(docker_path "$(cd "$PIANOTEQ_DIR" && pwd)")":/ptq:ro
             -v "$(docker_path "$(cd "$(dirname "$PRESETS")" && pwd)/$(basename "$PRESETS")")":/presets.tsv:ro)
    FULL=1
fi
run_docker run --rm "${MOUNTS[@]}" -e FULL="$FULL" -e FIX="$FIX" "$IMAGE" bash /work/scripts/in-docker/test.sh
