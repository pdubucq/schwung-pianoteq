"""Build the preset table the Pianoteq module loads, from Pianoteq's own LV2 preset export.

Usage: python make_presets.py [--packs "Electric,Steinway B"] <exported_lv2_dir> <list-presets.txt> <out.tsv> [params_dir]

  --packs            optional: keep only these instrument packs, i.e. the ones
                     your licence includes (getActivationInfo "addons"). The
                     export writes one bundle per pack, named after it.
  exported_lv2_dir   output of `Pianoteq --headless --export-lv2-presets DIR`
  list-presets.txt   output of `Pianoteq --headless --list-presets` (sets the order)
  params_dir         optional: <N>.txt holding `Pianoteq --preset <line N of the
                     list> --get-all-param01` for each preset

Each exported preset is a small "lean preset" that names a factory preset. The
LV2 plugin only restores its own `:StateString`, which is that blob behind a
28-byte container header, encoded with JUCE's base64 variant -- so that is what
each output line carries, ready to hand to the plugin's state restore:

    <instrument>\t<preset name>\t<StateString>\t<knob values>

The knob values are the preset's own settings of the parameters the module puts
on its knobs (the plugin cannot be asked for them), as `key=value;...` in 0..1.
`delay_slot` names the effect slot holding the delay (0 if none), since the
effect slots are generic and each preset fills them differently.

Lines are grouped by instrument, in Pianoteq's --list-presets order.
"""
import base64
import collections
import glob
import os
import re
import struct
import sys
import unicodedata

JUCE_B64 = ".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+"

# Container header observed in Pianoteq 9.3's own saved StateString:
# magic, version, outer tag, outer size, chunk count, chunk tag, chunk size.
STATE_MAGIC, STATE_VERSION = 0xFE1398A0, 2
OUTER_TAG, CHUNK_TAG = 0x00123848, 0x38563811

LABEL_RE = re.compile(r'rdfs:label "((?:[^"\\]|\\.)*)"')
BLOB_RE = re.compile(r'"""(.*?)"""', re.S)


def ascii_fold(s: str) -> str:
    """The Move's display font is ASCII: Bösendorfer -> Bosendorfer."""
    return unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode()


def instrument_name(lean: bytes) -> str:
    """The lean preset ends with the instrument's display name as a
    length-prefixed UTF-8 string, followed by a 4-byte field."""
    end = len(lean) - 4
    for n in range(1, min(end - 4, 256)):
        if struct.unpack_from("<I", lean, end - n - 4)[0] == n:
            return lean[end - n:end].decode("utf-8", "replace")
    raise ValueError("instrument name not found in lean preset")


def juce_base64(data: bytes) -> str:
    value = int.from_bytes(data, "little")
    n = (len(data) * 8 + 5) // 6
    return f"{len(data)}." + "".join(JUCE_B64[(value >> (6 * i)) & 63] for i in range(n))


def state_string(lean: bytes) -> str:
    header = struct.pack("<IIIIIII", STATE_MAGIC, STATE_VERSION, OUTER_TAG, len(lean) + 12, 1,
                         CHUNK_TAG, len(lean))
    return juce_base64(header + lean)


# Module knob key -> name in --get-all-param01 output.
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
EFFECT_LINE_RE = re.compile(r"^(?:\(locked\) )?Eff ([123]) (.+?)=([-0-9.eE]+)\s*$")

# Effect type, from the short label of a slot's first parameter. The codes are
# what the module shows on the effect pages.
EFFECT_TYPES = [("DelMix", "delay"), ("PEQ", "eq"), ("Cmp2", "comp2"), ("Comp", "comp"),
                ("Cb", "combo"), ("MG10", "mg10"), ("Fz", "fuzz"), ("Trem", "tremolo"),
                ("Chor", "chorus"), ("Flan", "flanger"), ("Pha", "phaser"), ("Wah", "wah"),
                ("Ns", "noise"), ("Air", "air"), ("LV", "lverb"), ("Param", "empty")]
# The "Combo" amp's parameters, in slot order (param_1..5), as module knob keys.
COMBO_PARAMS = [("CbMix", "amp_mix"), ("CbTLow", "amp_bass"), ("CbTMed", "amp_mid"),
                ("CbTTrb", "amp_treble"), ("CbDrv", "amp_drive")]


def effect_type(first_param_label: str) -> str:
    for prefix, code in EFFECT_TYPES:
        if first_param_label.startswith(prefix):
            return code
    return "other"


def effect_slots(dump: str) -> dict:
    """{slot: [(label, value), ...]}: Switch first, then param_1..8."""
    slots = {}
    for line in dump.splitlines():
        m = EFFECT_LINE_RE.match(line)
        if m:
            slots.setdefault(int(m.group(1)), []).append((m.group(2), float(m.group(3))))
    return slots


def knob_values(dump: str) -> str:
    values = {}
    for line in dump.splitlines():
        m = PARAM_LINE_RE.match(line)
        if m:
            values[m.group(1)] = float(m.group(2))
    out = {key: values[name] for key, name in KNOB_PARAMS.items() if name in values}
    if len(out) != len(KNOB_PARAMS):
        return ""
    out["delay_slot"], out["delay_mix"], out["delay_switch"] = 0, 0.0, 0
    for name, value in values.items():
        m = DELAY_MIX_RE.match(name)
        if m:
            slot = int(m.group(1))
            out["delay_slot"], out["delay_mix"] = slot, value
            out["delay_switch"] = int(values.get(f"Eff {slot} Switch", 0))
            break

    slots = effect_slots(dump)
    out["amp_slot"] = 0
    for slot in (1, 2, 3):
        entries = slots.get(slot, [])
        if len(entries) < 2 or entries[0][0] != "Switch":
            out[f"fx{slot}"], out[f"fx{slot}_on"] = "empty", 0
            continue
        code = effect_type(entries[1][0])
        out[f"fx{slot}"], out[f"fx{slot}_on"] = code, int(entries[0][1] >= 0.5)
        if code == "combo" and not out["amp_slot"]:
            labels = [label for label, _ in entries[1:1 + len(COMBO_PARAMS)]]
            if labels == [label for label, _ in COMBO_PARAMS]:
                out["amp_slot"], out["amp_on"] = slot, int(entries[0][1] >= 0.5)
                for (_, key), (_, value) in zip(COMBO_PARAMS, entries[1:]):
                    out[key] = value
            else:
                print(f"warning: unexpected Combo parameters {labels}; amp knobs left out", file=sys.stderr)
    return ";".join(f"{k}={v:g}" if isinstance(v, float) else f"{k}={v}" for k, v in out.items())


def pack_of(ttl_path: str) -> str:
    """'Pianoteq 9-factory-presets-Steinway B.lv2' -> 'Steinway B'."""
    bundle = os.path.basename(os.path.dirname(ttl_path))
    return bundle.split("factory-presets-", 1)[-1].removesuffix(".lv2")


def main():
    args = sys.argv[1:]
    packs = None
    if "--packs" in args:
        i = args.index("--packs")
        packs = {p.strip() for p in args[i + 1].split(",") if p.strip()} or None
        del args[i:i + 2]
    export_dir, list_file, out_file = args[0:3]
    params_dir = args[3] if len(args) > 3 else None
    order = [line.strip() for line in open(list_file, encoding="utf-8") if line.strip()]
    position = {name: i for i, name in enumerate(order)}

    def knobs_for(name):
        if not params_dir or name not in position:
            return ""
        path = os.path.join(params_dir, f"{position[name] + 1}.txt")
        return knob_values(open(path, encoding="utf-8").read()) if os.path.exists(path) else ""

    presets = []
    skipped = collections.Counter()
    for path in glob.glob(os.path.join(export_dir, "*.lv2", "*.ttl")):
        if os.path.basename(path) == "manifest.ttl":
            continue
        pack = pack_of(path)
        if packs is not None and pack not in packs:
            skipped[pack] += 1
            continue
        text = open(path, encoding="utf-8").read()
        label, blob = LABEL_RE.search(text), BLOB_RE.search(text)
        if not label or not blob:
            continue
        name = label.group(1).replace('\\"', '"')
        lean = base64.b64decode(blob.group(1))
        presets.append((position.get(name, len(order)), name, instrument_name(lean), lean, knobs_for(name)))

    presets.sort(key=lambda p: (p[0], p[1]))
    if packs is not None:
        available = {pack_of(path) for path in glob.glob(os.path.join(export_dir, "*.lv2", "*.ttl"))}
        if packs - available:
            sys.exit(f"no such pack in the export: {', '.join(sorted(packs - available))}"
                     f" (available: {', '.join(sorted(available))})")
    groups = collections.OrderedDict()
    for p in presets:
        groups.setdefault(p[2], []).append(p)

    with open(out_file, "w", encoding="utf-8", newline="\n") as out:
        for instrument, members in groups.items():
            for _, name, _, lean, knobs in members:
                out.write(f"{ascii_fold(instrument)}\t{ascii_fold(name)}\t{state_string(lean)}\t{knobs}\n")

    with_knobs = sum(1 for p in presets if p[4])
    print(f"{len(presets)} presets in {len(groups)} instruments -> {out_file}")
    if packs is not None:
        print(f"packs kept: {', '.join(sorted(packs))}; skipped {sum(skipped.values())} presets of other packs")
    print(f"knob values for {with_knobs} presets; delay in {sum(1 for p in presets if 'delay_slot=0' not in p[4] and p[4])}")
    for instrument, members in groups.items():
        print(f"  {len(members):3d}  {instrument}")


if __name__ == "__main__":
    main()
