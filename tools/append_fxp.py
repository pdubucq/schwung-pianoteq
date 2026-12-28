
import sys
from pathlib import Path

# Locate the tools directory and import make_presets
PROJECT_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(PROJECT_DIR / "tools"))

import make_presets as mp


def main():
    print("\n=== Add FXP preset to presets.tsv ===\n")

    # Input preset information
    fxp_name = input("FXP filename (without .fxp): ").strip()
    category = input("Category (e.g. Grand Steinway B): ").strip()
    preset_name = input("Preset name: ").strip()

    if not fxp_name or not category or not preset_name:
        print("Error: All fields are required.")
        return

    # Locate FXP file
    fxp_path = PROJECT_DIR / "custom_presets" / f"{fxp_name}.fxp"

    if not fxp_path.is_file():
        print(f"Error: FXP file not found: {fxp_path}")
        return

    # Locate parameter dump
    dump_path = Path("/tmp") / f"{fxp_name.replace(' ', '_')}_params.txt"

    if not dump_path.is_file():
        print(f"Error: Parameter dump not found: {dump_path}")
        return

    # Read FXP and extract FTPK payload
    data = fxp_path.read_bytes()

    ftpk_idx = data.find(b"FTPK")
    if ftpk_idx == -1:
        print("Error: FTPK marker not found in FXP.")
        return

    payload = data[ftpk_idx:]
    print(f"\nFTPK at offset {ftpk_idx}, payload_bytes={len(payload)}")

    # Extract preset parameters
    dump = dump_path.read_text(encoding="utf-8")
    knobs = mp.knob_values(dump)
    state = mp.state_string(payload)

    # Append to TSV
    tsv = PROJECT_DIR / "presets.tsv"

    if not tsv.is_file():
        print("Error: presets.tsv not found.")
        return

    existing = tsv.read_text(encoding="utf-8")

    marker = f"\t{preset_name}\t"

    if marker in existing:
        print(f"\nPreset '{preset_name}' already exists. Skipping duplicate.")
        return

    row = f"{category}\t{preset_name}\t{state}\t{knobs}\n"

    with tsv.open("a", encoding="utf-8") as file:
        file.write(row)

    print(f"\nSuccessfully appended: {category} | {preset_name}")


if __name__ == "__main__":
    main()
