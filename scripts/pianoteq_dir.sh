# Shared by scripts/ and tools/: where the Pianoteq download lives.
#
# The default is pianoteq_binaries/ at the repository root (gitignored):
# unpack your Modartt Linux download there. Both shapes work -
#   pianoteq_binaries/arm-64bit/...                        (folder renamed)
#   pianoteq_binaries/"Pianoteq 9 Licensed"/arm-64bit/...  (dropped in as is)
# An explicit argument, or PIANOTEQ_DIR in the environment, overrides the
# default for setups that keep the download somewhere else.
#
# Prints the resolved folder (absolute path) and exits 0, or explains the
# problem on stderr and exits 1. Source this file, then call pianoteq_dir.

pianoteq_dir() { # [$1] explicit folder; else $PIANOTEQ_DIR; else the default
    local repo dir cand
    repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
    dir="${1:-${PIANOTEQ_DIR:-$repo/pianoteq_binaries}}"
    if [ -d "$dir/arm-64bit" ] || [ -d "$dir/x86-64bit" ]; then
        (cd "$dir" && pwd)
        return 0
    fi
    # One level down: the unpacked folder kept its name inside pianoteq_binaries/.
    for cand in "$dir"/*/; do
        [ -d "${cand}arm-64bit" ] || [ -d "${cand}x86-64bit" ] || continue
        (cd "$cand" && pwd)
        return 0
    done
    echo "FAIL: no Pianoteq download in $dir (no arm-64bit/ or x86-64bit/ inside)." >&2
    if [ -z "${1:-}" ] && [ -z "${PIANOTEQ_DIR:-}" ]; then
        echo "      Put your Modartt Linux download in pianoteq_binaries/ - see README.md," >&2
        echo "      or pass the folder (or set PIANOTEQ_DIR) if it lives elsewhere." >&2
    fi
    return 1
}
