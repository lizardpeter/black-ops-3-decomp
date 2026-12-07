#!/usr/bin/env python3
"""Extract structured tables from an original ELF with symbols and DWARF (the PS4 prototype builds) into
analysis/<build>/, in the same layout tools/pdb/extract.py writes for a PDB + MAP, so publish.py, symbols.py and
the matcher treat both kinds of reference build alike.

Generated output only. Re-running on the same ELF reproduces identical files.

    python3 tools/elf/extract.py <build-id> <elf>

Needs llvm-readelf, llvm-cxxfilt, llvm-dwarfdump and llvm-symbolizer (apt install llvm).

Writes:
  analysis/<build>/pdb/sections.tsv    section index, name, virtual address, size
  analysis/<build>/pdb/modules.tsv     one row per DWARF compile unit: index, source (comp_dir + name), producer
  analysis/<build>/pdb/functions.tsv   every FUNC symbol: va, size, name, scope, module, module_source,
                                       line_source, line, type (the full demangled signature)
  analysis/<build>/pdb/lines.tsv       function start -> (source file, line) from the DWARF line table
  analysis/<build>/map/publics.tsv     every FUNC/OBJECT symbol as a linker-map public: va, name (mangled), flags
                                       ('f' function, 'd' data; 'l' local binding), lib, obj (the compile unit's source)
  analysis/<build>/pdb/inputs.tsv      the ELF's sha256

VAs are the ELF virtual addresses plus the build's `image_base` from target.toml (default 0), formatted like
Ghidra's (%09X). Source paths are made relative with target.toml `source_roots`, as for a PDB.
"""
import bisect
import hashlib
import json
import re
import subprocess
import sys
import tomllib
from pathlib import Path, PureWindowsPath

ROOT = Path(__file__).resolve().parents[2]
CFG = tomllib.loads((ROOT / "target.toml").read_text())
SRC_PREFIXES = sorted((r.lower().rstrip("\\") + "\\" for r in CFG.get("source_roots", [])), key=len, reverse=True)


def run(*args, stdin=None):
    return subprocess.run(args, input=stdin, capture_output=True, text=True, check=True).stdout


def winpath(path: str) -> str:
    """Normalise a DWARF path (mixed slashes, '..') to one Windows path."""
    p = path.replace("/", "\\")
    parts = []
    for part in p.split("\\"):
        if part == "..":
            if parts:
                parts.pop()
        elif part not in ("", "."):
            parts.append(part)
    drive = parts[0] if parts and re.fullmatch(r"[A-Za-z]:", parts[0]) else ""
    return "\\".join(parts) if drive else "\\".join(parts)


def rel_source(path: str) -> str:
    """Original absolute Windows path -> repo-style relative path ('qcommon/common.cpp')."""
    if not path:
        return ""
    path = winpath(path)
    low = path.lower()
    for pre in SRC_PREFIXES:
        if low.startswith(pre):
            return path[len(pre):].replace("\\", "/")
    p = re.sub(r"^[a-zA-Z]:\\", "", path)
    return "<external>/" + p.replace("\\", "/")


def tsv(path: Path, header, rows):
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, "w", newline="\n") as f:
        f.write("\t".join(header) + "\n")
        for r in rows:
            f.write("\t".join("" if v is None else str(v).replace("\t", " ").replace("\n", " ") for v in r) + "\n")


def sections(elf):
    out = []
    for line in run("llvm-readelf", "-SW", str(elf)).splitlines():
        m = re.match(r"\s*\[\s*(\d+)\]\s+(\S+)\s+\S+\s+([0-9a-f]{16})\s+[0-9a-f]+\s+([0-9a-f]+)", line)
        if m and m.group(2) != "NULL":
            out.append((int(m.group(1)), m.group(2), int(m.group(3), 16), int(m.group(4), 16)))
    return out


def symbols(elf):
    """FUNC and OBJECT symbols with a section and a nonzero address: (va, size, kind, bind, mangled)."""
    out = []
    for line in run("llvm-readelf", "-sW", str(elf)).splitlines():
        f = line.split()
        if len(f) < 8 or not f[0].endswith(":") or f[3] not in ("FUNC", "OBJECT") or f[6] in ("UND", "ABS"):
            continue
        va = int(f[1], 16)
        size = int(f[2], 0) if not f[2].startswith("0x") else int(f[2], 16)
        out.append((va, size, f[3], f[4], f[7]))
    return sorted(set(out))


def compile_units(elf):
    """[(cu_offset, source, producer, [(lo, hi), ...])] from the top-level DIEs: name, comp_dir, producer and the
    unit's code ranges (DW_AT_low_pc/high_pc or a DW_AT_ranges list). .debug_aranges covers only some units in
    these builds, so the units' own ranges are the source of truth."""
    cus, cur, in_ranges = [], None, False
    for line in run("llvm-dwarfdump", "--debug-info", "-r", "0", str(elf)).splitlines():
        m = re.match(r"(0x[0-9a-f]+): Compile Unit:", line)
        if m:
            cur = {"off": int(m.group(1), 16), "name": "", "comp_dir": "", "producer": "", "low": None, "high": None,
                   "ranges": []}
            cus.append(cur)
            in_ranges = False
            continue
        if cur is None:
            continue
        m = re.match(r"\s+\[(0x[0-9a-f]+), (0x[0-9a-f]+)\)", line)
        if in_ranges and m:
            lo, hi = int(m.group(1), 16), int(m.group(2), 16)
            if hi > lo:
                cur["ranges"].append((lo, hi))
            continue
        in_ranges = False
        m = re.match(r"\s+DW_AT_(\w+)\s+\((.*)", line)
        if not m:
            continue
        attr, val = m.group(1), m.group(2)
        if attr in ("name", "comp_dir", "producer") and not cur[attr]:
            s = re.search(r'"(.*)"\)$', val)
            if s:
                cur[attr] = s.group(1).encode().decode("unicode_escape")
        elif attr == "low_pc":
            cur["low"] = int(val.split(")")[0], 16)
        elif attr == "high_pc":
            cur["high"] = int(val.split(")")[0], 16)
        elif attr == "ranges":
            in_ranges = True
    out = []
    for c in cus:
        name = c["name"]
        full = name if re.match(r"^[A-Za-z]:[\\/]", name) else (c["comp_dir"] + "\\" + name if c["comp_dir"] else name)
        ranges = list(c["ranges"])
        if c["low"] is not None and c["high"] is not None:
            # DWARF 4 allows high_pc as an offset from low_pc; llvm-dwarfdump prints the absolute address either way
            hi = c["high"] if c["high"] > c["low"] else c["low"] + c["high"]
            if hi > c["low"]:
                ranges.append((c["low"], hi))
        out.append((c["off"], winpath(full), c["producer"], ranges))
    return out


def aranges(elf):
    """[(start, end, cu_offset)] from .debug_aranges (partial in these builds; merged with the units' ranges)."""
    out, cu = [], None
    for line in run("llvm-dwarfdump", "--debug-aranges", str(elf)).splitlines():
        m = re.search(r"cu_offset = (0x[0-9a-f]+)", line)
        if m:
            cu = int(m.group(1), 16)
            continue
        m = re.match(r"\[(0x[0-9a-f]+), (0x[0-9a-f]+)\)", line)
        if m and cu is not None:
            lo, hi = int(m.group(1), 16), int(m.group(2), 16)
            if hi > lo:
                out.append((lo, hi, cu))
    return out


def demangle(names, params):
    args = ["llvm-cxxfilt"] + ([] if params else ["-p"])
    res = run(*args, stdin="\n".join(names) + "\n").split("\n")
    return res[:len(names)]


def line_info(elf, addrs):
    """{va: (file, line)} from the line table, in one llvm-symbolizer pass."""
    out = {}
    text = run("llvm-symbolizer", f"--obj={elf}", "--output-style=JSON", "--inlining=false", "--functions=none",
               stdin="\n".join(f"0x{a:x}" for a in addrs) + "\n")
    for line in text.splitlines():
        if not line.strip():
            continue
        o = json.loads(line)
        frames = o.get("Symbol") or []
        if frames and frames[0].get("FileName"):
            out[int(o["Address"], 16)] = (frames[0]["FileName"], frames[0].get("Line", 0))
    return out


def main():
    build_id, elf = sys.argv[1], Path(sys.argv[2])
    build = next(b for b in CFG["build"] if b["id"] == build_id)
    base = int(str(build.get("image_base", "0")), 16)
    out = ROOT / "analysis" / build_id
    hx = lambda v: f"{base + v:09X}"

    secs = sections(elf)
    tsv(out / "pdb" / "sections.tsv", ["index", "name", "va", "vsize"],
        [[i, n, hx(a) if a else "", f"{s:X}"] for i, n, a, s in secs])
    alloc = [(a, a + s) for _, n, a, s in secs if a or n == ".text"]

    cus = compile_units(elf)
    cu_index = {off: i for i, (off, _, _, _) in enumerate(cus)}
    cu_src = {off: rel_source(src) for off, src, _, _ in cus}
    tsv(out / "pdb" / "modules.tsv", ["module", "source", "producer"],
        [[i, rel_source(src), prod] for i, (_, src, prod, _) in enumerate(cus)])

    # Code ranges of every unit. Inline/template functions emitted in several units (COMDAT) keep one copy, yet
    # every unit that emitted one still claims its range, so an address can sit in several units' ranges.
    ivs = sorted({(lo, hi, off) for off, _, _, rs in cus for lo, hi in rs} | set(aranges(elf)))
    starts = [r[0] for r in ivs]
    longest = max((hi - lo for lo, hi, _ in ivs), default=0)

    def cus_of(va):
        i = bisect.bisect_right(starts, va) - 1
        hits = []
        while i >= 0 and va - ivs[i][0] < longest:
            if va < ivs[i][1]:
                hits.append(ivs[i][2])
            i -= 1
        return sorted(set(hits))

    def cu_of(va, line_source=""):
        """The unit owning va. Where several claim it (COMDAT), the one whose source file holds the function's first
        line wins, then the lowest unit offset; such a pick is flagged by cu_shared."""
        hits = cus_of(va)
        for h in hits:
            if line_source and cu_src[h] == line_source:
                return h
        return hits[0] if hits else None

    syms = [s for s in symbols(elf) if any(lo <= s[0] < hi for lo, hi in alloc)]
    funcs = [s for s in syms if s[2] == "FUNC"]
    mangled = [s[4] for s in syms]
    full = dict(zip(mangled, demangle(mangled, True)))
    short = dict(zip(mangled, demangle(mangled, False)))
    lines = line_info(elf, sorted({s[0] for s in funcs}))

    frows, lrows = [], {}
    for va, size, _, bind, name in funcs:
        src, ln = lines.get(va, ("", ""))
        src = rel_source(src) if src else ""
        cu = cu_of(va, src)
        frows.append([hx(va), size, short[name], "local" if bind == "LOCAL" else "global",
                      cu_index.get(cu, ""), cu_src.get(cu, ""), src, ln, full[name]])
        if src:
            lrows[hx(va)] = (src, ln)
    tsv(out / "pdb" / "functions.tsv",
        ["va", "size", "name", "scope", "module", "module_source", "line_source", "line", "type"], frows)
    tsv(out / "pdb" / "lines.tsv", ["va", "source", "line"], [[va, s, ln] for va, (s, ln) in sorted(lrows.items())])
    tsv(out / "map" / "publics.tsv", ["va", "name", "flags", "lib", "obj"],
        [[hx(va), name, ("f" if kind == "FUNC" else "d") + ("l" if bind == "LOCAL" else ""), "",
          cu_src.get(cu_of(va), "") if kind == "FUNC" else ""] for va, size, kind, bind, name in syms])
    h = hashlib.sha256()
    with open(elf, "rb") as f:
        while chunk := f.read(1 << 20):
            h.update(chunk)
    tsv(out / "pdb" / "inputs.tsv", ["role", "file", "sha256"], [["elf", elf.name, h.hexdigest()]])
    print(f"{build_id}: {len(cus)} compile units, {len(funcs)} functions ({len(lrows)} with lines), "
          f"{len(syms) - len(funcs)} data symbols")


if __name__ == "__main__":
    main()
