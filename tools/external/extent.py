#!/usr/bin/env python3
"""Which of the Store exes' functions belong to the open-source libraries in external/.

    python3 tools/external/extent.py [--write]    -> records/library.tsv

Needs what check.py needs, and numpy. Without --write, every `item` of the record must still be there; the rest may
differ, since naming a function changes which gaps can be filled. A function counts as a library's when one of these says so, in this order:

- item: its code uses a string or table that only this library has, it is one of the library's assembly routines byte
  for byte, or records/names.tsv identifies it;
- between: it lies between two such functions of one library, not far apart, with nothing of anybody else's in the gap. The linker
  keeps a library's files together;
- callee: only functions already counted for that library refer to it.

So the result is what can be shown, not all there is, and it says whose code a function is, not that the exe's copy is
upstream's unchanged (docs/external-libraries.md). Strings of a library that isn't open (XAL) stop a gap from being
filled, and so do functions of the game with a name.
"""
import bisect
import functools
import os
import re
import sys
from collections import defaultdict
from pathlib import Path

import numpy as np
import pefile

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import check  # noqa: E402
import model  # noqa: E402

RECORD = check.ROOT / "records" / "library.tsv"
SOURCE_ONLY = ("libHttpClient", "xbox-live-api")  # not compiled here: their strings come from the source text
GAP = 0x6000     # bytes between two of a library's functions
# items that must lie together: one alone can be a string the game has too. C++ libraries' strings are commoner, and
# their templates end up everywhere
CLUSTER, CLUSTER_SOURCE_ONLY = 2, 10
CLOSED = "closed"
# reached only from what counts as a library's, and yet somebody else's by what they do: Lua callbacks, a pool allocator,
# DemonWare's destructors, a class's name getter
OTHERS = {"BlackOps3_MSStore": {0x142014370, 0x142015C40, 0x142015DF0, 0x1423AB3B0, 0x142A223E0, 0x142A29520, 0x142D390A0, 0x1429C59F0, 0x1429E4C70}}


class Exe:
    def __init__(self, build):
        self.build = build
        path = Path(os.environ.get("T7_ORIGINALS", check.ROOT / ".work" / "originals")) / f"{build}.exe"
        pe = pefile.PE(str(path), fast_load=True)
        # without the zeroed part of .data, which is most of it
        end = max(s.VirtualAddress + min(s.SizeOfRawData, s.Misc_VirtualSize) for s in pe.sections[:4])
        self.base, self.image = pe.OPTIONAL_HEADER.ImageBase, pe.get_memory_mapped_image()[:end]
        text = pe.sections[0]
        self.lo, self.hi = text.VirtualAddress, text.VirtualAddress + text.Misc_VirtualSize
        self.functions = sorted((int(va, 16), f.size or 1, f) for va, f in model.load(build).items())
        self.starts = [f[0] for f in self.functions]
        # every place in the code whose next four bytes, as a displacement from their end, reach an address
        raw = np.frombuffer(self.image[self.lo:self.hi + 4], np.uint8).astype(np.int64)
        reach = raw[:-3] | raw[1:-2] << 8 | raw[2:-1] << 16 | raw[3:] << 24
        reach = np.where(reach >= 1 << 31, reach - (1 << 32), reach) + np.arange(self.lo, self.lo + len(reach)) + 4
        self.order = np.argsort(reach, kind="stable")
        self.targets = reach[self.order]

    def owner(self, va):
        i = bisect.bisect(self.starts, va) - 1
        return i if i >= 0 and va < self.starts[i] + self.functions[i][1] else None

    @functools.lru_cache(maxsize=None)
    def users(self, rva):
        """The functions whose code refers to rva."""
        i, j = np.searchsorted(self.targets, [rva, rva + 1])
        return frozenset(o for k in range(i, j)
                         if (o := self.owner(self.base + self.lo + int(self.order[k]))) is not None)


def literals(library):
    out = set()
    for path in (check.EXTERNAL / library).rglob("*"):
        if path.suffix in (".cpp", ".h", ".c", ".hpp"):
            for m in re.finditer(r'"((?:[^"\\\n]|\\.){8,})"', path.read_text(errors="ignore")):
                out.add(m.group(1).replace("\\\\", "\\").replace('\\"', '"').replace("\\n", "\n").encode() + b"\0")
    return out


def items(objects):
    """({constant: libraries that have it}, {library: routine patterns})"""
    constants, routines = defaultdict(set), defaultdict(list)
    for name, units in objects.items():
        for unit, obj in units.items():
            if unit.endswith(".asm"):
                routines[name] += [pattern for _, pattern in check.routines(obj)]
            else:
                for _, _, body in check.tables(obj):
                    constants[body].add(name)
    for name in SOURCE_ONLY:
        for text in literals(name):
            constants[text].add(name)
    return constants, routines


def identified(f):
    m = re.match(r"external/([^/]+)/", f.source or "")
    return next((lib["name"] for lib in check.LIBRARIES if m and lib["dir"] == m.group(1)), None)


def extent(exe, constants, routines):
    """({index of a function: (library, how)}, {index: library} for every item before anything is left out)"""
    found = defaultdict(set)
    for body, names in constants.items():
        if len(names) == 1:
            at = exe.image.find(body, exe.hi)
            for i in exe.users(at) if at >= 0 else ():
                found[i] |= names
    for m in re.finditer(rb"[ -~]*\\External\\xal\\Source\\[ -~]*\0", exe.image):
        for i in exe.users(m.start()):
            found[i].add(CLOSED)
    code = exe.image[exe.lo:exe.hi]
    for name, patterns in routines.items():
        for pattern in patterns:
            at = [m.start() for m in re.finditer(pattern, code, re.S)]
            if len(at) == 1 and (i := exe.owner(exe.base + exe.lo + at[0])) is not None:
                found[i].add(name)
    known = {i: identified(f) for i, (_, _, f) in enumerate(exe.functions) if identified(f)}
    seen = {i: next(iter(n)) for i, n in found.items() if len(n) == 1} | known
    game = {i for i, (_, _, f) in enumerate(exe.functions) if f.name and not f.name.startswith("FUN_") and not known.get(i) and seen.get(i) not in SOURCE_ONLY}
    kept = {}
    for name in sorted(set(seen.values())):  # those that lie together
        group = []
        for i in sorted(i for i, n in seen.items() if n == name and i not in game) + [None]:
            if i is None or group and exe.starts[i] - exe.starts[group[-1]] > GAP:
                if len(group) >= (CLUSTER_SOURCE_ONLY if name in SOURCE_ONLY else CLUSTER) or name == CLOSED or any(g in known for g in group):
                    kept.update((g, (name, "item")) for g in group)
                group = []
            if i is not None:
                group.append(i)
    stops = game | {i for i in found if i not in kept}
    between = sorted(kept)
    for last, i in zip(between, between[1:]):
        if kept[i][0] == kept[last][0] != CLOSED and exe.starts[i] - exe.starts[last] <= GAP and \
                not any(k in stops for k in range(last + 1, i)):
            kept.update((k, (kept[i][0], "between")) for k in range(last + 1, i))
    while True:
        new = {}
        for i, (va, _, f) in enumerate(exe.functions):
            if i in kept or i in stops or va in OTHERS.get(exe.build, ()):
                continue
            users = exe.users(va - exe.base) - {i}
            names = {kept[u][0] if u in kept else None for u in users}
            if len(names) == 1 and (name := names.pop()) not in (None, CLOSED):
                new[i] = (name, "callee")
        if not new:
            return {i: v for i, v in kept.items() if v[0] != CLOSED}, seen
        kept.update(new)


def main():
    objects = {lib["name"]: check.build(lib) for lib in check.LIBRARIES if lib.get("compiled", True)}
    constants, routines = items(objects)
    lines, there = ["build\tva\tlibrary\thow"], set()
    for build in check.BUILDS:
        exe = Exe(build)
        (result, seen), count, size = extent(exe, constants, routines), defaultdict(int), defaultdict(int)
        there |= {f"{build}\t{exe.functions[i][0]:09X}\t{name}\titem" for i, name in seen.items()}
        for i, (name, how) in sorted(result.items()):
            va, n, _ = exe.functions[i]
            lines.append(f"{build}\t{va:09X}\t{name}\t{how}")
            count[name], size[name] = count[name] + 1, size[name] + n
        total = sum(n for _, n, _ in exe.functions)
        print(f"{build}: {len(result):,} functions, {sum(size.values()) / total:.1%} of the code; " +
              ", ".join(f"{n} {count[n]} ({size[n]:,} bytes)" for n in sorted(count, key=size.get, reverse=True)))
    if "--write" in sys.argv:
        RECORD.write_text("\n".join(lines) + "\n")
        return
    record = RECORD.read_text().splitlines()
    gone = [line for line in record if line.endswith("\titem") and line not in there]
    if gone:
        sys.exit("records/library.tsv: no longer found:\n" + "\n".join(gone[:40]))
    if record != lines:
        print(f"{len(set(record) ^ set(lines))} rows would change with --write")


if __name__ == "__main__":
    main()
