"""The enhanced Store DLL as it runs inside the game (tools/build_recon.py --build BlackOps3_MSStore --enhanced).

In the game, only the enhanced build's replacements run from the DLL: the loader (runtime/loader) points each
replaced exe function at its replacement. Everything else stays the exe's own code. So inside the DLL:
- exe first: a function src/ defines that the build identifies in the exe (records/names.tsv, anchored matches) is a
  thunk into the exe's copy, ahead of src/'s definition. What the DLL still runs of its own is the replacements and
  what the Store inlined (verified through the Store functions that inline it);
- the redirect table (`t7_redirects`, exported) lists each replacement: the exe function's RVA, the replacement, and
  the first 16 bytes the exe function must start with, which the loader checks before patching anything;
- checks, before anything is written: each replaced exe function is long enough for the 14-byte jump and nothing
  else jumps into those bytes; and no trap (a function or exe data this build doesn't identify yet) is reachable
  from a replacement, which in the game would crash instead of failing a test.

Ported from black-ops-2-decomp. Calls from the DLL into the exe go through the hybrid link's exe-return thunks
(docs/obfuscation.md), the exe-first thunks included.
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PATCH_SIZE = 14  # jmp qword ptr [rip+0]; dq target
PROLOGUE = 16    # bytes the loader checks


def redirect_asm(pe, redirects, table="t7_redirects"):
    """An exported table: count, then per replacement RVA, address and the exe function's first bytes. t7_redirects is
    always used; t7_vulkan_redirects, whose entries come before it, when the game draws with Vulkan."""
    base = pe.OPTIONAL_HEADER.ImageBase
    asm = ["\t.data", "\t.p2align 3", f"\t.globl {table}", f"{table}:", f"\t.quad {len(redirects)}"]
    for va, sym in redirects:
        head = pe.get_data(va - base, PROLOGUE)
        asm += [f"\t.quad {va - base:#x}", f'\t.quad "{sym}"', "\t.byte " + ", ".join(f"{b:#x}" for b in head)]
    if table != "t7_redirects":
        return asm
    asm += ["\t.globl t7_redirects_identity", "t7_redirects_identity:",
            f"\t.long {pe.FILE_HEADER.TimeDateStamp:#x}, {pe.OPTIONAL_HEADER.SizeOfImage:#x}"]
    return asm


def check_targets(build, exe_path, pe, redirects):
    """Each replaced exe function is at least PATCH_SIZE bytes (its .pdata entry) and no branch in the exe lands in
    its first PATCH_SIZE bytes past the entry."""
    import pefile
    # the loader checks 16 bytes before each jump it writes, so two entries may not touch the same ones
    for (va, name), (after, other) in zip(sorted(redirects), sorted(redirects)[1:]):
        if after - va < 16:
            sys.exit(f"{name} ({va:09X}) and {other} ({after:09X}) replace the same bytes of the exe")
    pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_EXCEPTION"]])
    base = pe.OPTIONAL_HEADER.ImageBase
    sizes = {base + e.struct.BeginAddress: e.struct.EndAddress - e.struct.BeginAddress
             for e in getattr(pe, "DIRECTORY_ENTRY_EXCEPTION", [])}
    # A function whose prologue was split off (shrink-wrapping) has a short first .pdata entry followed directly by the
    # entries chained to it (UNW_FLAG_CHAININFO; the parent's entry follows the unwind codes): the code runs on.
    part_of = {}
    for e in getattr(pe, "DIRECTORY_ENTRY_EXCEPTION", []):
        rva = e.struct.UnwindData
        flags, _, codes = pe.get_data(rva, 3)
        if flags >> 3 & 4:
            parent = pe.get_dword_at_rva(rva + 4 + 2 * (codes + 1 & ~1))
            part_of[base + e.struct.BeginAddress] = base + parent

    def root(a):
        while a in part_of:
            a = part_of[a]
        return a

    def extent(va):
        end = va + sizes.get(va, 0)
        while end in sizes and root(end) == va:
            end += sizes[end]
        return end - va
    # A leaf function has no .pdata entry: its size is Ghidra's (analysis/<build>/functions.tsv). A function shorter
    # than the jump may still take it when the bytes after it, up to the jump's end, are int3 padding.
    leaf = {}
    table = ROOT / "analysis" / build / "functions.tsv"
    if table.exists():
        for line in table.read_text().splitlines()[1:]:
            va_, size_ = line.split("\t")[:2]
            leaf[int(va_, 16)] = int(size_)

    def room(va):
        size = extent(va) or leaf.get(va, 0)
        if size and size < PATCH_SIZE:
            pad = pe.get_data(va - base + size, PATCH_SIZE - size)
            if pad == b"\xcc" * (PATCH_SIZE - size):
                return PATCH_SIZE
        return size
    disasm = ROOT / "analysis" / build / "disasm"
    problems = []
    interiors = set()
    for va, sym in redirects:
        if room(va) < PATCH_SIZE:
            problems.append(f"{sym} {va:X}: not a function entry of at least {PATCH_SIZE} bytes (.pdata, or a leaf "
                            "function and its padding)")
        interiors.update(range(va + 1, va + PATCH_SIZE))
    hits = []
    if interiors and disasm.is_dir():
        inside = "|".join(f"0x{a:x}" for a in interiors)
        # Scan in Python: a single grep regex with every inside address exceeds Windows' command-line limit.
        branch_line = re.compile(rf"(?:J[A-Z]*|CALL)\s+(?:{inside})\b", re.IGNORECASE)
        for path in sorted(disasm.rglob("*.asm")):
            with path.open(errors="replace") as f:
                for line in f:
                    if branch_line.search(line):
                        hits.append(line.rstrip("\r\n"))
    elif interiors:
        branch = re.compile(r"\b(?:j\w+|callq?)\s+0x([0-9a-f]+)\b", re.IGNORECASE)
        with subprocess.Popen(["llvm-objdump", "-d", "--no-show-raw-insn", "--section=.text", str(exe_path)],
                              stdout=subprocess.PIPE, text=True) as scan:
            for line in scan.stdout:
                match = branch.search(line)
                if match and int(match[1], 16) in interiors:
                    hits.append(line.strip())
            if scan.wait():
                sys.exit(f"could not disassemble {exe_path} to check redirect targets")
    if hits:
        problems.append(f"the exe branches into the first {PATCH_SIZE} bytes of a redirect target:\n    "
                        + "\n    ".join(hits[:10]))
    if problems:
        sys.exit("enhanced replacements can't be patched in:\n  " + "\n  ".join(problems))


_MAP_LINE = re.compile(r"^\s*\w+:\w+\s+(\S+)\s+([0-9a-fA-F]{16})\s")


def check_reachable(dll, recon_map, hybrid_rows, roots):
    """No trap is reachable from the replacements. Follows direct calls and jumps, and any reference to the start of a
    function (thread procedures, window procedures), through the linked DLL; a thunk into the exe ends a path."""
    at, addr = {}, {}
    for line in recon_map.read_text().splitlines():
        m = _MAP_LINE.match(line)
        if m:
            at[int(m.group(2), 16)] = m.group(1)
            addr.setdefault(m.group(1), int(m.group(2), 16))
    traps = {}
    for row in hybrid_rows:
        sym, kind = row.split("\t")[:2]
        if kind == "unresolved-function" and sym in addr:
            traps[addr[sym]] = sym
        elif kind == "unresolved-data" and f"t7x@{sym}" in addr:
            traps[addr[f"t7x@{sym}"]] = sym
    starts = sorted(at)
    text = subprocess.run(["llvm-objdump", "-d", "--no-show-raw-insn", str(dll)], capture_output=True,
                          text=True, check=True).stdout
    # instructions go to the function (in the link map) they fall in: the DLL has no symbol table, so the
    # disassembler only labels exports. The build compiles one section per function, so the duplicates
    # /force:multiple loses are dropped (/opt:ref) and every byte of code belongs to a named function.
    import bisect
    body = {a: [] for a in starts}
    for line in text.splitlines():
        m = re.match(r"^\s*([0-9a-f]+):\s", line)
        if not m:
            continue
        i = bisect.bisect_right(starts, int(m.group(1), 16)) - 1
        if i >= 0:
            body[starts[i]].append(line)
    # direct branches, rip-relative references (# 0x...) and, with -mcmodel=large, the movabsq $address a call
    # through a register loads
    refs = re.compile(r"(?:callq|jmpq?|j\w+)\s+(?:0x)?([0-9a-f]+)\b|#\s+0x([0-9a-f]+)|\$0x([0-9a-f]+)")
    seen, stack, path = set(), [addr[r] for r in roots], {addr[r]: [r] for r in roots}
    hit = []
    while stack:
        f = stack.pop()
        if f in seen:
            continue
        seen.add(f)
        if f in traps:
            hit.append(" -> ".join(path[f]) + f"  (trap: {traps[f]})")
            continue
        for line in body.get(f, []):
            for a, b, c in refs.findall(line):
                t = int(a or b or c, 16)
                if t in traps and t not in seen:
                    path[t] = path[f] + [traps[t]]
                    stack.append(t)
                elif t in body and t != f and t not in seen:
                    path.setdefault(t, path[f] + [at.get(t, hex(t))])
                    stack.append(t)
    if hit:
        sys.exit("enhanced replacements reach code the build doesn't identify (it would crash in the game):\n  "
                 + "\n  ".join(hit))
    return sum(1 for f in seen if body.get(f))  # code, not the data it reads
