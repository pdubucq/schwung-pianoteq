#!/usr/bin/env python3
"""
Convert Pianoteq copied curve strings (Velocity, Note-off, Sustain) into
the XML target format:

    <noteon x="0, ..." y="..."/>
    <noteoff x="0, ..." y="..."/>      # optional
    <sustain x="0, ..." y="..."/>      # optional

Input files can contain a single Pianoteq curve string such as:
    Velocity = [0, 1, 6, 27, 48, 58, 72, 85, 98, 112, 127; 18, 19, 18, 22, 27, 30, 40, 56, 69, 88, 112]
or just the bracketed portion `[x0, x1, ...; y0, y1, ...]`.

Usage examples:
    python pianoteq_to_xml.py --noteon vel.txt --sustain sus.txt
    python pianoteq_to_xml.py --noteon vel.txt --noteoff off.txt --sustain sus.txt -o curves.xml
    python pianoteq_to_xml.py --noteon vel.txt --noteoff off.txt --sustain sus.txt --include-flat-noteoff
"""

import argparse
import re
import sys
from pathlib import Path
from typing import List, Optional, Tuple


CURVE_RE = re.compile(r"\[([^\]]+)\]")


def parse_pianoteq_curve(text: str) -> Tuple[List[float], List[float]]:
    match = CURVE_RE.search(text)
    if not match:
        raise ValueError(f"Could not find '[x...; y...]' curve data in:{text.strip()}")

    parts = match.group(1).split(";")
    if len(parts) != 2:
        raise ValueError("Expected exactly two semicolon-separated lists (x; y).")

    xs = [float(v.strip()) for v in parts[0].split(",") if v.strip()]
    ys = [float(v.strip()) for v in parts[1].split(",") if v.strip()]

    if len(xs) != len(ys) or not xs:
        raise ValueError(f"Mismatched or empty x/y counts ({len(xs)} vs {len(ys)}).")

    return xs, ys


def normalize(values: List[float], scale: float = 127.0) -> List[float]:
    return [v / scale for v in values]


def fmt_num(v: float, decimals: int = 4) -> str:
    if abs(v) < 1e-9:
        return "0"
    if abs(v - 1.0) < 1e-9:
        return "1"
    return f"{v:.{decimals}f}".rstrip("0").rstrip(".")


def is_flat(ys: List[float], tol: float = 1e-6) -> bool:
    return (max(ys) - min(ys)) <= tol


def clamp_monotonic(ys: List[float]) -> List[float]:
    out: List[float] = []
    for y in ys:
        if not out:
            out.append(y)
        else:
            out.append(max(out[-1], y))
    return out


def format_tag(tag: str, xs: List[float], ys: List[float], decimals: int = 4) -> str:
    x_str = ", ".join(fmt_num(x, decimals) for x in xs)
    y_str = ", ".join(fmt_num(y, decimals) for y in ys)
    return f'<{tag} x="{x_str}" y="{y_str}"/>'


def load_curve_file(path: Path, scale: float, monotonic: bool) -> Tuple[List[float], List[float]]:
    raw = path.read_text(encoding="utf-8")
    xs_raw, ys_raw = parse_pianoteq_curve(raw)
    xs = normalize(xs_raw, scale)
    ys = normalize(ys_raw, scale)
    if monotonic:
        ys = clamp_monotonic(ys)
    return xs, ys


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Convert Pianoteq Velocity/Note-off/Sustain curve exports to XML."
    )
    parser.add_argument("--noteon", type=Path, help="Path to Pianoteq note-on velocity curve file.", default="velocity/noteon.txt")
    parser.add_argument("--noteoff", type=Path, help="Path to Pianoteq note-off curve file (optional).")
    parser.add_argument("--sustain", type=Path, help="Path to Pianoteq sustain pedal curve file (optional).", default="velocity/sustain.txt")
    parser.add_argument(
        "--extra",
        type=Path,
        nargs="*",
        default=[],
        help="Optional 4th (or additional) curve file(s) ignored unless mapped.",
    )
    parser.add_argument(
        "-o", "--output", type=Path, help="Optional output XML file path (prints to stdout if omitted)."
    )
    parser.add_argument(
        "--scale",
        type=float,
        default=127.0,
        help="Input divisor for normalization (default: 127).",
    )
    parser.add_argument(
        "--decimals",
        type=int,
        default=4,
        help="Max decimal places in output (default: 4).",
    )
    parser.add_argument(
        "--monotonic",
        action="store_true",
        help="Enforce non-decreasing y values (prevents slight dips like 19 -> 18).",
    )
    parser.add_argument(
        "--include-flat-noteoff",
        action="store_true",
        help="Include <noteoff> even when the curve is completely flat (default: omit flat note-off).",
    )

    args = parser.parse_args()

    if not any([args.noteon, args.noteoff, args.sustain]):
        parser.error("Provide at least one curve file (--noteon, --noteoff, or --sustain).")

    lines: List[str] = []

    if args.noteon:
        xs, ys = load_curve_file(args.noteon, args.scale, args.monotonic)
        lines.append(format_tag("noteon", xs, ys, args.decimals))

    if args.noteoff:
        xs, ys = load_curve_file(args.noteoff, args.scale, args.monotonic)
        if not is_flat(ys) or args.include_flat_noteoff:
            lines.append(format_tag("noteoff", xs, ys, args.decimals))
        else:
            print(
                f"Note: skipping flat <noteoff> curve ({fmt_num(ys[0], args.decimals)} across all x). "
                "Use --include-flat-noteoff to force output.",
                file=sys.stderr,
            )

    if args.sustain:
        xs, ys = load_curve_file(args.sustain, args.scale, args.monotonic)
        lines.append(format_tag("sustain", xs, ys, args.decimals))

    if args.extra:
        print(
            f"Note: ignoring {len(args.extra)} extra unmapped file(s): "
            + ", ".join(str(p) for p in args.extra),
            file=sys.stderr,
        )

    output_text = "".join(lines) + ""

    if args.output:
        args.output.write_text(output_text, encoding="utf-8")
        print(f"Wrote {len(lines)} tag(s) to {args.output}", file=sys.stderr)
    else:
        print(output_text, end="")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
