#!/usr/bin/env python3
"""Offline, deterministic Tabler SVG -> Direct2D path command compiler.

The vendored MIT sources and manifest are immutable. Every input is hash
verified, and unsupported geometry/paint fails closed. SVG endpoint arcs
become D2D elliptical arcs, cubic curves remain cubic (no flattening).
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "assets/third_party/tabler"
OUTPUT = ROOT / "src/platform/TablerGeometry.inl"
TOKEN = re.compile(r"[A-Za-z]|[-+]?(?:\d*\.\d+|\d+\.?\d*)(?:[eE][-+]?\d+)?")
LENGTHS = {"M": 2, "L": 2, "H": 1, "V": 1, "C": 6, "A": 7}

def digest(data):
    return hashlib.sha256(data).hexdigest()

def parse_path(d):
    tokens = TOKEN.findall(d)
    if re.sub(r"[\s,]+", "", d) != "".join(tokens):
        raise ValueError(f"unrecognized path syntax: {d}")
    cur = (0., 0.)
    start = None
    command = None
    i = 0
    result = []
    while i < len(tokens):
        if tokens[i].isalpha():
            command = tokens[i]
            i += 1
        if command is None:
            raise ValueError("missing path command")
        kind = command.upper()
        relative = command.islower()
        if kind == "Z":
            if start is None:
                raise ValueError("close without figure")
            result.append(("Z", ()))
            cur = start
            start = None
            command = None
            continue
        n = LENGTHS[kind]
        vals = list(map(float, tokens[i:i+n]))
        if len(vals) != n:
            raise ValueError("incomplete path command")
        i += n
        def point(x, y):
            return (x + cur[0], y + cur[1]) if relative else (x, y)
        if kind == "M":
            cur = point(*vals)
            # Consecutive moves are legal and create no visible figure.
            if result and result[-1][0] == "M":
                result.pop()
            result.append(("M", cur))
            start = cur
            command = "l" if relative else "L"
        elif kind == "L":
            cur = point(*vals)
            result.append(("L", cur))
        elif kind == "H":
            cur = (vals[0] + cur[0] if relative else vals[0], cur[1])
            result.append(("L", cur))
        elif kind == "V":
            cur = (cur[0], vals[0] + cur[1] if relative else vals[0])
            result.append(("L", cur))
        elif kind == "C":
            a, b, end = point(*vals[:2]), point(*vals[2:4]), point(*vals[4:])
            result.append(("C", (*a, *b, *end)))
            cur = end
        elif kind == "A":
            rx, ry, angle, large, sweep, x, y = vals
            if large not in (0,1) or sweep not in (0,1):
                raise ValueError("invalid arc flags")
            endpoint = point(x, y)
            if endpoint != cur:
                if rx == 0 or ry == 0:
                    result.append(("L", endpoint))
                else:
                    result.append(("A", (*endpoint, abs(rx), abs(ry), angle, large, sweep)))
            cur = endpoint
    return result

def format_number(n):
    if abs(n) < 1e-8:
        n = 0
    s = f"{n:.6f}".rstrip("0").rstrip(".")
    return (s + ".0" if "." not in s else s) + "f"

def compile_svg(name, path):
    svg = ET.parse(SOURCE / path).getroot()
    if svg.get("viewBox") != "0 0 24 24":
        raise ValueError(f"unexpected viewbox: {path}")
    filled = svg.get("fill") == "currentColor"
    if not filled and (svg.get("stroke") != "currentColor" or
            svg.get("stroke-width") != "2" or svg.get("stroke-linecap") != "round"
            or svg.get("stroke-linejoin") != "round" or svg.get("fill") != "none"):
        raise ValueError(f"unexpected paint: {path}")
    commands = []
    paths = [p for p in svg if p.get("stroke") != "none"]
    for index, p in enumerate(paths):
        if p.tag.rsplit("}",1)[-1] != "path" or set(p.attrib) != {"d"}:
            raise ValueError(f"unsupported shape in {path}")
        section = parse_path(p.get("d"))
        # Restore Ferari's original page-menu glyph: two full bars and
        # a shorter third bar, keeping the MIT source intact.
        if name == "pageMenu" and index == 2:
            if section != [("M", (4.,18.)), ("L", (20.,18.))]:
                raise ValueError("page menu source changed")
            section[-1] = ("L", (14.,18.))
        commands.extend(section)
    if not commands:
        raise ValueError(f"empty glyph {name}")
    return filled, commands

def generate():
    manifest = json.loads((SOURCE / "manifest.json").read_text(encoding="utf-8"))
    assert digest((SOURCE / "LICENSE").read_bytes()) == manifest["license_sha256"]
    assert {p.relative_to(SOURCE).as_posix() for p in SOURCE.rglob("*.svg")} == set(manifest["sha256"])
    for file, expected_hash in manifest["sha256"].items():
        assert digest((SOURCE / file).read_bytes()) == expected_hash, f"source mismatch {file}"
    # Validate enum coverage even when adding a new feature later.
    enum = re.search(r"enum class Icon\s*\{(.*?)\}", (ROOT/"src/platform/Draw.h").read_text(encoding="utf-8"), re.S)
    names = [s.strip() for s in enum.group(1).split(",")]
    assert names[-1] == "count"
    assert set(names) - {"none", "logo", "count"} == set(manifest["icons"]), "unmapped Icon enum"
    out = [
        "// Generated by tools/compile_tabler.py; do not edit by hand.",
        "// Tabler Icons v" + manifest["tag"].lstrip("v") + ", MIT; " + manifest["commit"],
        "// See assets/third_party/tabler/LICENSE and manifest.json.",
        "",
    ]
    variants = []
    for name in names:
        if name not in manifest["icons"]:
            continue
        path = manifest["icons"][name]
        filled, commands = compile_svg(name, path)
        out.append(f"// {path}")
        out.append(f"static constexpr Command shape_{name}[] = {{")
        for op, args in commands:
            floats = ", ".join(map(format_number, args))
            out.append(f"    {{'{op}'" + (f", {{{floats}}}" if floats else ", {}") + "},")
        out.append("};")
        variants.append(f"    case Icon::{name}: return {{shape_{name}, std::size(shape_{name}), {'true' if filled else 'false'}}};")
    out.extend(["", "static Glyph geometryFor(Icon icon) {", "    switch(icon){", *variants,
                "    default: return {};", "    }", "}", ""])
    return "\n".join(out)

if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()
    text = generate()
    if args.check:
        if not OUTPUT.exists() or OUTPUT.read_text(encoding="utf-8") != text:
            raise SystemExit("Generated vector geometry is stale")
        print("All source SHA256 pins, enum mappings and generated paths verified.")
    else:
        OUTPUT.write_text(text, encoding="utf-8", newline="\n")
        print("Generated", OUTPUT.relative_to(ROOT))
