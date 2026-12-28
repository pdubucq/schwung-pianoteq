#!/usr/bin/env bash
# Puts your Pianoteq download on the Move: its ARM LV2 plugin as
# /data/UserData/pianoteq/pianoteq.lv2 and, optionally, a presets.tsv from
# tools/export_presets.sh. Run it where your SSH key for the Move is (Git Bash
# on Windows). Only with no Pianoteq loaded in a slot: the module would still
# be using the plugin being replaced.
#
# Usage: tools/install_pianoteq.sh ["<path to the 'Pianoteq 9' folder>"] [presets.tsv]
#   With no arguments: pianoteq_binaries/ (the default - see
#   scripts/pianoteq_dir.sh) and presets.tsv from the repository root, if there
#   is one. Pass paths only if your download lives elsewhere.
#   DEVICE     the Move, as user@address (default ableton@move.local)
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
. "$REPO/scripts/pianoteq_dir.sh"
PTQ_DIR="$(pianoteq_dir "${1:-}")"
TSV="${2:-}"
if [ -z "$TSV" ] && [ -f "$REPO/presets.tsv" ]; then
    TSV="$REPO/presets.tsv"
fi
DEVICE="${DEVICE:-ableton@move.local}"
DEST=/data/UserData/pianoteq

BUNDLE="$(find "$PTQ_DIR/arm-64bit" -maxdepth 1 -type d -name '*.lv2' | head -n 1)"
[ -n "$BUNDLE" ] || { echo "no .lv2 bundle in $PTQ_DIR/arm-64bit"; exit 1; }
echo "plugin: ${BUNDLE#"$PTQ_DIR"/}"

# Upload beside the old bundle and swap by rename, as scripts/install.sh does.
ssh "$DEVICE" "rm -rf $DEST/pianoteq.lv2.new && mkdir -p $DEST/pianoteq.lv2.new"
scp -q "$BUNDLE"/* "$DEVICE:$DEST/pianoteq.lv2.new/"
ssh "$DEVICE" "rm -rf $DEST/pianoteq.lv2.old; [ ! -d $DEST/pianoteq.lv2 ] || mv $DEST/pianoteq.lv2 $DEST/pianoteq.lv2.old; mv $DEST/pianoteq.lv2.new $DEST/pianoteq.lv2; rm -rf $DEST/pianoteq.lv2.old"

if [ -n "$TSV" ]; then
    scp -q "$TSV" "$DEVICE:$DEST/presets.tsv.new"
    ssh "$DEVICE" "mv $DEST/presets.tsv.new $DEST/presets.tsv"
    echo "presets: $(wc -l < "$TSV") lines"
fi
ssh "$DEVICE" "ls -la $DEST/pianoteq.lv2"
