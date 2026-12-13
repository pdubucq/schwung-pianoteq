"""Checks src/pianoteq/module.json against the UI contract the plugin serves.

A synth's ui_hierarchy is asked of the plugin (Schwung's chain host forwards
synth:ui_hierarchy to it); module.json carries a copy for the chain host's own
parameter table. This keeps the two from drifting, and every key the hierarchy
names from lacking metadata in chain_params.

Usage: python3 check_contract.py <contract.json> <module.json> [--fix]
  contract.json  from `host_test --contract`
  --fix          rewrite module.json's ui_hierarchy from the plugin's
"""
import copy
import json
import sys

contract_path, module_path = sys.argv[1:3]
fix = "--fix" in sys.argv[3:]
contract = json.load(open(contract_path, encoding="utf-8"))
hierarchy = contract["ui_hierarchy"]
meta = {p["key"]: p for p in contract["chain_params"]}

problems = []
for name, level in hierarchy["levels"].items():
    for key in level.get("knobs", []):
        if key is not None and key not in meta:
            problems.append(f"level {name}: knob {key} has no chain_params entry")
    for entry in level.get("params", []):
        if "key" in entry and entry["key"] not in meta:
            problems.append(f"level {name}: param {entry['key']} has no chain_params entry")
    for field in ("list_param", "count_param", "name_param", "items_param", "select_param"):
        if field in level and not isinstance(level[field], str):
            problems.append(f"level {name}: {field} is not a key")

# module.json's copy: the same hierarchy, with each param's metadata inline.
expected = copy.deepcopy(hierarchy)
for level in expected["levels"].values():
    params = []
    for entry in level.get("params", []):
        if "key" in entry:
            full = dict(meta[entry["key"]])
            if "visible_if" in entry:
                full["visible_if"] = entry["visible_if"]
            params.append(full)
        else:
            params.append(entry)
    if "params" in level:
        level["params"] = params

module = json.load(open(module_path, encoding="utf-8"))
if module["capabilities"].get("ui_hierarchy") != expected:
    if fix:
        module["capabilities"]["ui_hierarchy"] = expected
        with open(module_path, "w", encoding="utf-8", newline="\n") as f:
            f.write(json.dumps(module, indent=2) + "\n")
        print(f"rewrote ui_hierarchy in {module_path}")
    else:
        problems.append("module.json's ui_hierarchy differs from what the plugin serves "
                        "(run ./scripts/test.sh --fix)")

for p in problems:
    print("FAIL:", p)
if problems:
    sys.exit(1)
print(f"contract OK: {len(hierarchy['levels'])} levels, {len(meta)} parameters")
