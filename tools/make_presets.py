"""Build the preset table the Pianoteq module loads, from Pianoteq's own LV2 preset export.

Usage:
    python make_presets.py [--packs "Electric,Steinway B"]
        [--custom-dir DIR] [--custom-only]
        <exported_lv2_dir> <list-presets.txt> <out.tsv> [params_dir]

--packs            Optional: keep only these factory instrument packs.
--custom-dir       Directory containing custom .fxp files. Matching exported
                   presets are grouped under "Custom Presets".
--custom-only      Emit only matching custom presets (for incremental refresh).

Output columns:
    <instrument>\t<preset name>\t<StateString>\t<knob values>
"""
import base64
import collections
import glob
import os
import re
import struct
import sys
import tempfile
import unicodedata

JUCE_B64 = ".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+"

STATE_MAGIC, STATE_VERSION = 0xFE1398A0, 2
OUTER_TAG, CHUNK_TAG = 0x00123848, 0x38563811

LABEL_RE = re.compile(r'rdfs:label "((?:[^"\\]|\\.)*)"')
BLOB_RE = re.compile(r'"""(.*?)"""', re.S)


def ascii_fold(s: str) -> str:
    """The module's display font is ASCII: Bösendorfer -> Bosendorfer."""
    return unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode()


def instrument_name(lean: bytes) -> str:
    """Extract the instrument display name from a lean preset."""
    end = len(lean) - 4
    for n in range(1, min(end - 4, 256)):
        if struct.unpack_from("<I", lean, end - n - 4)[0] == n:
            return lean[end - n:end].decode("utf-8", "replace")
    raise ValueError("instrument name not found in lean preset")


def juce_base64(data: bytes) -> str:
    value = int.from_bytes(data, "little")
    n = (len(data) * 8 + 5) // 6
    return f"{len(data)}." + "".join(
        JUCE_B64[(value >> (6 * i)) & 63] for i in range(n)
    )


def state_string(lean: bytes) -> str:
    header = struct.pack(
        "<IIIIIII",
        STATE_MAGIC,
        STATE_VERSION,
        OUTER_TAG,
        len(lean) + 12,
        1,
        CHUNK_TAG,
        len(lean),
    )
    return juce_base64(header + lean)


KNOB_PARAMS = {
    "dynamics": "Dynamics",
    "condition": "Condition",
    "reverb_mix": "Reverb Mix",
    "reverb_tone": "Reverb Tone",
    "reverb_lowcut": "Reverb Highpass Cutoff",
    "reverb_duration": "Reverb Duration",
}

PARAM_LINE_RE = re.compile(r"^(?:\(locked\) )?(.+?)=([-0-9.eE]+)\s*$")
DELAY_MIX_RE = re.compile(r"^Eff ([123]) DelMix$")
EFFECT_LINE_RE = re.compile(
    r"^(?:\(locked\) )?Eff ([123]) (.+?)=([-0-9.eE]+)\s*$"
)

EFFECT_TYPES = [
    ("DelMix", "delay"),
    ("PEQ", "eq"),
    ("Cmp2", "comp2"),
    ("Comp", "comp"),
    ("Cb", "combo"),
    ("MG10", "mg10"),
    ("Fz", "fuzz"),
    ("Trem", "tremolo"),
    ("Chor", "chorus"),
    ("Flan", "flanger"),
    ("Pha", "phaser"),
    ("Wah", "wah"),
    ("Ns", "noise"),
    ("Air", "air"),
    ("LV", "lverb"),
    ("Param", "empty"),
]

COMBO_PARAMS = [
    ("CbMix", "amp_mix"),
    ("CbTLow", "amp_bass"),
    ("CbTMed", "amp_mid"),
    ("CbTTrb", "amp_treble"),
    ("CbDrv", "amp_drive"),
]


def effect_type(first_param_label: str) -> str:
    for prefix, code in EFFECT_TYPES:
        if first_param_label.startswith(prefix):
            return code
    return "other"


def effect_slots(dump: str) -> dict:
    """Return {slot: [(label, value), ...]}."""
    slots = {}
    for line in dump.splitlines():
        match = EFFECT_LINE_RE.match(line)
        if match:
            slots.setdefault(int(match.group(1)), []).append(
                (match.group(2), float(match.group(3)))
            )
    return slots


def knob_values(dump: str) -> str:
    values = {}
    for line in dump.splitlines():
        match = PARAM_LINE_RE.match(line)
        if match:
            values[match.group(1)] = float(match.group(2))

    out = {
        key: values[name]
        for key, name in KNOB_PARAMS.items()
        if name in values
    }

    if len(out) != len(KNOB_PARAMS):
        return ""

    out["delay_slot"] = 0
    out["delay_mix"] = 0.0
    out["delay_switch"] = 0

    for name, value in values.items():
        match = DELAY_MIX_RE.match(name)
        if match:
            slot = int(match.group(1))
            out["delay_slot"] = slot
            out["delay_mix"] = value
            out["delay_switch"] = int(values.get(f"Eff {slot} Switch", 0))
            break

    slots = effect_slots(dump)
    out["amp_slot"] = 0

    for slot in (1, 2, 3):
        entries = slots.get(slot, [])

        if len(entries) < 2 or entries[0][0] != "Switch":
            out[f"fx{slot}"] = "empty"
            out[f"fx{slot}_on"] = 0
            continue

        code = effect_type(entries[1][0])
        out[f"fx{slot}"] = code
        out[f"fx{slot}_on"] = int(entries[0][1] >= 0.5)

        if code == "combo" and not out["amp_slot"]:
            labels = [label for label, _ in entries[1:1 + len(COMBO_PARAMS)]]

            if labels == [label for label, _ in COMBO_PARAMS]:
                out["amp_slot"] = slot
                out["amp_on"] = int(entries[0][1] >= 0.5)

                for (_, key), (_, value) in zip(COMBO_PARAMS, entries[1:]):
                    out[key] = value
            else:
                print(
                    f"warning: unexpected Combo parameters {labels}; "
                    "amp knobs left out",
                    file=sys.stderr,
                )

    return ";".join(
        f"{key}={value:g}" if isinstance(value, float)
        else f"{key}={value}"
        for key, value in out.items()
    )


def pack_of(ttl_path: str) -> str:
    bundle = os.path.basename(os.path.dirname(ttl_path))
    return bundle.split("factory-presets-", 1)[-1].removesuffix(".lv2")


def custom_preset_names(custom_dir: str | None) -> set:
    """Return custom preset filenames without .fxp, case-insensitively."""
    if not custom_dir or not os.path.isdir(custom_dir):
        return set()

    return {
        os.path.splitext(name)[0].casefold()
        for name in os.listdir(custom_dir)
        if name.lower().endswith(".fxp")
    }


def write_atomically(out_file: str, rows: list[str]) -> None:
    """Write rows beside the destination and atomically replace it."""
    directory = os.path.dirname(os.path.abspath(out_file))
    os.makedirs(directory, exist_ok=True)
    fd, temp_path = tempfile.mkstemp(prefix=".presets-", dir=directory, text=True)
    try:
        with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as out:
            out.writelines(rows)
        if os.path.exists(out_file):
            try:
                os.chmod(temp_path, os.stat(out_file).st_mode & 0o777)
            except OSError:
                pass
        os.replace(temp_path, out_file)
    except Exception:
        try:
            os.unlink(temp_path)
        except OSError:
            pass
        raise


def main():
    args = sys.argv[1:]
    packs = None
    custom_dir = None
    custom_only = False

    while args and args[0].startswith("--"):
        option = args.pop(0)
        if option == "--packs":
            if not args:
                sys.exit("--packs requires a comma-separated value")
            packs = {p.strip() for p in args.pop(0).split(",") if p.strip()} or None
        elif option == "--custom-dir":
            if not args:
                sys.exit("--custom-dir requires a directory")
            custom_dir = args.pop(0)
        elif option == "--custom-only":
            custom_only = True
        else:
            sys.exit(f"unknown option: {option}")

    if len(args) < 3:
        sys.exit(
            "usage: make_presets.py [--packs PACKS] [--custom-dir DIR] "
            "[--custom-only] EXPORT_DIR LIST_FILE OUT_FILE [PARAMS_DIR]"
        )

    if custom_only and not custom_dir:
        sys.exit("--custom-only requires --custom-dir")

    export_dir, list_file, out_file = args[:3]
    params_dir = args[3] if len(args) > 3 else None
    custom_names = custom_preset_names(custom_dir)

    with open(list_file, encoding="utf-8") as file:
        order = [line.strip() for line in file if line.strip()]

    # User presets are listed bank-qualified ("My Presets/<name>") while their
    # LV2 labels are bare; index them under the bare name too so labels find
    # their parameter dump. Factory names never contain "/", so they are
    # unaffected - and a bare user name never displaces a factory namesake.
    position = {name: i for i, name in enumerate(order)}
    for i, name in enumerate(order):
        if "/" in name:
            position.setdefault(name.rsplit("/", 1)[-1], i)

    def knobs_for(name):
        if not params_dir or name not in position:
            return ""
        path = os.path.join(params_dir, f"{position[name] + 1}.txt")
        if not os.path.exists(path):
            return ""
        with open(path, encoding="utf-8") as file:
            return knob_values(file.read())

    presets = []
    skipped = collections.Counter()

    for path in glob.glob(os.path.join(export_dir, "*.lv2", "*.ttl")):
        if os.path.basename(path) == "manifest.ttl":
            continue

        pack = pack_of(path)
        with open(path, encoding="utf-8") as file:
            ttl = file.read()

        label = LABEL_RE.search(ttl)
        blob = BLOB_RE.search(ttl)
        if not label or not blob:
            continue

        name = label.group(1).replace('\\"', '"')
        is_custom = name.casefold() in custom_names

        if custom_only and not is_custom:
            continue

        if packs is not None and pack not in packs and not is_custom:
            skipped[pack] += 1
            continue

        lean = base64.b64decode(blob.group(1))
        instrument = "Custom Presets" if is_custom else instrument_name(lean)

        presets.append((
            position.get(name, len(order)),
            name,
            instrument,
            lean,
            knobs_for(name),
        ))

    presets.sort(key=lambda preset: (preset[0], preset[1]))

    if packs is not None and not custom_only:
        available = {
            pack_of(path)
            for path in glob.glob(os.path.join(export_dir, "*.lv2", "*.ttl"))
        }
        if packs - available:
            sys.exit(
                f"no such pack in the export: {', '.join(sorted(packs - available))} "
                f"(available: {', '.join(sorted(available))})"
            )

    if custom_only and not presets:
        sys.exit(
            "no custom presets matched the FXP filenames in the LV2 export; "
            "existing preset table was not changed"
        )

    groups = collections.OrderedDict()
    for preset in presets:
        groups.setdefault(preset[2], []).append(preset)

    rows = []
    for instrument, members in groups.items():
        for _, name, _, lean, knobs in members:
            rows.append(
                f"{ascii_fold(instrument)}\t"
                f"{ascii_fold(name)}\t"
                f"{state_string(lean)}\t"
                f"{knobs}\n"
            )

    write_atomically(out_file, rows)

    with_knobs = sum(1 for preset in presets if preset[4])
    print(f"{len(presets)} presets in {len(groups)} instruments -> {out_file}")

    if packs is not None:
        print(
            f"packs kept: {', '.join(sorted(packs))}; "
            f"skipped {sum(skipped.values())} presets of other packs"
        )

    print(
        f"knob values for {with_knobs} presets; "
        f"delay in {sum(1 for p in presets if 'delay_slot=0' not in p[4] and p[4])}"
    )
    for instrument, members in groups.items():
        print(f"  {len(members):3d}  {instrument}")


if __name__ == "__main__":
    main()
