#!/bin/sh
# Activates your Pianoteq licence on this Move. Run it yourself over SSH, so
# the serial number only ever goes from your keyboard to Pianoteq:
#
#   ssh -t ableton@move.local sh /data/UserData/pianoteq/activation/activate.sh
#
# It runs the licensed standalone headless with the same settings folders as
# the Schwung module, so the key lands where the module's Pianoteq reads it:
# /data/UserData/pianoteq/config/Modartt/Pianoteq9x.prefs. See
# LICENSE_ACTIVATION.md.
HERE=$(cd "$(dirname "$0")" && pwd)
PTQ=/data/UserData/pianoteq
SA="$HERE/pianoteq-standalone"
LOG="$HERE/activation.log"
export LD_LIBRARY_PATH="$HERE/lib"
export XDG_CONFIG_HOME="$PTQ/config" XDG_DATA_HOME="$PTQ/data" HOME="$HERE/home"
cd "$HERE" || exit 1

fail() { echo; echo "FAILED: $*"; echo "Log: $LOG"; exit 1; }

rpc_up() { python3 "$HERE/rpc.py" getInfo > /dev/null 2>&1; }

# Starts the standalone with the JSON-RPC server plus any extra arguments;
# returns once the server answers, or once the process has exited.
start_standalone() {
    "$SA" --headless --serve 127.0.0.1:8081 "$@" >> "$LOG" 2>&1 &
    PID=$!
    i=0
    while [ $i -lt 90 ]; do
        rpc_up && return 0
        kill -0 $PID 2>/dev/null || return 1
        sleep 1; i=$((i + 1))
    done
    return 1
}

# Quits through JSON-RPC so Pianoteq exits cleanly and writes its prefs.
stop_standalone() {
    python3 "$HERE/rpc.py" quit > /dev/null 2>&1
    i=0
    while kill -0 $PID 2>/dev/null && [ $i -lt 20 ]; do sleep 1; i=$((i + 1)); done
    kill $PID 2>/dev/null; sleep 1; kill -9 $PID 2>/dev/null
}

activation_info() { python3 "$HERE/rpc.py" getActivationInfo 2>/dev/null; }

# getActivationInfo answers {"result":[{"status":0,"error_msg":"Not Key File
# found, ...",...}]} when not activated (the trial: {"error_msg":"Demo"}).
# Activated means a non-zero status and no error message.
activated() {
    echo "$1" | python3 -c '
import json, sys
r = json.load(sys.stdin)["result"][0]
sys.exit(0 if r.get("status") and not r.get("error_msg") else 1)' 2>/dev/null
}
activation_error() {
    echo "$1" | python3 -c '
import json, sys
print(json.load(sys.stdin)["result"][0].get("error_msg") or "(no message)")' 2>/dev/null
}

echo "Pianoteq licence activation"
echo "==========================="
[ -x "$SA" ] || fail "no standalone at $SA (run tools/activation/deploy.sh first)"
command -v python3 > /dev/null || fail "python3 not found on this Move"
: > "$LOG"

if ! "$SA" --help 2>/dev/null | grep -i -q -- "--activate"; then
    "$SA" --version 2>/dev/null | head -n 1
    fail "this standalone has no --activate option: is it still the trial? Use the licensed download."
fi
echo "Pianoteq's own description of --activate:"
"$SA" --help 2>/dev/null | grep -i -A2 -- "--activate" | sed 's/^/    /'
echo

echo "Before continuing, Pianoteq must NOT be loaded in any Schwung slot."
echo "A loaded Pianoteq rewrites the settings file when Move powers off and"
echo "would drop the new key. (LICENSE_ACTIVATION.md, step 2)"
printf "Is no Pianoteq loaded on this Move? Type yes to continue: "
read -r ANSWER
[ "$ANSWER" = "yes" ] || { echo "Stopped. Nothing was changed."; exit 1; }

python3 -c "import urllib.request; urllib.request.urlopen('https://www.modartt.com', timeout=15)" 2>/dev/null \
    || fail "cannot reach https://www.modartt.com from this Move (network?)"

printf "Device name, as it will appear with Modartt (up to 16 characters) [Move]: "
read -r NAME
NAME=$(echo "${NAME:-Move}" | tr -d ':\t\r' | cut -c1-16)
printf "Serial number (careful with 0 and O; not shown while typing): "
stty -echo 2>/dev/null
read -r SERIAL
stty echo 2>/dev/null
echo
SERIAL=$(echo "$SERIAL" | tr -d ' \t\r')
[ -n "$SERIAL" ] || fail "no serial number entered"

mkdir -p "$HOME" "$XDG_CONFIG_HOME/Modartt" "$XDG_DATA_HOME"
STAMP=$(date +%Y%m%d-%H%M%S)
for f in "$XDG_CONFIG_HOME"/Modartt/Pianoteq*.prefs; do
    [ -f "$f" ] && cp -p "$f" "$f.before-activation-$STAMP" && echo "Backed up $(basename "$f")"
done

echo
echo "Activating \"$NAME\" (this contacts Modartt's server)..."
if start_standalone --activate "$NAME:$SERIAL"; then
    i=0
    while [ $i -lt 60 ]; do
        activated "$(activation_info)" && break
        sleep 1; i=$((i + 1))
    done
    stop_standalone
else
    # --activate may do its work and exit on its own; if it neither exited
    # nor answered within the wait, stop it.
    kill -0 $PID 2>/dev/null && { kill $PID; sleep 2; kill -9 $PID 2>/dev/null; }
    wait $PID 2>/dev/null
fi
SERIAL=
echo "Pianoteq's output:"
sed 's/^/    /' "$LOG"

echo
echo "Checking the activation with a fresh start..."
: > "$LOG.check"
LOG="$LOG.check"
start_standalone || fail "the standalone did not start for the check"
INFO=$(activation_info)
stop_standalone
echo "    $INFO"
echo "$INFO" | grep -q '"result"' || fail "no activation info returned"
activated "$INFO" || fail "not activated. Pianoteq says: $(activation_error "$INFO")
See the troubleshooting section of LICENSE_ACTIVATION.md."

echo
echo "SUCCESS: Pianoteq is activated on this Move."
ls -la "$XDG_CONFIG_HOME"/Modartt/Pianoteq*.prefs
echo "Next: load your Pianoteq set (LICENSE_ACTIVATION.md, step 5)."
