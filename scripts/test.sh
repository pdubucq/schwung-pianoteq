#!/usr/bin/env bash
# Tests the module on this machine (x86-64), in Docker.
#
#   ./scripts/test.sh            contract check: builds the module natively, asks
#                                it for its ui_hierarchy and chain_params, and
#                                checks src/pianoteq/module.json agrees. Needs no
#                                Pianoteq.
#   ./scripts/test.sh --fix      same, rewriting module.json's copy of the hierarchy
#
#   With the Pianoteq download in pianoteq_binaries/ (the default - see
#   scripts/pianoteq_dir.sh) and a presets.tsv in the repository root, the full
#   test against the x86-64 Pianoteq runs too: presets, knobs, effect switches,
#   amp, velocity curves, saved state, reloads and exit. An unactivated
#   licensed copy renders silence in Docker; the test detects that and reports
#   its audio-level checks as SKIP (activate a copy, or point PIANOTEQ_DIR at
#   the trial download, for real audio checks). PIANOTEQ_DIR / PRESETS
#   override for setups that keep them somewhere else.
set -euo pipefail
cd "$(dirname "$0")/.."
REPO="$(pwd)"
. scripts/docker.sh
. scripts/pianoteq_dir.sh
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
# The download: PIANOTEQ_DIR when set, else pianoteq_binaries/ if it is there.
if [ -n "${PIANOTEQ_DIR:-}" ]; then
    PIANOTEQ_DIR="$(pianoteq_dir "$PIANOTEQ_DIR")"
elif PIANOTEQ_DIR="$(pianoteq_dir 2>/dev/null)"; then
    :
else
    PIANOTEQ_DIR=""
fi
if [ -n "$PIANOTEQ_DIR" ]; then
    # The preset table: PRESETS when set, else presets.tsv in the repository root.
    if [ -z "${PRESETS:-}" ] && [ -f "$REPO/presets.tsv" ]; then
        PRESETS="$REPO/presets.tsv"
    fi
    [ -n "${PRESETS:-}" ] || { echo "FAIL: no presets.tsv. Run tools/export_presets.sh first (it needs the Pianoteq download)."; exit 1; }
    MOUNTS+=(-v "$(docker_path "$PIANOTEQ_DIR")":/ptq:ro
             -v "$(docker_path "$(cd "$(dirname "$PRESETS")" && pwd)/$(basename "$PRESETS")")":/presets.tsv:ro)
    FULL=1
fi
run_docker run --rm "${MOUNTS[@]}" -e FULL="$FULL" -e FIX="$FIX" "$IMAGE" bash /work/scripts/in-docker/test.sh
