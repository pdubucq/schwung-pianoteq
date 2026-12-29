#!/usr/bin/env bash
# Build presets.tsv from Pianoteq's x86-64 Linux standalone headless in Docker.
#
# Usage:
#   tools/export_presets.sh                          pianoteq_binaries/ -> presets.tsv
#   tools/export_presets.sh "<Pianoteq folder>" <out.tsv>   explicit paths
#   tools/export_presets.sh --custom-only [same args]       refresh custom presets only
#
# With no arguments the Pianoteq download is read from pianoteq_binaries/ (the
# default - see scripts/pianoteq_dir.sh) and the table is written to presets.tsv
# in the repository root.
#
# Custom FXP files in ../custom_presets are grouped under "Custom Presets".
# --custom-only refreshes that group without dumping factory-preset parameters.
#
# JOBS (default 8) sets parallel parameter dumps.
# PACKS keeps only these factory instrument packs, e.g. PACKS="Electric,Steinway B".

set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
. "$REPO/scripts/pianoteq_dir.sh"

CUSTOM_ONLY=0
if [[ "${1:-}" == "--custom-only" ]]; then
    CUSTOM_ONLY=1
    shift
fi

if [[ $# -gt 2 ]]; then
    echo "usage: $0 [--custom-only] [<Pianoteq folder>] [<out.tsv>]" >&2
    exit 2
fi

PTQ_DIR="$(pianoteq_dir "${1:-}")"
OUT_ARG="${2:-$REPO/presets.tsv}"
OUT_DIR="$(cd "$(dirname "$OUT_ARG")" && pwd)"
OUT="$OUT_DIR/$(basename "$OUT_ARG")"
TOOLS="$(cd "$(dirname "$0")" && pwd)"
CUSTOM_DIR="$TOOLS/../custom_presets"

STANDALONE=""
for candidate in "$PTQ_DIR"/x86-64bit/Pianoteq*; do
    if [[ -f "$candidate" && "$(basename "$candidate")" != *.* ]]; then
        STANDALONE="$candidate"
        break
    fi
done

if [[ -z "$STANDALONE" ]]; then
    echo "no x86-64 standalone in $PTQ_DIR/x86-64bit" >&2
    exit 1
fi

IN_CONTAINER="/ptq/x86-64bit/$(basename "$STANDALONE")"

shopt -s nullglob
CUSTOM_FILES=("$CUSTOM_DIR"/*.fxp)
shopt -u nullglob

if (( CUSTOM_ONLY )) && (( ${#CUSTOM_FILES[@]} == 0 )); then
    echo "no .fxp files found in $CUSTOM_DIR; refusing to change $OUT" >&2
    exit 1
fi

if (( CUSTOM_ONLY )) && [[ ! -f "$OUT" ]]; then
    echo "cannot use --custom-only: $OUT does not exist yet; run a full export first" >&2
    exit 1
fi

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

docker build -q -t pianoteq-export - >/dev/null <<'DOCKERFILE'
FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
      libgl1 libegl1 libasound2 libfreetype6 libfontconfig1 libcurl4 ca-certificates \
    && rm -rf /var/lib/apt/lists/*
DOCKERFILE

docker_run() {
    docker run --rm \
        -u "$(id -u):$(id -g)" \
        -e HOME=/work/home \
        -e JOBS="${JOBS:-8}" \
        -v "$PTQ_DIR":/ptq:ro \
        -v "$WORK":/work \
        pianoteq-export "$@"
}

mkdir -p "$WORK/home" "$WORK/params"
mkdir -p "$WORK/home/.local/share/Modartt/Pianoteq/Presets/My Presets"

if (( ${#CUSTOM_FILES[@]} > 0 )); then
    cp "${CUSTOM_FILES[@]}" \
        "$WORK/home/.local/share/Modartt/Pianoteq/Presets/My Presets/"
fi

docker_run "$IN_CONTAINER" --headless --list-presets > "$WORK/list.txt"

# The LV2 export supplies the lean state blobs. Parameter dumps, which are the
# slow part, are restricted to custom presets in --custom-only mode. The export
# covers builtin presets only unless told otherwise, so custom_presets/ (which
# land in the user bank "My Presets") need a second pass with
# --export-presets-filter user; --custom-only skips the builtin pass entirely.
if (( CUSTOM_ONLY )); then
    docker_run "$IN_CONTAINER" --headless \
        --export-presets-filter user --export-lv2-presets /work/lv2 >/dev/null
else
    docker_run "$IN_CONTAINER" --headless --export-lv2-presets /work/lv2 >/dev/null
    docker_run "$IN_CONTAINER" --headless \
        --export-presets-filter user --export-lv2-presets /work/lv2 >/dev/null
fi

python3 - "$WORK/list.txt" "$CUSTOM_DIR" "$WORK/dump-jobs.tsv" "$CUSTOM_ONLY" <<'PY'
import os
import sys

list_file, custom_dir, jobs_file, custom_only = sys.argv[1:]
custom_only = custom_only == "1"
custom_names = {
    os.path.splitext(name)[0].casefold()
    for name in os.listdir(custom_dir)
    if name.lower().endswith(".fxp")
} if os.path.isdir(custom_dir) else set()

with open(list_file, encoding="utf-8") as src, open(jobs_file, "w", encoding="utf-8") as dst:
    for line_number, raw in enumerate(src, 1):
        name = raw.strip()
        if not name:
            continue
        # User presets are listed bank-qualified ("My Presets/<name>"); match
        # on the bare name, but keep the full name for --preset.
        stem = name.rsplit("/", 1)[-1]
        if custom_only and stem.casefold() not in custom_names:
            continue
        dst.write(f"{line_number}\t{name}\n")
PY

cat > "$WORK/dump_params.sh" <<'SCRIPT'
#!/usr/bin/env bash
set -euo pipefail

standalone="$1"

dump_one() {
    "$standalone" \
        --headless \
        --prefs-read-only \
        --preset "$2" \
        --get-all-param01 \
        > "/work/params/$1.txt" 2>/dev/null
}

while IFS=$'\t' read -r index name; do
    [[ -n "$index" && -n "$name" ]] || continue
    dump_one "$index" "$name" &

    while (( $(jobs -rp | wc -l) >= JOBS )); do
        wait -n
    done
done < /work/dump-jobs.tsv

wait
SCRIPT

chmod +x "$WORK/dump_params.sh"

DUMP_COUNT="$(wc -l < "$WORK/dump-jobs.tsv" | tr -d ' ')"
if (( CUSTOM_ONLY )); then
    echo "dumping parameters of $DUMP_COUNT custom presets..."
else
    echo "dumping parameters of $DUMP_COUNT presets..."
fi

if [[ -n "${JOBS:-}" && ! "${JOBS}" =~ ^[1-9][0-9]*$ ]]; then
    echo "JOBS must be a positive integer" >&2
    exit 2
fi

docker_run bash /work/dump_params.sh "$IN_CONTAINER"

PACK_ARGS=()
if [[ -n "${PACKS:-}" ]]; then
    PACK_ARGS=(--packs "$PACKS")
fi

if (( CUSTOM_ONLY )); then
    CUSTOM_TSV="$WORK/custom.tsv"
    python3 "$TOOLS/make_presets.py" \
        "${PACK_ARGS[@]}" \
        --custom-dir "$CUSTOM_DIR" \
        --custom-only \
        "$WORK/lv2" \
        "$WORK/list.txt" \
        "$CUSTOM_TSV" \
        "$WORK/params"

    if [[ ! -s "$CUSTOM_TSV" ]]; then
        echo "no matching custom presets were exported; leaving $OUT unchanged" >&2
        exit 1
    fi

    # Build the replacement beside OUT, then rename it into place. This keeps
    # the existing TSV intact if export or merge fails.
    MERGED="$(mktemp "$OUT_DIR/.$(basename "$OUT").XXXXXX")"
    trap 'rm -rf "$WORK"; rm -f "${MERGED:-}"' EXIT

    awk -F '\t' '$1 != "Custom Presets"' "$OUT" > "$MERGED"
    cat "$CUSTOM_TSV" >> "$MERGED"

    if [[ -e "$OUT" ]]; then
        chmod --reference="$OUT" "$MERGED" 2>/dev/null || true
    fi
    mv -f "$MERGED" "$OUT"
    echo "updated Custom Presets in $OUT (factory rows preserved)"
else
    python3 "$TOOLS/make_presets.py" \
        "${PACK_ARGS[@]}" \
        --custom-dir "$CUSTOM_DIR" \
        "$WORK/lv2" \
        "$WORK/list.txt" \
        "$OUT" \
        "$WORK/params"
fi
