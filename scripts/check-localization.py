#!/usr/bin/env python3
"""Lists UI strings used in Sources/GuitarCompanion that are missing from a .strings file.

    scripts/check-localization.py            # checks el.lproj
    scripts/check-localization.py en
"""
import pathlib, re, sys

root = pathlib.Path(__file__).resolve().parent.parent
lang = sys.argv[1] if len(sys.argv) > 1 else "el"
src = root / "Sources" / "GuitarCompanion"
pattern = re.compile(r'(?:String\(localized:\s*|Text\(|Label\(|Button\(|Toggle\(|Menu\(|Section\()"((?:[^"\\]|\\.)*)"(?:,\s*bundle:\s*\.module|\s*,\s*bundle)')
used = set()
for f in src.rglob("*.swift"):
    for m in pattern.finditer(f.read_text()):
        key = m.group(1)
        # String interpolation becomes %@ / %lld in the key; skip those for manual review.
        used.add(key)
strings = (src / "Resources" / f"{lang}.lproj" / "Localizable.strings").read_text()
defined = set(re.findall(r'^"((?:[^"\\]|\\.)*)"\s*=', strings, re.M))
missing = sorted(k for k in used if k not in defined and "\\(" not in k)
for k in missing:
    print(k)
sys.exit(1 if missing else 0)
