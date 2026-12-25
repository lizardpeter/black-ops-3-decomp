#!/usr/bin/env python3
"""The names of the Store build's dvars, for the console's completion (P0101): enhanced/universal/dvar_names.inc.

The Store build registers most dvars by the hash of their name and drops the name. The PS4 builds still have the names, so
every hash the Store build (its pseudocode in analysis/) or the enhanced build registers is looked up among the words of the
PS4 builds' strings, our sources and records/names.tsv. A 32-bit hash of 3,200 dvars against some 50,000 words gives a wrong
name about once in 25 runs of chance, so a name found is taken as the name.

    python3 tools/console/dvar_names.py [--check]
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "enhanced" / "universal" / "dvar_names.inc"
WORD = re.compile(r"[A-Za-z_][\w.]{2,63}")


def dvar_hash(name):
    value = 0x4B9ACE2F
    for byte in name.lower().encode() + b"\0":
        value = ((value ^ byte) * 0x1000193) & 0xFFFFFFFF
    return value


def text(path):
    return path.read_text(errors="replace")


def candidates():
    """Words that may be names; of two that differ in case, the one a PS4 build registers, else the first."""
    found = {}
    registered = re.compile(r'Dvar_Register\w+\(\s*"(' + WORD.pattern + ')"')
    quoted = re.compile(r'"(' + WORD.pattern + ')"')
    ps4 = [text(p) for build in ("PS4_Beta_Release", "PS4_Beta_Ship")
           for p in sorted((ROOT / "analysis" / build / "pseudocode").rglob("*.c"))]
    for pattern in (registered, quoted):
        for source in ps4:
            for name in pattern.findall(source):
                found.setdefault(dvar_hash(name), name)
    ours = [ROOT / "records" / "names.tsv"]
    for folder in ("src", "enhanced"):
        ours += sorted(p for p in (ROOT / folder).rglob("*.cpp"))
    for path in ours:
        for name in WORD.findall(text(path)):
            found.setdefault(dvar_hash(name), name)
    return found


def registrations():
    hashes = set()
    for path in sorted((ROOT / "analysis" / "BlackOps3_MSStore" / "pseudocode").rglob("*.c")):
        hashes |= {int(h, 16) for h in re.findall(r"FUN_1423a[0-9a-f]{4}\((0x[0-9a-f]{6,8}),&DAT_142eeff56", text(path))}
    for path in sorted((ROOT / "enhanced").rglob("*.cpp")):
        hashes |= {int(h, 16) for h in re.findall(r"Dvar_Register\w+\((0x[0-9A-Fa-f]{6,8}),", text(path))}
    return hashes


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true", help="only say whether the file is current")
    check = parser.parse_args().check
    names, hashes = candidates(), registrations()
    known = sorted((h, names[h]) for h in hashes if h in names)
    lines = [f"// Written by tools/console/dvar_names.py: {len(known)} of the {len(hashes)} dvars registered by hash, by hash.\n"]
    lines += [f'{{0x{h:08X}, "{name}"}},\n' for h, name in known]
    content = "".join(lines)
    if check:
        if not OUT.exists() or OUT.read_text() != content:
            sys.exit(f"{OUT.relative_to(ROOT)} is not current: run tools/console/dvar_names.py")
    else:
        OUT.write_text(content)
    print(f"{len(known)} names of {len(hashes)} dvars")


if __name__ == "__main__":
    main()
