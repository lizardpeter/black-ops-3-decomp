#!/usr/bin/env python3
"""Each open-source library's functions in the exe against the same functions compiled from external/.

    python3 tests/external/run.py [library ...] [-k name] [--write | --check | --identify]    -> build/external-tests/

How a function is compared is in runner.c. This builds what it needs: the library (clang, Windows x64, unoptimised, so that
its static functions keep their own calls and arguments) with a workload that drives the exe's copies, work_<library>.c.
In a workload the library's functions are the exe's: a header's `inflate` is the exe's 140001030. Which function is
which comes from records/names.tsv, so a wrong name shows here too.

A function matches when every call the workload led to agrees and at least MIN_BLOCKS of the exe's basic blocks ran in
them; with fewer it's recorded as `compiles`, with the share. --write puts the results in records/functions.tsv; --check
fails when a function recorded there no longer agrees. How much runs depends on the processor (some of the exe's loops
want AVX-512), so on another one a function recorded as `matches` may do with fewer blocks.

A name for a function that has none: --identify tries every compiled function against it, and with --write puts what fits
only one in records/names.tsv.
"""
import bisect
import csv
import os
import re
import struct
import shutil
import subprocess
import sys
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import capstone
import pefile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
EXTERNAL = ROOT / "external"
OUT = ROOT / "build" / "external-tests"
RECORD = ROOT / "records" / "external-tests.tsv"
BUILD = "BlackOps3_MSStore"
sys.path[:0] = [str(HERE), str(ROOT / "tools" / "external")]
from libraries import LIBRARIES  # noqa: E402
from cases import CASES  # noqa: E402

MIN_BLOCKS = 0.75
BASE = 0x180000000
TRIPLE = "--target=x86_64-pc-windows-msvc"
FLAGS = [TRIPLE, "-std=gnu89", "-O0", "-g0", "-w", "-ffp-contract=off", "-fno-stack-protector", "-ffreestanding", "-fno-builtin", "-fms-extensions",
         "-fcommon", "-isystem", str(HERE / "include"), "-isystem", str(EXTERNAL / "config" / "include")]


def run(*cmd):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
    if r.returncode:
        sys.exit(f"{' '.join(map(str, cmd))}\n{(r.stdout + r.stderr)[-5000:]}")
    return r.stdout


def read_tsv(path):
    csv.field_size_limit(1 << 30)
    with open(path, encoding="utf-8", newline="") as f:
        return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))


def exe_path():
    return Path(os.environ.get("T7_ORIGINALS", ROOT / ".work" / "originals")) / f"{BUILD}.exe"


# ---- the compiled library ------------------------------------------------------------------------------------------------
def includes(lib, case):
    """With the game's edits of a header, the edited copy of the library is what's included."""
    edited = OUT / lib["name"] / "edited"
    own = any(u.endswith(".h") for u in case.get("edits", {}))
    paths = [*case.get("includes", lib["includes"]), lib["dir"]]
    return [f"-I{edited if own and Path(i).parts[0] == lib['dir'] else EXTERNAL}/{i}" for i in paths]


def compile_library(lib, case):
    """({unit: object}, {(unit, function): (return kind, arguments)})"""
    src, out = EXTERNAL / lib["dir"], OUT / lib["name"]
    skip = {p for g in lib.get("skip", []) for p in src.glob(g)} | {src / u for u in case.get("skip", [])}
    units = [p.relative_to(src).as_posix() for g in lib["units"] for p in sorted(src.glob(g)) if p not in skip] + case.get("units", [])
    base = src
    if any(u.endswith(".h") for u in case.get("edits", {})):
        shutil.rmtree(out / "edited", ignore_errors=True)
        shutil.copytree(src, out / "edited" / lib["dir"])
        base = out / "edited" / lib["dir"]
    flags = FLAGS + case.get("flags", lib["flags"]) + includes(lib, case)
    objs = {u: out / Path(u).with_suffix(".obj") for u in units}
    files = {u: base / u for u in units}
    for u, edits in case.get("edits", {}).items():
        text = (src / u).read_text("latin1")
        for old, new in edits:
            assert text.count(old) >= 1, (u, old)
            text = text.replace(old, new)
        if u not in objs:
            (out / "edited" / lib["dir"] / u).write_text(text, "latin1")
            continue
        files[u] = objs[u].with_suffix(".c")
        files[u].parent.mkdir(parents=True, exist_ok=True)
        files[u].write_text(text, "latin1")

    def one(u):
        objs[u].parent.mkdir(parents=True, exist_ok=True)
        ir = objs[u].with_suffix(".ll")
        run("clang", *flags, "-S", "-emit-llvm", f"-I{(base / u).parent}", files[u], "-o", ir)
        if u in case.get("fast", ()):
            run("clang", *flags, "-O2", "-c", files[u], "-o", objs[u])
        else:
            run("clang", TRIPLE, "-O0", "-w", "-c", ir, "-o", objs[u])
        return prototypes(ir.read_text())
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        protos = {(u, f): p for u, found in zip(units, pool.map(one, units)) for f, p in found.items()}
    for other in LIBRARIES:
        if other["name"] in case.get("also", ()):
            more, _ = compile_library(other, CASES[other["name"]])
            objs |= {f"{other['dir']}/{u}": o for u, o in more.items()}
    if lib.get("asm"):  # the exe has upstream's own assembly
        from check import build
        objs |= {u: o for u, o in build(lib).items() if u in lib["asm"]}
    return objs, protos


KINDS = {"void": 0, "i1": 1, "i8": 1, "i16": 2, "i32": 4, "i64": 8, "ptr": 8, "double": 108, "float": 104}


def prototypes(ir):
    out = {}
    for m in re.finditer(r'^define [^@]*?(\S+) @"?([\w?$@.]+)"?\((.*?)\) ', ir, re.M):
        out[m[2]] = KINDS.get(m[1], 8), m[3].count(",") + 1 if m[3] else 0
    return out


def link(lib, case, objs, names, exe):
    """The DLL: the library, the workload, and jumps to what either takes from the exe or the C library."""
    out = OUT / lib["name"]
    work = out / "work.obj"
    # in the workload, the library's functions are the exe's
    rename = out / "exe_names.h"
    rename.write_text("".join(f"#define {n} exe_{n}\n" for n in sorted(names) if n not in case.get("own", ())))
    flags = case.get("flags", lib["flags"])
    run("clang", *FLAGS, "-O1", *flags, *includes(lib, case),
        f"-I{HERE}", "-include", rename, "-c", HERE / f"work_{lib['name']}.c", "-o", work)
    all_objs = [work, *objs.values()]
    defined, undefined = set(), set()
    for o in all_objs:
        for line in run("llvm-nm", o).splitlines():
            kind, name = line.split()[-2:]
            (undefined if kind in "Uu" else defined).add(name)
    undefined.discard("__chkstk")  # the stack is all there
    asm, slots = ["\t.text", "\t.globl __chkstk", "__chkstk:", "\tretq"], []
    for n in sorted(undefined - defined):
        if n.startswith("exe_"):
            if n[4:] not in names:
                sys.exit(f"{lib['name']}: the workload calls {n[4:]}, which has no address in the exe")
            asm += [f"\t.globl {n}", f"{n}:", "\tjmpq *0f(%rip)", f"0:\t.quad {names[n[4:]]:#x}"]
        else:
            slots.append(n)
            asm += [f"\t.globl {n}", f"{n}:", f"\tjmpq *slot_{len(slots) - 1}(%rip)"]
    asm += ["\t.data", "\t.globl t7_slots", "t7_slots:"] + [f"slot_{i}:\t.quad 0" for i in range(len(slots))] + ["\t.quad 0"]
    asm += ["\t.globl _fltused", "_fltused:\t.long 0"] if "_fltused" not in defined else []
    slots_s = out / "slots.s"
    slots_s.write_text("\n".join(l for l in asm if "_fltused" not in l or l.startswith(("\t.globl _fltused", "_fltused:\t.long"))) + "\n")
    run("clang", TRIPLE, "-c", slots_s, "-o", out / "slots.obj")
    dll, mapfile = out / "library.dll", out / "library.map"
    response = out / "link.txt"
    response.write_text("\n".join(f'"{o}"' for o in [*all_objs, out / "slots.obj"]))
    run("lld-link", "/dll", "/noentry", "/nodefaultlib", "/fixed", f"/base:{BASE:#x}", "/opt:noref", "/opt:noicf", "/export:Work",
        "/export:t7_slots,DATA", "/force:multiple", "/ignore:4210,4006,4088", f"/map:{mapfile}", f"/out:{dll}", f"@{response}")
    return dll, mapfile, slots


def symbols_of(mapfile, objs):
    """{(unit or None, name): address}, static ones included, and the sizes of data."""
    by_obj, out, order = defaultdict(list), {}, []
    for u, o in objs.items():
        by_obj[Path(o).name].append(u)
    for line in mapfile.read_text().splitlines():
        m = re.match(r"\s*([0-9a-f]{4}):[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{16})\s+(?:f\s+)?(?:i\s+)?(\S+)", line)
        if m:
            va = int(m[3], 16)
            order.append((va, m[2]))
            for u in by_obj.get(m[4].split(":")[-1], [None]):
                out.setdefault((u, m[2]), va)
    return out, sorted(set(order))


# ---- the exe -------------------------------------------------------------------------------------------------------------
class Exe:
    def __init__(self):
        self.pe = pefile.PE(str(exe_path()), fast_load=True)
        self.pe.parse_data_directories([1, 3])
        self.base = self.pe.OPTIONAL_HEADER.ImageBase
        self.imports = [(i.address, i.name.decode()) for e in self.pe.DIRECTORY_ENTRY_IMPORT for i in e.imports if i.name]
        self.names = [r for r in read_tsv(ROOT / "records" / "names.tsv") if r["build"] == BUILD]
        self.sizes = {int(r["va"], 16): int(r["size"]) for r in read_tsv(ROOT / "analysis" / BUILD / "functions.tsv") if r["size"].isdigit()}
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)

    def functions(self, lib):
        """[(address, name, unit)] that records/names.tsv says are this library's."""
        prefix = f"external/{lib['dir']}/"
        return [(int(r["va"], 16), r["name"], r["source"][len(prefix):]) for r in self.names
                if r["kind"] == "function" and r["source"].startswith(prefix)]

    def blocks(self, va):
        """The first instruction of each basic block. Bytes after a jump that nothing leads to are padding or a table."""
        size = self.sizes.get(va, 0)
        code = self.pe.get_data(va - self.base, size) if size else b""
        starts, seen, todo = {va}, set(), [va]
        tables = []
        while todo:
            at = todo.pop()
            while va <= at < va + size and at not in seen:
                ins = next(self.md.disasm(code[at - va:at - va + 16], at, 1), None)
                if not ins:
                    break
                seen.add(at)
                after = at + ins.size
                target = int(ins.op_str, 16) if re.fullmatch(r"0x[0-9a-f]+", ins.op_str) else None
                if ins.mnemonic.startswith("j"):
                    if target and va <= target < va + size:
                        starts.add(target)
                        todo.append(target)
                    if ins.mnemonic != "jmp":
                        starts.add(after)
                    elif target is None and "rip" not in ins.op_str:
                        tables.append(at)
                if ins.mnemonic == "jmp" or ins.mnemonic.startswith(("ret", "int3", "ud2")):
                    break
                at = after
            if not todo and tables:  # a switch: its cases are the image-relative addresses in the tables the code names
                tables.clear()
                for m in re.finditer(rb"[\x40-\x4f]?[\x8b\x63][\x80-\xbf][\x00-\xff]", code):
                    for k in (2, 3, 4):
                        o = m.start() + k
                        if o + 4 > len(code):
                            continue
                        rva = struct.unpack_from("<I", code, o)[0]
                        if not 0x1000 <= rva < 0x2DA0000:
                            continue
                        for i in range(1024):
                            t = struct.unpack("<I", self.pe.get_data(rva + 4 * i, 4))[0] + self.base
                            if not va <= t < va + size:
                                break
                            starts.add(t)
                            todo.append(t)
        return sorted(starts & seen)


# ---- one library ---------------------------------------------------------------------------------------------------------
class Prepared:
    pass


def prepare(lib, exe):
    case = CASES[lib["name"]]
    objs, protos = compile_library(lib, case)
    known = exe.functions(lib) + [(int(va, 16), n, unit) for va, (n, unit) in case.get("functions", {}).items()]
    names = {n: va for va, n, _ in known}
    names.update({n: int(v, 16) for n, v in case.get("at", {}).items()})
    dll, mapfile, slots = link(lib, case, objs, names, exe)
    syms, order = symbols_of(mapfile, objs)
    exports = {e.name.decode(): BASE + e.address for e in pefile.PE(str(dll)).DIRECTORY_ENTRY_EXPORT.symbols}
    slot_at = next(va for va, n in order if n == "t7_slots")
    jobs = [f"import {va:#x} {n}" for va, n in exe.imports] + [f"import {slot_at + 8 * i:#x} {n}" for i, n in enumerate(slots)]
    jobs += [f"replace {int(va, 16):#x} {n}" for va, n in case.get("replace", {}).items()]
    jobs += [f"symbol {va:#x}" for va in sorted({va for va, _ in order})]
    pairs, missing = [], []
    for va, n, unit in known:
        at = syms.get((unit, n))
        if at is None:
            missing.append((va, n))
        else:
            pairs.append((va, n, unit, at))
    jobs += [f"function {at:#x} {va:#x}" for va, n, unit, at in pairs]
    for n, (va, size) in case.get("shared", {}).items():
        jobs.append(f"shared {next(a for (u, s), a in syms.items() if s == n):#x} {int(va, 16):#x} {size:#x}")
    if case.get("inputs"):
        module = __import__(case["inputs"])
        jobs += [f"input {f}" for f in module.make(OUT / case["inputs"])]
    if case.get("big_numbers"):
        jobs.append("big numbers")
    if case.get("huffman_tables"):
        jobs.append(f"huffman tables {case['huffman_tables']:x}")
    jobs.append(f"work {exports['Work']:#x}")
    runner = OUT / "runner"
    if not runner.exists() or runner.stat().st_mtime < (HERE / "runner.c").stat().st_mtime:
        run("gcc", "-O1", "-w", "-fno-stack-protector", "-o", runner, HERE / "runner.c", "-lm")
    p = Prepared()
    p.case, p.protos, p.pairs, p.missing, p.syms, p.setup, p.dll, p.known = case, protos, pairs, missing, syms, jobs, dll, known

    def go(k, some, seconds):
        path = OUT / lib["name"] / f"jobs{k}.txt"
        path.write_text("\n".join(jobs + some) + "\n")
        return subprocess.run([str(runner), str(exe_path()), str(dll), str(path), str(seconds)], capture_output=True, text=True, errors="replace").stdout

    def go_all(groups, seconds):
        """The lines of every job; those of a group run in order, in one process."""
        n = os.cpu_count() or 1
        with ThreadPoolExecutor(n) as pool:
            return "".join(pool.map(lambda k: go(k, [j for g in groups[k::n] for j in g], seconds), range(n))).splitlines()
    p.go = go_all
    head = go("", ["job workload 0 0 0 0 0 ;"], 1)
    if "the workload runs" not in head:
        sys.exit(f"{lib['name']}: the workload itself doesn't run: {head[-500:]}")
    print(f"{lib['name']}: {head.strip()}", flush=True)
    return p


def job(p, exe, va, n, unit, at, exe_callees):
    ret = p.case.get("returns", {}).get(n, p.protos.get((unit, n), (8, 0))[0])
    fixed = "".join(f" arg{i}={v & (1 << 64) - 1:x}" for i, v in p.case.get("args", {}).get(n, {}).items())
    return f"job {n} {va:x} {at:x} {ret} {p.protos.get((unit, n), (8, 0))[1]} {exe_callees}{fixed} ; {' '.join(f'{b:x}' for b in exe.blocks(va))}"


def rename(lib, found):
    """records/names.tsv with these: {address: (name, unit, calls, blocks, of)}."""
    path = ROOT / "records" / "names.tsv"
    lines = path.read_text().rstrip("\n").split("\n")
    rows = {va: "\t".join([BUILD, f"{va:X}", "function", "", n, f"external/{lib['dir']}/{u}", "library behaviour", "0.97",
                           f"does what the compiled one does in {c} calls, over {b} of its {t} basic blocks (tests/external)"])
            for va, (n, u, c, b, t) in found.items()}
    for i, line in enumerate(lines):
        c = line.split("\t")
        if c[0] == BUILD and c[2] == "function" and c[1] != "va" and int(c[1], 16) in rows:
            lines[i] = rows.pop(int(c[1], 16))
    path.write_text("\n".join(lines + [rows[va] for va in sorted(rows)]) + "\n")


def identify(lib, exe, seconds=0.2, write=False):
    """Every compiled function against each function of the exe's library that has no name yet, or one that doesn't match."""
    good = {r[0] for r in test(lib, exe) if r[3] in ("matches", "partly")}
    p = prepare(lib, exe)
    taken = {(u, n) for va, n, u, at in p.pairs if va in good}
    rest = [int(r["va"], 16) for r in read_tsv(ROOT / "records" / "library.tsv") if r["library"] == lib["name"] and int(r["va"], 16) not in good]
    candidates = [(u, n, p.syms[u, n]) for u, n in p.protos if (u, n) in p.syms and (u, n) not in taken]
    named = {va: n for va, n, _ in p.known}
    p.setup[:] = [j for j in p.setup if not (j.startswith("function ") and int(j.split()[2], 16) not in good)]
    starts = sorted(set(p.syms.values()))
    size = {at: starts[i + 1] - at for i, at in enumerate(starts[:-1])}
    likely = lambda va, at: 0.3 < size.get(at, 1) / max(exe.sizes.get(va, 1), 1) < 12  # unoptimised code is longer; inlined functions make up for some
    # the linker keeps a unit's functions together: only what the neighbours with a name are from
    order = sorted((va, u) for va, n, u in p.known if va in good)
    def near(va):
        i = bisect.bisect(order, (va, ""))
        return {u for _, u in order[max(i - 3, 0):i + 3]}
    # what no call of the workload reaches needs no candidates: anything at all differs in its first call
    nothing = next(at for (u, n), at in p.syms.items() if n == "__chkstk")  # only returns
    called = {int(line.split()[1][:-1], 16) for line in p.go([[f"job probe {va:x} {nothing:x} 8 0 0 ; {va:x}"] for va in rest], seconds)
              if re.match(r"probe [0-9a-f]+: ", line) and "same 0 calls" not in line}
    groups = [[job(p, exe, va, n, u, at, 0)] for va in rest if va in called for u, n, at in candidates if likely(va, at) and u in near(va)]
    print(f"  {len(called)} of {len(rest)} are called; {len(groups)} pairs", flush=True)
    found = defaultdict(list)
    for line in p.go(groups, seconds):
        m = re.match(r"(\S+) ([0-9a-f]+): same (\d+) calls, (\d+) of (\d+) blocks", line)
        if m and int(m[3]):
            found[int(m[2], 16)].append((m[1], *map(int, m.groups()[2:])))
    units = defaultdict(set)
    for u, n, _ in candidates:
        units[n].add(u)
    for va in rest:
        print(f"  {va:X} ({exe.sizes.get(va)} bytes, now {named.get(va, 'unnamed')}): " + (", ".join(f"{n} ({c} calls, {b}/{t} blocks)" for n, c, b, t in found[va][:6]) or "nothing"))
    sure = {}
    for va, hits in found.items():  # one name only, and most of the function ran
        hits = sorted(set(hits), key=lambda h: -h[2])
        if len({h[0] for h in hits}) == 1 and hits[0][2] >= MIN_BLOCKS * hits[0][3]:
            n = hits[0][0]
            sure[va] = (n, sorted(units[n])[0], *hits[0][1:])
    if write:
        rename(lib, sure)
        print(f"  {len(sure)} names written")


def test(lib, exe, only=None):
    seconds = CASES[lib["name"]].get("seconds", 8)
    p = prepare(lib, exe)
    pairs, missing, syms = p.pairs, p.missing, p.syms
    lines = p.go([[job(p, exe, va, n, unit, at, c) for c in (0, 1)] for va, n, unit, at in pairs if not only or only in n], seconds)
    if os.environ.get("T7_BLOCKS"):
        print("\n".join(lines))
    results, learned = defaultdict(list), defaultdict(set)
    for line in lines:
        m = re.match(r"learned ([0-9a-f]+) ([0-9a-f]+)$", line)
        if m:
            learned[int(m[2], 16)].add(int(m[1], 16))
        m = re.match(r"(\S+) ([0-9a-f]+): (.*)", line)
        if m:
            results[int(m[2], 16)].append(m[3])
    out = []
    for va, n, unit, at in pairs:
        if va not in results:
            continue
        best = None
        for text in results[va]:
            m = re.match(r"same (\d+) calls, (\d+) of (\d+) blocks", text)
            if m:
                best = max(best or (0, 0, 0), tuple(map(int, m.groups())))
        if best and best[0]:
            share = best[1] / max(best[2], 1)
            out.append((va, n, unit, "matches" if share >= MIN_BLOCKS else "partly", *best, ""))
        else:
            out.append((va, n, unit, "not called" if best else "differs", 0, 0, 0, "" if best else results[va][0]))
    where = defaultdict(list)
    for (u, s), at in syms.items():
        where[at].append((u, s))
    for va, ats in sorted(learned.items()):
        starts = va in exe.sizes
        print(f"  pointers say {va:X}{'' if starts else ' (not a function start)'} is " + " or ".join(f"{s} ({u})" for at in ats for u, s in where[at]))
    out += [(va, n, "", "not compiled", 0, 0, 0, "") for va, n in missing if not only or only in n]
    return out


def main():
    args = sys.argv[1:]
    only = args[args.index("-k") + 1] if "-k" in args else None
    wanted = [a for i, a in enumerate(args) if not a.startswith("-") and (not i or args[i - 1] != "-k")]
    exe = Exe()
    rows, bad = [], 0
    for lib in LIBRARIES:
        if lib["name"] not in CASES or wanted and lib["name"] not in wanted:
            continue
        if "--identify" in args:
            identify(lib, exe, write="--write" in args)
            continue
        results = test(lib, exe, only)
        count = defaultdict(int)
        for va, n, unit, status, calls, seen, blocks, why in results:
            count[status] += 1
            rows.append((lib["name"], va, n, unit, status, calls, seen, blocks))
            if status != "matches" or only:
                print(f"  {status:12} {va:X} {n}" + (f": {calls} calls, {seen} of {blocks} blocks" if calls else "") + (f": {why[:230]}" if why else ""))
        print(f"{lib['name']}: {len(results)} functions, " + ", ".join(f"{v} {k}" for k, v in sorted(count.items())), flush=True)
        if "--write" in args and not only:
            record(lib, results)
        if "--check" in args:
            bad += check(lib, results, only)
    return bad


RECORDS = ROOT / "records" / "functions.tsv"


def record(lib, results):
    """This library's rows of records/functions.tsv."""
    prefix = f"external/{lib['dir']}/"
    lines = [line for line in RECORDS.read_text().splitlines()
             if not (line.startswith(BUILD + "\t") and line.split("\t")[3].startswith(prefix))]
    for va, n, unit, status, calls, seen, blocks, why in sorted(results):
        if status in ("matches", "partly"):
            note = "" if status == "matches" else f"agrees with the exe's in every call, over {seen} of its {blocks} basic blocks (tests/external)"
            lines.append("\t".join([BUILD, f"{va:X}", "matches" if status == "matches" else "compiles", prefix + unit, note]))
    RECORDS.write_text("\n".join(lines) + "\n")


def check(lib, results, only):
    prefix, found, bad = f"external/{lib['dir']}/", {f"{r[0]:X}": r for r in results}, 0
    for r in read_tsv(RECORDS):
        if r["build"] != BUILD or not r["src"].startswith(prefix) or only and r["va"] not in found:
            continue
        got = found.get(r["va"])
        if not got or got[3] not in ("matches", "partly"):
            print(f"FAIL records/functions.tsv has {r['va']} at {r['status']}, and it is {got[3] if got else 'not tested'}")
            bad += 1
    return bad


if __name__ == "__main__":
    sys.exit(1 if main() else 0)
