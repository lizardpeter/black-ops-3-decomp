#!/usr/bin/env python3
"""Match functions of a target build (retail, no symbols) to a reference build (with PDB/MAP).

    python3 tools/match/match.py <reference-build> <target-build> [--originals DIR] [--same-compiler]

--same-compiler tightens the size check for two builds compiled the same way (e.g. the two server
builds, which is how the matcher is validated against ground truth: tools/match/validate.py).

Reads analysis/<build>/functions.tsv and ghidra/callgraph.tsv for both builds, and the two original exes
(from DIR, default .work/originals, fetched with tools/fetch_originals.py; an Arxan-protected build must be its
unpacked image) and disassembles every function (x64) to find its references to strings and its distinctive
immediates.

Writes analysis/<target>/match/functions.tsv (generated; never hand-edit), one file for every reference build:
a run replaces the rows of its own reference and keeps the others':
  target_va  ref_va  ref_name  source  method  confidence  evidence

Methods, in the order they run:
  string     the pair are the only functions in their builds referencing a given string
             (several such strings strengthen the match; conflicting candidates are dropped)
  constant   the same with distinctive numeric immediates (at least two shared, each unique on both sides)
  named      a string registered or tabled together with exactly one function on each side: a string and a
             function address loaded for the same call (Cmd_AddCommand("name", Func)), or a {name, ..., function}
             entry in a data table (script built-ins, callbacks)
  callee     propagation: a matched pair's unmatched callees pair up when each side has exactly one
             candidate with the same matched-callee signature, or exactly one unmatched callee
  caller     the same, upwards through callers
Propagated pairs must also pass structural checks (shared strings when both reference any, size
ratio, callee count). Every match records its evidence. Nothing is matched on position: the retail build is linked with
whole-program optimization and reordered (docs/retail-builds.md).
"""
import bisect
import collections
import csv
import re
import struct
import sys
from pathlib import Path

import pefile

ROOT = Path(__file__).resolve().parents[2]
csv.field_size_limit(1 << 30)


def read_tsv(path):
    with open(path, newline="") as f:
        return list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))


def full_reg(name):
    """x64 register name -> its 64-bit register ('eax' -> 'rax', 'r8d' -> 'r8', 'sil' -> 'rsi')."""
    m = re.fullmatch(r"r(\d+)[dwb]?", name)
    if m:
        return "r" + m.group(1)
    base = {"al": "ax", "ah": "ax", "bl": "bx", "bh": "bx", "cl": "cx", "ch": "cx", "dl": "dx", "dh": "dx",
            "sil": "si", "dil": "di", "bpl": "bp", "spl": "sp"}.get(name)
    if base:
        return "r" + base
    if len(name) == 3 and name[0] in "re":
        return "r" + name[1:]
    if len(name) == 2:
        return "r" + name
    return name


def load_image(path):
    """(image base, image size, memory-mapped image bytes from the base, [(va, bytes) of the data sections]).

    PE: the mapped image; data sections .rdata/.data. Sections by name can repeat (the Arxan-protected Steam build
    has two .text sections), so function bytes are read from the mapped image, not from a section picked by name.
    ELF (the PS4 reference builds): PT_LOAD segments mapped at their virtual addresses (base 0); data sections
    .rodata, .data.rel.ro and .data. Their pointer tables are filled by load-time relocations, so the data-table
    method finds little there; strings, constants and the call graph carry the match."""
    with open(path, "rb") as f:
        magic = f.read(4)
    if magic != b"\x7fELF":
        pe = pefile.PE(str(path), fast_load=True)
        base = pe.OPTIONAL_HEADER.ImageBase
        secs = [(base + s.VirtualAddress, s.get_data()) for s in pe.sections
                if s.Name.rstrip(b"\0") in (b".rdata", b".data")]
        return base, pe.OPTIONAL_HEADER.SizeOfImage, pe.get_memory_mapped_image(), secs
    raw = Path(path).read_bytes()
    phoff, = struct.unpack_from("<Q", raw, 0x20)
    shoff, = struct.unpack_from("<Q", raw, 0x28)
    phentsize, phnum, shentsize, shnum, shstrndx = struct.unpack_from("<HHHHH", raw, 0x36)
    loads = []
    for i in range(phnum):
        p_type, _, p_off, p_va, _, p_filesz, p_memsz, _ = struct.unpack_from("<IIQQQQQQ", raw, phoff + i * phentsize)
        if p_type == 1:  # PT_LOAD
            loads.append((p_va, p_off, p_filesz, p_memsz))
    top = max(va + mem for va, _, _, mem in loads)
    # .bss is huge on these builds: map only what the file holds
    image = bytearray(max(va + fs for va, _, fs, _ in loads))
    for va, off, fs, _ in loads:
        image[va:va + fs] = raw[off:off + fs]
    sh = [struct.unpack_from("<IIQQQQ", raw, shoff + i * shentsize) for i in range(shnum)]
    names = sh[shstrndx][4]
    secs = []
    for name_off, _, flags, addr, off, sz in sh:
        name = raw[names + name_off:raw.index(b"\0", names + name_off)]
        if name in (b".rodata", b".data.rel.ro", b".data") and flags & 2:  # SHF_ALLOC
            secs.append((addr, raw[off:off + sz]))
    return 0, top, bytes(image), secs


class Build:
    def __init__(self, build_id, exe):
        self.id = build_id
        a = ROOT / "analysis" / build_id
        rows = read_tsv(a / "functions.tsv")
        self.fn = {}
        for r in rows:
            if r.get("thunk_of"):
                continue
            va = int(r["va"], 16)
            self.fn[va] = {"va": va, "size": int(r["size"] or 0),
                           "name": r.get("pdb_name") or r.get("ghidra_name", ""), "source": r.get("source", "")}
        self.starts = sorted(self.fn)
        self.callees = collections.defaultdict(set)
        self.callers = collections.defaultdict(set)
        sites = collections.defaultdict(list)
        for e in read_tsv(a / "ghidra" / "callgraph.tsv"):
            c, d = int(e["caller"], 16), int(e["callee"], 16)
            if c in self.fn and d in self.fn and c != d:
                self.callees[c].add(d)
                self.callers[d].add(c)
                sites[c].append((int(e["site"], 16), d))
        # each function's callees in the order of their first call site
        self.call_seq = {}
        for c, ss in sites.items():
            seen, seq = set(), []
            for _, d in sorted(ss):
                if d not in seen:
                    seen.add(d)
                    seq.append(d)
            self.call_seq[c] = seq
        # names the build has from its own symbols (the PS4 ELFs), for seeding from authored identifications
        self.symbol_names = collections.defaultdict(set)
        if (a / "pdb" / "inputs.tsv").exists():
            for r in read_tsv(a / "pdb" / "functions.tsv"):
                self.symbol_names[r["name"]].add(int(r["va"], 16))
        with open(exe, "rb") as f:
            self.elf = f.read(4) == b"\x7fELF"
        self._scan(exe)

    def owner(self, addr):
        i = bisect.bisect_right(self.starts, addr) - 1
        if i < 0:
            return None
        f = self.fn[self.starts[i]]
        return f["va"] if addr < f["va"] + max(f["size"], 1) else None

    def _scan(self, exe):
        """One x64 disassembly pass over every function: the C strings it references and its distinctive
        immediates. x64 code reaches data RIP-relatively (lea rcx, [rip+disp]), so references are resolved from
        the decoded operands rather than by scanning for absolute addresses as on x86."""
        import capstone
        base, size, tdata, data_secs = load_image(exe)
        elf = base == 0
        strs = {}
        for va, d in data_secs:
            for m in re.finditer(rb"[\x20-\x7e\t\n\r]{5,}\x00", d):
                strs[va + m.start()] = m.group()[:-1]
        tva = base
        md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        md.detail = True
        rip = capstone.x86.X86_REG_RIP
        self.str_refs = collections.defaultdict(set)    # string -> {function}
        self.fn_strs = collections.defaultdict(set)     # function -> {string}
        self.const_refs = collections.defaultdict(set)  # immediate -> {function}
        self.fn_consts = collections.defaultdict(set)
        self.named = collections.defaultdict(set)      # string -> {function it names}: registrations, tables
        for va, f in self.fn.items():
            off = va - tva
            if off < 0 or off >= len(tdata) or f["size"] <= 0:
                continue
            # Registrations pair a name string with a function. Two shapes:
            #  - call arguments: the string and the function are loaded between two calls; the pair is taken at the
            #    call, from what was loaded and not stored to memory (one string, one function).
            #  - static initializers (clang's dynamic init of {name, func} statics on the PS4 builds): each value is
            #    stored to a static, and the string's static and the function's static are neighbours. Loads there
            #    run ahead of their stores (the next entry's string is loaded before this entry's function is
            #    stored), so pairing by load order gets entries off by one; pairing by store address does not.
            callee_saved = {"rbx", "rbp", "r12", "r13", "r14", "r15"}
            if not elf:
                callee_saved |= {"rsi", "rdi"}  # Microsoft x64 ABI; System V clobbers them
            recent = []  # RIP-relative loads since the last call: ("s", string) or ("f", function)
            regval = {}  # register -> the ("s"|"f", value) its latest lea produced
            stores = []  # (static address, kind, value)

            stack = []   # (stack offset, kind, value) stored since the last call: {name, func} arrays built on the
            #              stack for one call (MSVC's Lua/script registration tables)

            def pair_by_address(entries):
                entries.sort()
                for i, (dest, kind, value) in enumerate(entries):
                    if kind != "s":
                        continue
                    for dest2, kind2, value2 in entries[i + 1:]:
                        if dest2 - dest > 0x18 or kind2 == "s":
                            break
                        if kind2 == "f":
                            self.named[value].add(value2)
                            break

            def take_call_args():
                names = [x for k, x in recent[-4:] if k == "s"]
                funcs = [x for k, x in recent[-4:] if k == "f"]
                if len(names) == 1 and len(funcs) == 1:
                    self.named[names[0]].add(funcs[0])
                pair_by_address(stack)

            for ins in md.disasm(tdata[off:off + f["size"]], va):
                ops = ins.operands
                if ins.mnemonic.startswith("call"):
                    take_call_args()
                    recent, stack = [], []
                    regval = {r: v for r, v in regval.items() if r in callee_saved}
                elif ins.mnemonic.startswith("j"):
                    recent, stack = [], []
                else:
                    # a register keeps its lea'd value across branches until something writes it
                    for r in ins.regs_access()[1]:
                        regval.pop(full_reg(md.reg_name(r)), None)
                if (ins.mnemonic == "mov" and len(ops) == 2 and ops[0].type == capstone.x86.X86_OP_MEM
                        and ops[0].mem.index == 0 and ops[1].type == capstone.x86.X86_OP_REG
                        and full_reg(md.reg_name(ops[1].reg)) in regval):
                    item = regval[full_reg(md.reg_name(ops[1].reg))]
                    if ops[0].mem.base == rip:
                        stores.append((ins.address + ins.size + ops[0].mem.disp, *item))
                    elif ops[0].mem.base in (capstone.x86.X86_REG_RSP, capstone.x86.X86_REG_RBP):
                        stack.append((ops[0].mem.disp, *item))
                    else:
                        continue
                    if item in recent:
                        recent.remove(item)  # stored, not passed to the next call
                    continue
                for op in ops:
                    if op.type == capstone.x86.X86_OP_MEM and op.mem.base == rip and op.mem.index == 0:
                        target = ins.address + ins.size + op.mem.disp
                        s = strs.get(target)
                        item = None
                        if s is not None:
                            self.str_refs[s].add(va)
                            self.fn_strs[va].add(s)
                            item = ("s", s)
                        elif ins.mnemonic == "lea" and target in self.fn:
                            item = ("f", target)
                        if item:
                            recent.append(item)
                            if ins.mnemonic == "lea" and ops[0].type == capstone.x86.X86_OP_REG:
                                regval[full_reg(md.reg_name(ops[0].reg))] = item
                    elif op.type == capstone.x86.X86_OP_IMM:
                        v = op.imm & 0xFFFFFFFFFFFFFFFF
                        if v < 0x10000 or v > 0xFFFFFFFFFFFF0000:
                            continue
                        # an absolute address, not a constant: on a PE anything inside the image; the PS4 ELFs load
                        # at 0, where that test would drop every constant below the image size, so there only a
                        # value naming a string or a function counts as an address
                        if (base <= v < base + size) if base else (v in strs or v in self.fn):
                            continue
                        if 0xFFFF0000 <= v <= 0xFFFFFFFF:
                            continue  # small negative 32-bit values
                        if v & (v - 1) == 0 or (v + 1) & v == 0:
                            continue  # powers of two and low-bit masks are everywhere
                        self.const_refs[v].add(va)
                        self.fn_consts[va].add(v)
            pair_by_address(stores)
        # data tables of {const char *name; ...; function pointer} (script built-ins, command and callback tables)
        for _, d in data_secs:
            for i in range(0, len(d) - 32, 8):
                sv = struct.unpack_from("<Q", d, i)[0]
                st = strs.get(sv)
                if st is None:
                    continue
                for k in (8, 16, 24):
                    fv = struct.unpack_from("<Q", d, i + k)[0]
                    if fv in self.fn:
                        self.named[st].add(fv)
                        break
                    if strs.get(fv) is not None:
                        break  # next entry's name: no function in this entry


def main():
    ref_id, tgt_id = sys.argv[1], sys.argv[2]
    originals = Path(sys.argv[sys.argv.index("--originals") + 1]) if "--originals" in sys.argv \
        else ROOT / ".work" / "originals"
    ref = Build(ref_id, originals / f"{ref_id}.exe")
    tgt = Build(tgt_id, originals / f"{tgt_id}.exe")

    match = {}       # tgt va -> (ref va, method, confidence, evidence)
    matched_ref = {}  # ref va -> tgt va

    size_lo, size_hi = (0.5, 2.0) if "--same-compiler" in sys.argv else (0.15, 6.0)
    # A reference from another compiler family (the PS4 builds: clang, against MSVC) inlines different callees, so
    # the callee/caller left over after the strong matches is often a different function. Propagation from such a
    # reference must also be close in size. (Checked on the Store build against its authored names: the loose
    # window let I_stricmp pair with MOTD_PushFileID, twice its size.)
    other_family = ref.elf != tgt.elf
    prop_lo, prop_hi = (0.5, 2.0) if other_family else (size_lo, size_hi)

    def compatible(t, r):
        """Cheap structural checks a propagated pair must pass."""
        ts, rs = tgt.fn_strs.get(t, set()), ref.fn_strs.get(r, set())
        if ts and rs and not (ts & rs):
            return False  # both reference strings, none in common
        if ts and not rs:
            return False  # target has strings the reference function never references
        if other_family and rs and not ts and len(rs) > 1:
            return False  # the reference has several strings and the target none (one can be an assert the target
            # build compiled out)
        tz, rz = tgt.fn[t]["size"], ref.fn[r]["size"]
        if tz and rz and not (size_lo <= tz / rz <= size_hi):
            return False
        tc, rc = len(tgt.callees[t]), len(ref.callees[r])
        if max(tc, rc) >= 4 and min(tc, rc) * 4 < max(tc, rc):
            return False
        return True

    def accept(t, r, method, conf, ev):
        if t in match or r in matched_ref:
            return False
        if method not in ("string", "name") and not compatible(t, r):
            return False
        if method in ("callee", "caller", "order"):
            tz, rz = tgt.fn[t]["size"], ref.fn[r]["size"]
            if tz and rz and not (prop_lo <= tz / rz <= prop_hi):
                return False
            tk, rk = tgt.fn_consts.get(t, set()), ref.fn_consts.get(r, set())
            if tk and rk and not (tk & rk):
                return False  # both use distinctive constants, none in common
            if other_family:
                # a helper one compiler inlines everywhere survives in the other with many callers; it is then the
                # leftover callee of many functions and pairs with whatever the reference left over
                tc, rc = len(tgt.callers[t]), len(ref.callers[r])
                if max(tc, rc) >= 4 and min(tc, rc) * 4 < max(tc, rc):
                    return False
        match[t] = (r, method, conf, ev)
        matched_ref[r] = t
        return True

    # 0. authored identifications: a target function named in records/names.tsv by a method other than a carried match
    # pairs with the reference function of that name, when the reference has its own symbols and exactly one
    # function of that name. A wrong authored name is then visible as a disagreement downstream.
    if ref.symbol_names:
        for r in read_tsv(ROOT / "records" / "names.tsv"):
            if r["build"] != tgt_id or r["kind"] != "function" or "+match:" in r["method"] or r["name"].startswith("sub_"):
                continue
            hits = ref.symbol_names.get(r["name"], set())
            t = int(r["va"], 16)
            if len(hits) == 1 and t in tgt.fn:
                accept(t, next(iter(hits)), "name", 0.9,
                       f"authored identification ({r['method']}) and the reference symbol share the name {r['name']}")

    # 1. unique strings
    votes = collections.defaultdict(lambda: collections.defaultdict(list))  # tgt -> ref -> [strings]
    for s, rfs in ref.str_refs.items():
        tfs = tgt.str_refs.get(s)
        if len(rfs) == 1 and tfs and len(tfs) == 1:
            votes[next(iter(tfs))][next(iter(rfs))].append(s)
    by_ref = collections.defaultdict(set)
    for t, cands in votes.items():
        for r in cands:
            by_ref[r].add(t)
    for t, cands in votes.items():
        if len(cands) != 1:
            continue  # target function pulled toward several reference functions: inlining, skip
        r, ss = next(iter(cands.items()))
        if len(by_ref[r]) != 1:
            continue  # reference function's strings spread over several target functions
        conf = min(0.99, 0.80 + 0.05 * len(ss))
        accept(t, r, "string", conf, f"{len(ss)} unique string(s): " + repr(ss[0][:60].decode("latin1")))
    n_string = len(match)

    # 1b. unique numeric constants: same rules as strings, but a pair needs two constants (one is too weak)
    cvotes = collections.defaultdict(lambda: collections.defaultdict(list))
    for v, rfs in ref.const_refs.items():
        tfs = tgt.const_refs.get(v)
        if len(rfs) == 1 and tfs and len(tfs) == 1:
            cvotes[next(iter(tfs))][next(iter(rfs))].append(v)
    cby_ref = collections.defaultdict(set)
    for t, cands in cvotes.items():
        for r in cands:
            cby_ref[r].add(t)
    for t, cands in cvotes.items():
        if len(cands) != 1:
            continue
        r, vs = next(iter(cands.items()))
        if len(cby_ref[r]) != 1 or len(vs) < 2:
            continue
        accept(t, r, "constant", min(0.95, 0.75 + 0.05 * len(vs)),
               f"{len(vs)} unique constant(s): " + ", ".join(f"{v:#x}" for v in vs[:4]))

    # 1c. names attached to functions by registrations (Cmd_AddCommand("name", Func)) and data tables
    nvotes = collections.defaultdict(lambda: collections.defaultdict(list))
    for st, rfs in ref.named.items():
        tfs = tgt.named.get(st)
        if len(rfs) == 1 and tfs and len(tfs) == 1:
            nvotes[next(iter(tfs))][next(iter(rfs))].append(st)
    nby_ref = collections.defaultdict(set)
    for t, cands in nvotes.items():
        for r in cands:
            nby_ref[r].add(t)
    for t, cands in nvotes.items():
        if len(cands) != 1:
            continue
        r, ss = next(iter(cands.items()))
        if len(nby_ref[r]) != 1:
            continue
        accept(t, r, "named", min(0.97, 0.85 + 0.04 * len(ss)),
               f"registered/tabled under {len(ss)} name(s): " + repr(ss[0][:60].decode("latin1")))

    # 2./3. call-graph propagation until nothing changes
    def signature(build, va, mapping):
        """Matched neighbours of a function, expressed in reference addresses."""
        return (frozenset(mapping(x) for x in build.callees[va] if mapping(x) is not None),
                frozenset(mapping(x) for x in build.callers[va] if mapping(x) is not None))

    rounds = 0
    while True:
        rounds += 1
        added = 0
        for direction in ("callee", "caller"):
            for t, (r, *_rest) in list(match.items()):
                tn = [x for x in (tgt.callees[t] if direction == "callee" else tgt.callers[t]) if x not in match]
                rn = [x for x in (ref.callees[r] if direction == "callee" else ref.callers[r]) if x not in matched_ref]
                if not tn or not rn:
                    continue
                if len(tn) == 1 and len(rn) == 1:
                    if accept(tn[0], rn[0], direction, 0.75, f"only unmatched {direction} of {ref.fn[r]['name']}"):
                        added += 1
                    continue
                # pair by matched-neighbour signature when it is unique on both sides
                tsig = collections.defaultdict(list)
                for x in tn:
                    tsig[signature(tgt, x, lambda v: match[v][0] if v in match else None)].append(x)
                rsig = collections.defaultdict(list)
                for x in rn:
                    rsig[signature(ref, x, lambda v: v if v in matched_ref else None)].append(x)
                for sig, txs in tsig.items():
                    if len(txs) == 1 and len(rsig.get(sig, [])) == 1 and (sig[0] or len(sig[1]) > 1):
                        if accept(txs[0], rsig[sig][0], direction, 0.85,
                                  f"{direction} of {ref.fn[r]['name']} with the same {len(sig[0])} matched callees "
                                  f"and {len(sig[1])} matched callers"):
                            added += 1
        # call order: inside a matched pair, the unmatched callees between two matched calls (or a sequence end)
        # pair up when there is exactly one on each side
        for t, (r, *_rest) in list(match.items()):
            ts, rs = tgt.call_seq.get(t, []), ref.call_seq.get(r, [])
            if not ts or not rs:
                continue
            rpos = {v: i for i, v in enumerate(rs)}
            anchors = [(-1, -1)]
            for i, v in enumerate(ts):
                if v in match and match[v][0] in rpos:
                    j = rpos[match[v][0]]
                    if j > anchors[-1][1]:
                        anchors.append((i, j))
            anchors.append((len(ts), len(rs)))
            for (i0, j0), (i1, j1) in zip(anchors, anchors[1:]):
                tg = [x for x in ts[i0 + 1:i1] if x not in match]
                rg = [x for x in rs[j0 + 1:j1] if x not in matched_ref]
                if len(tg) == 1 and len(rg) == 1 and i1 - i0 == 2 and j1 - j0 == 2:
                    after = ref.fn[rs[j0]]["name"] if j0 >= 0 else "the start"
                    if accept(tg[0], rg[0], "order", 0.8,
                              f"the only call of {ref.fn[r]['name']} after {after}, in the same position"):
                        added += 1
        if not added:
            break

    out = ROOT / "analysis" / tgt_id / "match"
    out.mkdir(parents=True, exist_ok=True)
    # one file for every reference: this run replaces only its own reference's rows
    header = "target_va\tref_build\tref_va\tref_name\tsource\tmethod\tconfidence\tevidence"
    rows = []
    if (out / "functions.tsv").exists():
        with open(out / "functions.tsv") as f:
            next(f, None)
            rows = [line.rstrip("\n") for line in f if line.split("\t", 2)[1] != ref_id]
    for t in sorted(match):
        r, method, conf, ev = match[t]
        rf = ref.fn[r]
        rows.append(f"{t:09X}\t{ref_id}\t{r:09X}\t{rf['name']}\t{rf['source']}\t{method}\t{conf:.2f}\t"
                    f"{ev.replace(chr(9), ' ').replace(chr(10), ' ')}")
    rows.sort(key=lambda line: tuple(line.split("\t", 2)[:2]))
    with open(out / "functions.tsv", "w", newline="\n") as f:
        f.write(header + "\n" + "".join(r + "\n" for r in rows))
    methods = collections.Counter(m[1] for m in match.values())
    print(f"{tgt_id} <- {ref_id}: {len(match):,} of {len(tgt.fn):,} target functions matched "
          f"({100 * len(match) / len(tgt.fn):.1f}%); by method {dict(methods)}; propagation rounds {rounds}")


if __name__ == "__main__":
    main()
