#!/usr/bin/env python3
"""Build the libraries in external/ for Windows x64 and look for what they contain in the original Store exes.

    python3 tools/external/check.py [--write]    -> build/external/, records/external.tsv

Needs mingw-w64 and yasm, and the three exes (tools/fetch_originals.py <build> originals --only exe).
T7_ORIGINALS names another directory for them.

The exes were built by another compiler, so its code can't be compared directly. Two things don't depend on the compiler:

- Constants: every named read-only table of 16 bytes or more without relocations (quantiser tables, Huffman codes,
  S-boxes), and every string literal of 8 characters or more that only one unit has (an assert's "in != NULL" says
  nothing about which unit is linked), is looked up in the exe's data sections.
- Assembly: libvpx's .asm files go through the same assembler syntax to the same instructions, so each routine is looked
  up in each exe's code with its relocated bytes masked. A hit in one place only gives the routine's address; two
  routines with the same bytes are left out.

A unit "seen" in the exe has at least one distinctive hit, and only those are recorded. One that isn't seen may still be linked (it may hold no
constants), so this proves presence and version, never absence. --write records the result; without it the result must
equal the record. Nothing here is a claim that the compiled library behaves as the exe's copy: that takes a differential
test, function by function.
"""
import glob
import os
import re
import shutil
import struct
import subprocess
import sys
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import pefile

ROOT = Path(__file__).resolve().parents[2]
EXTERNAL = ROOT / "external"
OUT = ROOT / "build" / "external"
RECORD = ROOT / "records" / "external.tsv"
sys.path.insert(0, str(Path(__file__).resolve().parent))
from libraries import LIBRARIES  # noqa: E402

BUILDS = ("BlackOps3_MSStore",)
CC = "x86_64-w64-mingw32-gcc"
ML = shutil.which("llvm-ml") or next(iter(sorted(glob.glob("/usr/lib/llvm-*/bin/llvm-ml"), reverse=True)), "llvm-ml")
CFLAGS = ["-O2", "-w", "-std=gnu89", "-fdata-sections", "-ffunction-sections", "-fno-merge-constants"]
MIN_TABLE, MIN_STRING, MIN_CODE = 16, 8, 32


def run(cmd, cwd=None):
    r = subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True, text=True)
    if r.returncode:
        sys.exit(f"{' '.join(map(str, cmd))}\n{(r.stdout + r.stderr)[-4000:]}")


def build(lib):
    """{unit: object file} of one library."""
    src, out = EXTERNAL / lib["dir"], OUT / lib["name"]
    out.mkdir(parents=True, exist_ok=True)
    if lib.get("configure"):
        env = f"CROSS={CC[:-3]}"
        run(["env", env, src / "configure", "--target=x86_64-win64-gcc", "--disable-examples", "--disable-install-docs",
             "--disable-unit-tests", "--enable-runtime-cpu-detect",
             "--extra-cflags=-fdata-sections -fno-merge-constants"], cwd=out)
        run(["make", f"-j{os.cpu_count()}"], cwd=out)
        return {o.relative_to(out).as_posix()[:-2]: o for o in sorted(out.rglob("*.o"))
                if (src / o.relative_to(out).as_posix()[:-2]).is_file()}
    skip = {p for g in lib.get("skip", []) for p in src.glob(g)}
    units = [p for g in lib["units"] for p in sorted(src.glob(g)) if p not in skip]
    flags = CFLAGS + lib["flags"] + [f"-I{EXTERNAL / i}" for i in lib["includes"]] + [f"-I{src}"]
    objs = {p.relative_to(src).as_posix(): out / p.relative_to(src).with_suffix(".o") for p in units}
    asm = {u: out / (u + ".o") for u in lib.get("asm", [])}
    for o in [*objs.values(), *asm.values()]:
        o.parent.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        list(pool.map(lambda u: run([CC, *flags, "-c", src / u, "-o", objs[u]]), objs))
    for u, o in asm.items():
        # llvm-ml doesn't take a bracketed expression in EQU; as text it means the same
        text = re.sub(r"(?im)^(\w+\s+)equ(\s*)(\[[^\]]*\])", r"\1textequ\2<\3>", (src / u).read_text("latin1"))
        copy = o.with_suffix("")
        copy.write_text(text, "latin1")
        run([ML, "-m64", "-c", f"-Fo{o}", copy])
    return objs | asm


def coff(path):
    """[(section name, bytes, relocated byte offsets, [(offset, symbol)], characteristics)] of an x64 COFF object."""
    d = path.read_bytes()
    _, nsec, _, symoff, nsym, _, _ = struct.unpack_from("<HHIIIHH", d)
    strtab = symoff + 18 * nsym

    def name(raw):
        if raw[:4] == b"\0\0\0\0":
            o = strtab + struct.unpack_from("<I", raw, 4)[0]
            return d[o:d.index(b"\0", o)].decode()
        raw = raw.rstrip(b"\0").decode()
        if raw.startswith("/") and raw[1:].isdigit():
            o = strtab + int(raw[1:])
            return d[o:d.index(b"\0", o)].decode()
        return raw
    syms, i = {}, 0
    while i < nsym:
        o = symoff + 18 * i
        value, sec, typ, cls, aux = struct.unpack_from("<IhHBB", d, o + 8)
        if sec > 0 and cls in (2, 3) and not aux:
            syms.setdefault(sec, []).append((value, name(d[o:o + 8])))
        i += 1 + aux
    out = []
    for s in range(nsec):
        o = 20 + 40 * s
        _, _, size, raw, rel, _, nrel, _, flags = struct.unpack_from("<IIIIIIHHI", d, o + 8)
        data = d[raw:raw + size] if raw else b""
        masked = set()
        for r in range(nrel):
            at, _, typ = struct.unpack_from("<IIH", d, rel + 10 * r)
            masked.update(range(at, at + (8 if typ == 1 else 4)))
        out.append((name(d[o:o + 8]), data, masked, sorted(syms.get(s + 1, [])), flags))
    return out


def distinctive(b):
    return len(set(b)) >= 6


def tables(obj):
    """The constants of an object: (kind, name, bytes)."""
    for sec, data, masked, _, flags in coff(obj):
        if flags & 0x20 or not flags & 0x40 or masked or flags & 0x02000000:  # code, not data, relocated, discardable
            continue
        if re.match(r"\.(pdata|xdata|debug|eh_frame|comment)|\.rdata\$zzz", sec):
            continue
        if sec == ".rdata" or re.match(r"\.rdata\$(\.LC|_ZTS)", sec):
            strings_only = True  # the compiler's own pool: its strings are the source's, its numbers are not
        else:
            strings_only = False
        parts = data.rstrip(b"\0").split(b"\0")
        if data and all(all(32 <= c < 127 or c in (9, 10, 13) for c in p) for p in parts):
            for p in parts:
                if len(p) >= MIN_STRING:
                    yield "string", p.decode(), p + b"\0"
        elif len(data) >= MIN_TABLE and not strings_only:
            body = data.rstrip(b"\0") if len(data) > 64 else data
            if distinctive(body):
                yield "table", sec.rsplit("$", 1)[-1], body


def routines(obj):
    """The global routines of an assembled object: (name, bytes, mask regex)."""
    for sec, data, masked, syms, flags in coff(obj):
        if not flags & 0x20:
            continue
        starts = [(v, n) for v, n in syms if not n.startswith(".") and "." not in n]
        for i, (v, n) in enumerate(starts):
            end = starts[i + 1][0] if i + 1 < len(starts) else len(data)
            code = data[v:end].rstrip(b"\x90\xcc\0")
            if len(code) >= MIN_CODE:
                yield n, b"".join(b"." if v + k in masked else re.escape(code[k:k + 1]) for k in range(len(code)))


def search(build_id, libs, consts, uses, code, same, rows, summary):
    """Add one exe's rows and per-library summary lines."""
    exe = Path(os.environ.get("T7_ORIGINALS", ROOT / ".work" / "originals")) / f"{build_id}.exe"
    pe = pefile.PE(str(exe), fast_load=True)
    base = pe.OPTIONAL_HEADER.ImageBase
    text = [(base + s.VirtualAddress, s.get_data()) for s in pe.sections if s.Characteristics & 0x20000000]
    data = [s.get_data() for s in pe.sections if not s.Characteristics & 0x20000000]
    for lib in LIBRARIES:
        name = lib["name"]
        if name not in libs:
            continue
        seen = hits = of = 0
        for unit in sorted(libs[name]):
            found, total = [], 0
            for routine, pattern in code.get((name, unit), []):
                if same[pattern] > 1:
                    continue
                total += 1
                at = [va + m.start() for va, b in text for m in re.finditer(pattern, b, re.S)]
                if len(at) == 1:
                    found.append(f"{routine}={at[0]:09X}")
            strings = 0
            for kind, table, body in consts.get((name, unit), []):
                if kind == "string" and uses[body] > 1:
                    continue
                total += 1
                if any(body in d for d in data):
                    if kind == "string":
                        strings += 1
                    else:
                        found.append(re.sub(r"\.\d+$", "", table))
            n = len(found) + strings
            seen, hits, of = seen + bool(n), hits + n, of + total
            if n:
                rows.append((build_id, name, unit, "code" if unit.endswith(".asm") else "data", n, total,
                             " ".join(found + ([f"strings:{strings}"] if strings else []))))
        summary.append(f"{name} {lib['version']}: {len(libs[name])} units built, {seen} seen in {build_id} "
                       f"({hits} of {of} distinctive items)")


def main():
    libs = {lib["name"]: build(lib) for lib in LIBRARIES if lib.get("compiled", True)}
    consts = {(n, u): list(tables(o)) for n, objs in libs.items() for u, o in objs.items() if not u.endswith(".asm")}
    uses = Counter(body for c in consts.values() for body in {b for k, _, b in c if k == "string"})
    code = {(n, u): list(routines(o)) for n, objs in libs.items() for u, o in objs.items() if u.endswith(".asm")}
    same = Counter(pattern for c in code.values() for _, pattern in c)
    rows, summary = [], []
    for build_id in BUILDS:
        search(build_id, libs, consts, uses, code, same, rows, summary)
    print("\n".join(summary))
    header = ("build", "library", "unit", "kind", "matched", "of", "matches")
    lines = ["\t".join(header)] + ["\t".join(map(str, r)) for r in rows]
    if "--write" in sys.argv:
        RECORD.write_text("\n".join(lines) + "\n")
    elif RECORD.read_text().splitlines() != lines:
        old = set(RECORD.read_text().splitlines())
        sys.exit("records/external.tsv differs from this run:\n" + "\n".join(l for l in lines if l not in old)[:3000])


if __name__ == "__main__":
    main()
