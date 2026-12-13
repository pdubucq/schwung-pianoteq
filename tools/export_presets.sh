#!/usr/bin/env bash
# Builds presets.tsv for the module from your own Pianoteq download, using its
# x86-64 Linux standalone headless in Docker (the Move cannot run the
# standalone: it needs OpenGL).
#
# Usage: tools/export_presets.sh "<path to the 'Pianoteq 9' folder>" <out.tsv>
# Then copy out.tsv to /data/UserData/pianoteq/presets.tsv on the Move.
# JOBS (default 8) sets how many presets are dumped in parallel.
# PACKS keeps only these instrument packs, e.g. PACKS="Electric,Steinway B" -
# the ones your licence includes (activate.sh prints them as "addons").
set -euo pipefail
PTQ_DIR="$(cd "$1" && pwd)"
OUT="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"
TOOLS="$(cd "$(dirname "$0")" && pwd)"
STANDALONE="$(ls "$PTQ_DIR"/x86-64bit/Pianoteq* | grep -v '\.' | head -n 1)"
[ -x "$STANDALONE" ] || { echo "no x86-64 standalone in $PTQ_DIR/x86-64bit"; exit 1; }
IN_CONTAINER="/ptq/x86-64bit/$(basename "$STANDALONE")"

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
docker build -q -t pianoteq-export - >/dev/null <<'DOCKERFILE'
FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
      libgl1 libegl1 libasound2 libfreetype6 libfontconfig1 libcurl4 ca-certificates \
    && rm -rf /var/lib/apt/lists/*
DOCKERFILE
docker_run() {
    docker run --rm -u "$(id -u):$(id -g)" -e HOME=/work/home -e JOBS="${JOBS:-8}" \
        -v "$PTQ_DIR":/ptq:ro -v "$WORK":/work pianoteq-export "$@"
}
mkdir -p "$WORK/home" "$WORK/params"
docker_run "$IN_CONTAINER" --headless --list-presets > "$WORK/list.txt"
docker_run "$IN_CONTAINER" --headless --export-lv2-presets /work/lv2 >/dev/null

# One standalone run per preset: the LV2 plugin cannot report parameter values,
# so the knobs' starting positions come from here. params/<N>.txt matches line
# N of list.txt.
cat > "$WORK/dump_params.sh" <<'SCRIPT'
standalone="$1"
dump_one() {
    "$standalone" --headless --prefs-read-only --preset "$2" --get-all-param01 \
        > "/work/params/$1.txt" 2>/dev/null
}
n=0
while IFS= read -r name; do
    n=$((n + 1))
    dump_one "$n" "$name" &
    while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do wait -n; done
done < /work/list.txt
wait
SCRIPT
echo "dumping parameters of $(wc -l < "$WORK/list.txt") presets..."
docker_run bash /work/dump_params.sh "$IN_CONTAINER"
PACK_ARGS=()
[ -n "${PACKS:-}" ] && PACK_ARGS=(--packs "$PACKS")
python3 "$TOOLS/make_presets.py" "${PACK_ARGS[@]}" "$WORK/lv2" "$WORK/list.txt" "$OUT" "$WORK/params"
