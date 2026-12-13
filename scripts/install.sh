#!/usr/bin/env bash
# Copies the built module onto the Move.
#
# Usage:  ./scripts/install.sh
#         DEVICE=ableton@<your Move's IP> ./scripts/install.sh
#
# Needs SSH to the Move. Run it where your SSH key for the Move is: on Windows
# that is usually Git Bash.
#
# Uploads beside the live module and swaps directories by rename: overwriting
# dsp.so in place would change the pages of a copy Move has loaded in a slot
# (and crash it). Deleting the swapped-out copy afterwards is safe - a loaded
# copy keeps its inode - and it must go, or the module scan sees two modules
# with the same id.
set -euo pipefail
cd "$(dirname "$0")/.."
DEVICE="${DEVICE:-ableton@move.local}"
DEST=/data/UserData/schwung/modules/sound_generators/pianoteq

for f in dsp.so module.json help.json lib/libcurl.so.4; do
    [ -f "dist/pianoteq/$f" ] || { echo "FAIL: dist/pianoteq/$f missing. Run ./scripts/build.sh first."; exit 1; }
done

echo "=== installing to $DEVICE:$DEST ==="
ssh "$DEVICE" "rm -rf $DEST.new && mkdir -p $DEST.new /data/UserData/pianoteq/velocity"
scp -q -r dist/pianoteq/* "$DEVICE:$DEST.new/"
ssh "$DEVICE" "rm -rf $DEST.old; [ ! -d $DEST ] || mv $DEST $DEST.old; mv $DEST.new $DEST; rm -rf $DEST.old"
echo "Installed. Load Pianoteq into a slot (or reload it) to use the new version."
echo "Pianoteq itself and presets.tsv go in /data/UserData/pianoteq/ - see README.md."
