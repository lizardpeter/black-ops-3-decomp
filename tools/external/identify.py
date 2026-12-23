#!/usr/bin/env python3
"""Name the Store exe's functions that come from the libraries in external/.

    python3 tools/external/identify.py [--write] [--validate]

Needs what extent.py needs, clang and capstone. Every library is compiled several ways (gcc and clang, with and without
inlining), since none of them inlines what the exe's compiler did. Then, per library, in the functions around those
extent.py gives it (records/library.tsv):

- table: a constant structure of the library that holds function pointers (a FreeType module class, say) is found in the
  exe by everything in it that isn't a pointer, and by its strings. Its pointers name the functions.
- code: functions are compared by what the compiler can't change much: structure offsets, constants, the strings and
  tables they use (as addresses in the exe), system functions they call, and calls from and to functions already named.
  Each counts by how rare it is in that part of the exe. A pair is kept when each is clearly the other's best, and the
  round repeats with the new names until nothing is added.

--validate leaves out every table and hand-made name and reports how often `code` gives the name that those give.
--write adds the names to records/names.tsv (method `library table` or `library code`) in place of this tool's earlier
rows. Rows with any other method win, except names the matcher carried (`...+match:...`): those are replaced, so run
tools/match/carry_names.py first after changing this tool, to have them back where it no longer has a name.
"""
import bisect
import csv
import functools
import math
import os
import re
import struct
import sys
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import capstone
import pefile

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check  # noqa: E402
import extent  # noqa: E402

BUILD = check.BUILDS[0]
PS4 = check.ROOT / "analysis" / "PS4_Beta_Release" / "functions.tsv"
NAMES = check.ROOT / "records" / "names.tsv"
GCC, CLANG = [check.CC], ["clang", "--target=x86_64-w64-windows-gnu"]
VARIANTS = {"gcc": GCC + ["-O2"], "gcc-noinline": GCC + ["-O2", "-fno-inline", "-fno-ipa-sra", "-fno-ipa-cp", "-fno-partial-inlining", "-fno-toplevel-reorder"],
            "gcc-s": GCC + ["-Os"], "clang": CLANG + ["-O2", "-fno-vectorize", "-fno-slp-vectorize"],
            "clang-noinline": CLANG + ["-O1", "-fno-inline"]}
COMMON = ["-w", "-std=gnu89", "-fdata-sections", "-ffunction-sections", "-fno-asynchronous-unwind-tables", "-fno-builtin"]
MARGIN = 0x8000   # how far around a library's known functions its others may lie
FLOOR, LEAD = 0.30, 1.25
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
md.detail = True


# ---- the libraries, compiled

class Obj:
    """An x64 COFF object: sections with their relocations, and symbols."""

    def __init__(self, path):
        d = path.read_bytes()
        _, nsec, _, symoff, nsym, _, _ = struct.unpack_from("<HHIIIHH", d)
        strtab = symoff + 18 * nsym

        def name(raw):
            if raw[:4] == b"\0\0\0\0":
                o = strtab + struct.unpack_from("<I", raw, 4)[0]
            elif raw[:1] == b"/" and raw[1:].rstrip(b"\0").isdigit():
                o = strtab + int(raw[1:].rstrip(b"\0"))
            else:
                return raw.rstrip(b"\0").decode("latin1")
            return d[o:d.index(b"\0", o)].decode("latin1")
        self.syms, i = {}, 0
        while i < nsym:
            o = symoff + 18 * i
            value, sec, typ, cls, aux = struct.unpack_from("<IhHBB", d, o + 8)
            self.syms[i] = (name(d[o:o + 8]), sec, value, typ, cls)
            i += 1 + aux
        # what is at a place of a section: relocations to static functions and data name the section only
        self.at = {(sec, value): n for n, sec, value, typ, cls in self.syms.values() if sec > 0 and not n.startswith(".")}
        self.static = {n for n, sec, _, typ, cls in self.syms.values() if sec > 0 and typ == 0x20 and cls == 3}
        self.sections = []
        for s in range(nsec):
            o = 20 + 40 * s
            _, _, size, raw, rel, _, nrel, _, flags = struct.unpack_from("<IIIIIIHHI", d, o + 8)
            rels = [struct.unpack_from("<IIH", d, rel + 10 * r) for r in range(nrel)]
            self.sections.append((name(d[o:o + 8]), d[raw:raw + size] if raw else b"", rels, flags))


def compile_all(lib):
    """{variant: {unit: Obj}}"""
    src = check.EXTERNAL / lib["dir"]
    skip = {p for g in lib.get("skip", []) for p in src.glob(g)}
    units = [p for g in lib["units"] for p in sorted(src.glob(g)) if p not in skip]
    flags = COMMON + lib["flags"] + [f"-I{check.EXTERNAL / i}" for i in lib["includes"]] + [f"-I{src}"]
    jobs = []
    for v in VARIANTS:
        for u in units:
            o = check.OUT / "identify" / v / lib["name"] / u.relative_to(src).with_suffix(".o")
            o.parent.mkdir(parents=True, exist_ok=True)
            jobs.append((v, u, o))

    def one(job):
        v, u, o = job
        if not o.exists():
            check.run([*VARIANTS[v], *flags, "-c", u, "-o", o])
        return v, u.relative_to(src).as_posix(), Obj(o)
    out = defaultdict(dict)
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        for v, u, o in pool.map(one, jobs):
            out[v][u] = o
    return out


def resolve(o, sym, add):
    """(name, section, offset) a relocation leads to."""
    n, sec, value, _, _ = o.syms[sym]
    if sec > 0:
        n = o.at.get((sec, value + add), n if not n.startswith(".") else "")
    return clean(n.removeprefix("__imp_").removeprefix(".refptr.")), sec, value + add


def clean(name):
    return re.sub(r"\.(constprop|isra|part|cold|lto_priv)\b.*|\.\d+$", "", name)


# ---- the exe

class Target(extent.Exe):
    def __init__(self, build):
        super().__init__(build)
        pe = pefile.PE(str(Path(os.environ.get("T7_ORIGINALS", check.ROOT / ".work" / "originals")) / f"{build}.exe"))
        self.imports = {i.address: (i.name or b"").decode() for e in pe.DIRECTORY_ENTRY_IMPORT for i in e.imports}
        self.size = {va: n for va, n, _ in self.functions}
        self.found = {}
        self.thunks = {}
        for va, n in self.size.items():
            b = self.image[va - self.base:va - self.base + 6]
            if n <= 8 and b[:2] == b"\xff\x25" and (at := va + 6 + struct.unpack_from("<i", b, 2)[0]) in self.imports:
                self.thunks[va] = self.imports[at].lstrip("_")

    def find(self, body, align=1, limit=4):
        """Addresses of the bytes outside the code."""
        key = (body, align)
        if key not in self.found:
            at, i = [], self.image.find(body, self.hi)
            while i >= 0 and len(at) <= limit:
                if i % align == 0:
                    at.append(self.base + i)
                i = self.image.find(body, i + 1)
            self.found[key] = at if len(at) <= limit else []
        return self.found[key]

    def code(self, va):
        o = va - self.base
        return self.image[o:o + self.size[va]]


SYSTEM = {"memcpy", "memmove", "memset", "memcmp", "memchr", "strlen", "strcmp", "strncmp", "strcpy", "strncpy", "strcat", "strstr",
          "strrchr", "strchr", "qsort", "malloc", "free", "realloc", "calloc", "strtol", "strtod", "longjmp", "_setjmp", "fopen",
          "fclose", "fread", "fseek", "ftell", "fwrite", "getenv", "localeconv", "time", "clock", "sprintf", "strtoll"}


ALIKE = {"imul": "mul", "mul": "mul", "div": "div", "idiv": "div", "bswap": "bswap", "rol": "rol", "ror": "rol", "mulss": "mulss",
         "mulsd": "mulsd", "divss": "divss", "divsd": "divsd", "sqrtss": "sqrt", "sqrtsd": "sqrt", "xor": "xor"}


def operands(i):
    """Features of one instruction that need no relocation: constants, offsets into structures, uncommon operations."""
    if i.mnemonic in ALIKE and not (i.mnemonic == "xor" and i.operands[0].type == i.operands[1].type == capstone.x86.X86_OP_REG
                                    and i.operands[0].reg == i.operands[1].reg):
        yield "m", ALIKE[i.mnemonic]
    for op in i.operands:
        if op.type == capstone.x86.X86_OP_IMM and i.id not in BRANCH:
            v = op.imm & (1 << 8 * max(op.size, 1)) - 1
            if v >= 1 << 8 * op.size - 1:
                v -= 1 << 8 * op.size
            if not -8 < v < 8 and not (i.reg_name(i.operands[0].reg) or "").endswith("sp"):
                yield "i", abs(v)
        elif op.type == capstone.x86.X86_OP_MEM and op.mem.base not in (0, capstone.x86.X86_REG_RSP, capstone.x86.X86_REG_RIP) \
                and op.mem.disp > 0 and i.mnemonic not in ("lea", "nop"):
            yield "o", op.mem.disp


BRANCH = {getattr(capstone.x86, n) for n in dir(capstone.x86) if re.match(r"X86_INS_(J|CALL|LJMP)", n)}


def target_features(exe, va):
    """(Counter of features, [callee]) of a function of the exe."""
    out, calls = Counter(), []
    for i in md.disasm(exe.code(va), va):
        out.update(operands(i))
        for op in i.operands:
            if op.type == capstone.x86.X86_OP_IMM and i.id in BRANCH:
                if op.imm in exe.thunks:
                    out["s", exe.thunks[op.imm]] += 1
                elif not va <= op.imm < va + exe.size[va]:
                    calls.append(op.imm)
            elif op.type == capstone.x86.X86_OP_MEM and op.mem.base == capstone.x86.X86_REG_RIP:
                at = i.address + i.size + op.mem.disp
                if at in exe.imports:
                    out["s", exe.imports[at].lstrip("_")] += 1
                elif at in exe.size:
                    calls.append(at)
                elif at >= exe.base + exe.hi:
                    out["a", at] += 1
    return out, calls


@functools.lru_cache(maxsize=None)
def background(exe):
    """({feature: functions that have it}, functions) of an even sample of the whole exe: how rare a feature is."""
    sample = exe.starts[::12]
    return Counter(k for va in sample for k in target_features(exe, va)[0]), len(sample)


# ---- reference side

class Library:
    def __init__(self, libs, exe):
        self.name, self.exe = libs[0]["name"], exe
        self.objects, self.home = defaultdict(dict), {}  # home: unit: its library's folder
        for lib in libs:
            for v, units in compile_all(lib).items():
                self.objects[v].update(units)
                self.home.update(dict.fromkeys(units, lib["dir"]))
        self.source, self.variants = {}, defaultdict(list)  # function: unit; function: [(variant, size, features, calls)]
        self.tables = []
        self.foreign = set()  # addresses known to be somebody else's
        self.order = {}  # unit: its functions in the order of the source
        self.shared, self.own = {}, set()  # name of a global function: unit; (unit, name) of every function
        for units in self.objects.values():
            for unit, o in units.items():
                for n, sec, _, typ, cls in o.syms.values():
                    if sec > 0 and typ == 0x20 and not n.startswith("."):
                        self.own.add((unit, clean(n)))
                        if cls == 2:
                            self.shared.setdefault(clean(n), unit)
        for v, units in self.objects.items():
            for unit, o in units.items():
                self.read(v, unit, o)
        self.inline()
        with open(PS4, newline="") as f:
            linked = {r["pdb_name"] for r in csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE)}
        self.elsewhere = linked & {f.split("|")[1] for f in self.variants}
        if len(self.elsewhere) < 20:
            self.elsewhere = set()

    def likely(self, f):
        """Less than 1 for a function that the PS4 build with symbols doesn't have, if it has the library."""
        return 1 if not self.elsewhere or f.split("|")[1] in self.elsewhere else 0.8

    def function(self, unit, name):
        """The key of the function a unit means by a name: its own before another's."""
        if (unit, name) in self.own:
            return f"{unit}|{name}"
        return f"{self.shared[name]}|{name}" if name in self.shared else None

    def inline(self):
        """Add what each function looks like with its static helpers in it: those only it calls, and all of them."""
        plain = {f: next(((s, x, c) for v, s, x, c in variants if v == "gcc-noinline"), None) for f, variants in self.variants.items()}
        static = {f"{unit}|{clean(n)}" for units in self.objects.values() for unit, o in units.items() for n in o.static}
        callers = defaultdict(set)
        for f, p in plain.items():
            for c in p[2] if p else ():
                callers[c].add(f)
        for f, p in plain.items():
            if not p:
                continue
            for label, taken in (("single", lambda c: len(callers[c]) == 1), ("all", lambda c: True)):
                size, feats, calls, todo, depth = p[0], Counter(p[1]), [], [(c, {f}) for c in p[2]], 0
                while todo:
                    c, above = todo.pop()
                    q = plain.get(c)
                    if q and c in static and c not in above and self.source.get(c) == self.source.get(f) and taken(c) and size + q[0] < 8000:
                        size += q[0]
                        feats += q[1]
                        todo += [(k, above | {c}) for k in q[2]]
                        depth += 1
                    else:
                        calls.append(c)
                if depth:
                    self.variants[f].append((label, size, feats, calls))

    @staticmethod
    def text(o, sec, at):
        """The string at an offset of a data section, if it is one."""
        _, data, _, flags = o.sections[sec - 1]
        end = data.find(b"\0", at)
        text = data[at:end] if end >= 0 and not flags & 0xA0 else b""
        return text if len(text) >= 3 and all(32 <= c < 127 or c in (9, 10, 13) for c in text) else b""

    def places(self, o, sec, at):
        """Where in the exe the data at an offset of a section is, if it is recognisable."""
        name, data, rels, flags = o.sections[sec - 1]
        if flags & 0x20 or not data or flags & 0x80:
            return []
        if text := self.text(o, sec, at):
            return [va for va in self.exe.find(text + b"\0", limit=8)]
        if not rels and len(data) >= 12 and check.distinctive(data) and not name.startswith((".rdata$.LC", ".rdata.cst", ".rdata$cst")) \
                and name != ".rdata":
            return [va + at for va in self.exe.find(data.rstrip(b"\0") if len(data) > 64 else data)]
        return []

    def read(self, v, unit, o):
        by_section = defaultdict(list)
        for n, sec, value, typ, cls in o.syms.values():
            if sec > 0 and o.sections[sec - 1][3] & 0x20 and (typ == 0x20) and not n.startswith(".text"):
                by_section[sec].append((value, n))
        for sec, starts in by_section.items():
            _, data, rels, _ = o.sections[sec - 1]
            starts.sort()
            for k, (start, n) in enumerate(starts):
                if ".cold" in n:
                    continue
                stop = starts[k + 1][0] if k + 1 < len(starts) else len(data)
                body = data[start:stop].rstrip(b"\x90\xcc")
                fix = {at - start: (sym, typ) for at, sym, typ in rels if start <= at < stop}
                out, calls = Counter(), []
                for i in md.disasm(body, start):
                    a = i.address - start
                    fixed = [(f, fix[f]) for f in range(a, a + i.size) if f in fix]
                    if not fixed:
                        out.update(operands(i))
                        continue
                    f, (sym, typ) = fixed[0]
                    c, s_sec, s_at = resolve(o, sym, struct.unpack_from("<i", body, f)[0])
                    if key := self.function(unit, c):
                        calls.append(key)
                    elif s_sec > 0:
                        for va in self.places(o, s_sec, s_at):
                            out["a", va] += 1
                    elif s_sec == 0:
                        out["s", c.lstrip("_")] += 1
                    rest = Counter(operands(i))
                    rest = Counter({k: x for k, x in rest.items() if k[0] == "i"})
                    out.update(rest)
                key = f"{unit}|{clean(n)}"
                self.source.setdefault(key, unit)
                self.variants[key].append((v, len(body), out, calls))
            if v == "gcc-noinline":  # which keeps the functions in the source's order
                for _, n in starts:
                    self.order.setdefault(unit, []).append(f"{unit}|{clean(n)}")
        if v != "gcc":
            return
        for k, (name, data, rels, flags) in enumerate(o.sections):
            if flags & 0x20 or not rels or not re.match(r"\.(r?data)", name) or len(data) < 16:
                continue
            fields = []
            for at, sym, typ in rels:
                if typ == 1:
                    fields.append((at, *resolve(o, sym, struct.unpack_from("<q", data, at)[0])))
            if fields:
                self.tables.append((unit, name.split("$", 1)[-1], o, data, fields))

    def by_table(self):
        """{address: (function, table)} from the library's structures of pointers."""
        out, exe = {}, self.exe
        for unit, name, o, data, fields in self.tables:
            functions = [(at, self.function(unit, n)) for at, n, s, _ in fields if self.function(unit, n)]
            strings = [(at, [struct.pack("<Q", va) for va in self.places(o, s, add)]) for at, n, s, add in fields if not self.function(unit, n) and s > 0]
            if any(not p and self.text(o, s, add) for (at, p), (s, add) in zip(strings, [(s, add) for at, n, s, add in fields
                                                                                       if not self.function(unit, n) and s > 0])):
                continue  # it has a string the exe doesn't have, or has too often to tell
            strings = [(at, p) for at, p in strings if p]
            if not functions:
                continue
            holes = {at + k for at, *_ in fields for k in range(8)}
            fixed = sum(1 for k, b in enumerate(data) if k not in holes and b)
            if fixed + 6 * len(strings) < 6 and len(functions) < 4:
                continue
            known = dict(strings)
            data = data[:max(len(data.rstrip(b"\0")), max(at for at, *_ in fields) + 8)]  # without the section's padding
            parts, k = [], 0
            while k < len(data):
                if k in known:
                    parts.append(b"(?:" + b"|".join(re.escape(p) for p in known[k]) + b")")
                    k += 8
                elif k in holes:
                    # any address in the image: 00000001 4xxxxxxx
                    parts.append(rb"[\s\S]{3}[\x40-\x5a]\x01\x00\x00\x00")
                    k += 8
                else:
                    parts.append(re.escape(data[k:k + 1]))
                    k += 1
            pattern = re.compile(b"".join(parts))
            # look for its longest fixed piece first
            fixed_runs = [m for m in re.finditer(rb"\x01+", bytes(k not in holes for k in range(len(data))))]
            whole = max(((data[m.start():m.end()], m.start()) for m in fixed_runs), key=lambda x: (len(set(x[0])), len(x[0])), default=(b"", 0))
            pieces = [(p, k) for k, ps in known.items() for p in ps] if known else [whole]
            at = set()
            for piece, k in pieces:
                i = exe.image.find(piece, exe.hi) if piece else -1
                while i >= 0 and len(at) < 2:
                    if i >= k and (i - k) % 8 == 0 and pattern.match(exe.image, i - k):
                        at.add(i - k - exe.hi)
                    i = exe.image.find(piece, i + 1)
            at = sorted(at)
            if len(at) != 1:
                continue
            pairs = [(struct.unpack_from("<Q", exe.image, exe.hi + at[0] + f)[0], n) for f, n in functions]
            if all(va in exe.size for va, _ in pairs):
                for va, n in pairs:
                    out.setdefault(va, set()).add((n, name))
        # two names at one address: the linker kept one copy of functions with the same code
        return {va: min(s) + (sorted({n for n, _ in s} - {min(s)[0]}),) for va, s in out.items()}


def source_functions(folder):
    """[(function, file, text)] of the C++ in a folder; a lambda is one of its own, `outer::<lambda>`."""
    out = []
    token = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)+\'|^[ \t]*#(?:[^\n]*\\\n)*[^\n]*|[A-Za-z_~][\w]*|::|[^\s\w]|\d[\w.]*', re.S | re.M)
    for path in sorted(folder.rglob("*")):
        if path.suffix not in (".cpp", ".c", ".h", ".hpp"):
            continue
        toks = [m.group(0) for m in token.finditer(path.read_text(errors="ignore")) if not re.match(r"//|/\*|[ \t]*#", m.group(0))]
        stack, since = [], []  # what each open brace is: (name of a function or class, its tokens or None)
        for tok in toks:
            if tok == "{":
                fn = next((x for x in reversed(stack) if x[1] is not None), None)
                text = " ".join(since)
                if fn:
                    lam = re.search(r"\[[^\[\]]*\] (?:\((?:[^()]|\([^()]*\))*\) )?(?:mutable |noexcept |-> [\w:<> ]+ )*$", text + " ")
                    stack.append((f"{fn[0]}::<lambda>", []) if lam and not re.search(r"\w \[[^\[\]]*\] $", text + " ") else ("", None))
                    if stack[-1][1] is not None:
                        out.append((stack[-1][0], path, stack[-1][1]))
                else:
                    kind = re.search(r"\b(?:class|struct|namespace|union|enum) (?:class )?([\w:]+(?: :: \w+)*)[^()=]*$", text)
                    # an initializer list between the parameters and the body
                    head = re.sub(r"\) (?:const |noexcept |override )*: (?!:).*$", ") ", text)
                    name = re.search(r"((?:[\w~]+ :: )*~? ?[\w]+) \($", head[:head.index("(") + 1]) if "(" in head else None
                    if kind and not (name and text.rstrip().endswith((")", "const", "noexcept", "override"))):
                        stack.append((kind.group(1), None))
                    elif name and "=" not in head[:head.index("(")]:
                        owner = [x[0] for x in stack if x[0] and x[1] is None and not re.fullmatch(r"xbox|services|legacy|cpp|system", x[0])]
                        full = name.group(1).replace(" ", "")
                        full = "::".join([o.replace(" ", "") for o in owner[-1:] if o[:1].isupper()] + [full]) if "::" not in full else full
                        stack.append((full, []))
                        out.append((full, path, stack[-1][1]))
                    else:
                        stack.append(("", None))
                since = []
            elif tok == "}":
                if stack:
                    stack.pop()
                since = []
            else:
                fn = next((x for x in reversed(stack) if x[1] is not None), None)
                if fn:
                    fn[1].append(tok)
                since = [] if tok == ";" else since + [tok]
    return out


def by_string(exe, spec, owned):
    """{address: (function, file, string)}: the function of a source that can't be compiled whose string only it uses, in
    the source and in the exe."""
    folder = check.EXTERNAL / spec["dir"]
    functions = source_functions(folder)
    users, body = defaultdict(set), {}
    for name, path, toks in functions:
        last = name.removesuffix("::<lambda>").split("::")[-1]
        if last.isupper() or re.match(r"m_|_[A-Z]", last) or path.suffix != ".cpp" and "::" not in name:
            continue  # a macro, or a member's initializer
        rel = path.relative_to(folder).as_posix()
        body.setdefault((name, rel), set()).update(toks)
        for k, tok in enumerate(toks):
            if tok.startswith('"') and len(tok) >= 10 and not (k and toks[k - 1].startswith('"')) and not (k + 1 < len(toks) and toks[k + 1].startswith('"')):
                users[tok[1:-1]].add((name, rel))
    found = defaultdict(dict)
    for text, fs in users.items():
        if len(fs) != 1:
            continue
        raw = text.replace("\\\\", "\\").replace('\\"', '"').replace("\\n", "\n").encode("latin1", "ignore")
        if len(set(raw)) < 6:
            continue
        for enc in (raw + b"\0",):
            at = exe.find(enc, limit=1)
            callers = [i for va in at for i in exe.users(va - exe.base)]
            if len(at) == 1 and len(callers) == 1:
                found[exe.starts[callers[0]]].setdefault(next(iter(fs)), text)
    out, where = {}, defaultdict(set)
    for va, fs in found.items():
        if owned.get(va) != spec["name"]:  # the game and DemonWare have some of the same words
            continue
        if len(fs) > 1:  # one of them has the others inlined: the one that names them
            fs = {f: s for f, s in fs.items() if all(g == f or g[0].split("::")[-1] in body[f] or g[0].startswith(f[0] + "::") for g in fs)}
        if len(fs) == 1:
            (f, text), = fs.items()
            out[va] = (*f, text)
            where[f].add(va)
    return {va: x for va, x in out.items() if len(where[x[:2]]) == 1 or "<lambda>" in x[0]}


def pool(exe, lib, owned, taken):
    """The exe's functions that can be the library's."""
    at = sorted(va for va, name in owned.items() if name == lib)
    groups = []
    for va in at:
        if groups and va - groups[-1][-1] <= MARGIN:
            groups[-1].append(va)
        else:
            groups.append([va])
    big = max(map(len, groups), default=0)
    out = set()
    for g in groups:
        if len(g) >= min(3, big):
            i, j = bisect.bisect_left(exe.starts, g[0] - MARGIN), bisect.bisect(exe.starts, g[-1] + MARGIN)
            out.update(exe.starts[i:j])
    return {va for va in out if va not in taken and owned.get(va, lib) == lib}


def by_code(exe, lib, candidates, seeds, allowed=None, floor=FLOOR, order=None):
    """{address: (function, score)}: seeds is {address: function}; allowed(function, address) limits the pairs.
    With order, instead: [(address, function, score)] of aligned pairs, for each (addresses, functions) of it."""
    feats = {va: target_features(exe, va) for va in candidates | set(seeds)}
    callers = defaultdict(set)
    for va, (_, calls) in feats.items():
        for c in calls:
            callers[c].add(va)
    df = Counter(k for va, (f, _) in feats.items() for k in f)
    n = len(feats)
    everywhere, total = background(exe)

    @functools.lru_cache(maxsize=None)
    def weight(k):
        rare = math.log((total + 1) / (everywhere.get(k, 0) + 0.5))
        here = math.log((n + 1) / (df.get(k, 0) + 0.5))
        return max(0.05, min(7, 0.75 * rare + 0.25 * here)) * {"a": 1.6, "o": 1.0, "i": 0.9, "s": 1.0, "m": 0.7}[k[0]]

    known = dict(seeds)            # address: function
    score_of = {}
    ref_callers = defaultdict(set)
    for f, variants in lib.variants.items():
        for *_, calls in variants:
            for c in calls:
                ref_callers[c].add(f)
    index = defaultdict(set)
    for va in candidates:
        for k in feats[va][0]:
            if weight(k) >= 2.5:
                index[k].add(va)

    @functools.lru_cache(maxsize=None)
    def alone(f, va):
        """What the pair has in common and not, apart from calls, for each way the function was compiled."""
        own, out = feats[va][0], []
        for v, size, ref, _ in lib.variants[f]:
            both = only = 0.0
            for k, a in ref.items():
                w, b = weight(k), own.get(k, 0)
                if b:
                    both += w * (1 + 0.25 * min(min(a, b) - 1, 4))
                    only += 0.1 * w * min(abs(a - b), 4)
                else:
                    only += w * (0.35 if k[0] in "sm" else 1) + 0.1 * w * min(a, 4)  # compilers differ in these
            for k, b in own.items():
                if k not in ref:
                    w = weight(k)
                    only += w * (0.35 if k[0] in "sm" else 1) + 0.1 * w * min(b, 4)
            ratio = min(size, exe.size[va]) / max(size, exe.size[va], 1)
            out.append((both, only, 0.55 + 0.45 * min(1, ratio * 1.4)))
        return out

    down_of = {f: [set(calls) for *_, calls in variants] for f, variants in lib.variants.items()}

    def similarity(f, va, small=14):
        best = 0
        named = {known[c] for c in feats[va][1] if c in known}
        up = {known[c] for c in callers[va] if c in known}
        above = ref_callers[f]
        for (both, only, factor), down in zip(alone(f, va), down_of[f]):
            hit = len(down & named)
            both += 5 * hit + 4 * len(up & above)
            only += 2.5 * (len(named) - hit + len(down & placed) - hit) + 2 * len(up - above)
            if both < (4 if small else 1e-6):
                continue
            s = both / (both + only + 2) * factor * (min(1, both / small) if small else 1)
            best = max(best, s)
        return best * lib.likely(f)

    if order is not None:
        placed = set(known.values())
        return [x for vas, fs in order for x in align(vas, fs, lambda f, va: similarity(f, va, 0))]
    while True:
        placed = set(known.values())
        free = [f for f in lib.variants if f not in placed]
        rank, back = {}, defaultdict(list)
        neighbours = defaultdict(set)
        for va, f in known.items():
            for c in feats[va][1] if va in feats else ():
                if c in candidates and c not in known:
                    for *_, calls in lib.variants.get(f, ()):
                        for r in calls:
                            neighbours[r].add(c)
            for c in callers[va]:
                if c in candidates and c not in known:
                    for r in ref_callers[f]:
                        neighbours[r].add(c)
        for f in free:
            near = set(neighbours[f])
            for *_, ref, _ in lib.variants[f]:
                for k in ref:
                    if k in index and len(index[k]) <= max(12, n // 25):
                        near |= index[k]
            scored = sorted(((similarity(f, va), va) for va in near if va not in known and (allowed is None or allowed(f, va))), reverse=True)[:6]
            rank[f] = scored
            for s, va in scored:
                back[va].append((s, f))
        new = {}
        for f, scored in rank.items():
            if not scored or scored[0][0] < floor:
                continue
            s, va = scored[0]
            second = scored[1][0] if len(scored) > 1 else 0
            others = sorted(back[va], reverse=True)
            if others[0][1] != f or others[0][0] != s:
                continue
            rival = others[1][0] if len(others) > 1 else 0
            if s >= LEAD * max(second, rival):
                new[va] = (f, s)
        if not new:
            return {va: (known[va], score_of[va]) for va in score_of}
        # the surest half first: the rest is judged again with their help
        keep = sorted(new.items(), key=lambda x: -x[1][1])
        for va, (f, s) in keep[:max(8, len(keep) // 2)]:
            known[va], score_of[va] = f, s


def align(vas, fs, similarity, least=0.12):
    """The best pairing of two lists that keeps both orders: [(address, function, score)]."""
    n, m = len(vas), len(fs)
    if not n or not m or n * m > 6000:
        return []
    s = [[similarity(f, va) for f in fs] for va in vas]
    best = [[0.0] * (m + 1) for _ in range(n + 1)]
    for i in range(n - 1, -1, -1):
        for j in range(m - 1, -1, -1):
            best[i][j] = max(best[i + 1][j], best[i][j + 1], best[i + 1][j + 1] + s[i][j] - least if s[i][j] > least else 0)
    out, i, j = [], 0, 0
    while i < n and j < m:
        if s[i][j] > least and best[i][j] == best[i + 1][j + 1] + s[i][j] - least:
            out.append((vas[i], fs[j], s[i][j]))
            i, j = i + 1, j + 1
        elif best[i][j] == best[i + 1][j]:
            i += 1
        else:
            j += 1
    return out


def unit_of(f):
    return f.split("|", 1)[0]


def without_strays(names, sure):
    """Leave out a name whose file has its other functions elsewhere, while both its neighbours are of one other file."""
    at = sorted(names)
    count = Counter(unit_of(names[va]) for va in at)
    out = dict(names)
    for a, va, b in zip(at, at[1:], at[2:]):
        u = unit_of(names[va])
        if va not in sure and unit_of(names[a]) == unit_of(names[b]) != u and count[u] > 2:
            del out[va]
    return out


def ranges(names, sure=()):
    """{unit: (first, last)} without the strays."""
    out = {}
    for va, f in sorted(names.items()):
        u = unit_of(f)
        out[u] = (min(va, out.get(u, (va, va))[0]), max(va, out.get(u, (va, va))[1]))
    return out


def in_order(lib, names):
    """Whether the exe has each file's functions in the source's order, and how many pairs say so."""
    rank = {f: k for fs in lib.order.values() for k, f in enumerate(fs)}
    at = [f for _, f in sorted(names.items()) if f in rank]
    pairs = [(a, b) for a, b in zip(at, at[1:]) if unit_of(a) == unit_of(b)]
    good = sum(rank[a] < rank[b] for a, b in pairs)
    return len(pairs) >= 10 and good >= 0.94 * len(pairs), good, len(pairs)


def ends(lib, names, by_name):
    """The addresses of the names that are in order with those around them."""
    rank = {f: k for fs in lib.order.values() for k, f in enumerate(fs)}
    at = [va for va in sorted(names) if names[va] in rank]
    # the longest run of names in order; the others are not used as ends
    key = lambda va: (unit_of(names[va]), rank[names[va]])  # noqa: E731
    keep = []
    for k, va in enumerate(at):
        near = [x for x in at[max(0, k - 3):k + 4] if x != va and (by_name or unit_of(names[x]) == unit_of(names[va]))]
        wrong = sum((x < va) != (key(x) < key(va)) for x in near)
        if not near or 2 * wrong < len(near):
            keep.append(va)
    return keep


def gaps(exe, lib, names, free, by_name):
    """[(addresses, functions)] between two names, for a library that keeps the source's order. by_name: the files come
    in the order of their names too, so whole files can lie in a gap."""
    rank = {f: k for fs in lib.order.values() for k, f in enumerate(fs)}
    keep = ends(lib, names, by_name)
    used = set(names.values())
    units = sorted(lib.order)
    out = []
    for a, b in zip([None] + keep, keep + [None]):
        ua, ub = a and unit_of(names[a]), b and unit_of(names[b])
        after = lib.order[ua][rank[names[a]] + 1:] if a else []
        before = lib.order[ub][:rank[names[b]]] if b else []
        if a and b and ua == ub:
            fs = lib.order[ua][rank[names[a]] + 1:rank[names[b]]]
        elif a and b:
            between = [f for u in units if ua < u < ub for f in lib.order[u]] if by_name else []
            fs = after + between + before
        else:
            fs = after or before
        i = bisect.bisect(exe.starts, a) if a else max(0, bisect.bisect_left(exe.starts, b) - len(fs) - 4)
        j = bisect.bisect_left(exe.starts, b) if b else min(len(exe.starts), i + len(fs) + 4)
        around = exe.starts[i:j]
        if not a or not b:  # an open end: up to the first function of somebody else's
            stop = [k for k, va in enumerate(around) if va in lib.foreign]
            around = around[:stop[0]] if stop and a else around[stop[-1] + 1:] if stop else around
        vas = [va for va in around if va in free and va not in names]
        fs = [f for f in fs if f not in used]
        if vas and fs:
            out.append((vas, fs))
    return out


def everything(exe, lib, candidates, seeds, sure, log=False):
    """{address: (function, score, method)} from all the stages after the tables."""
    out = {va: (f, s, "library code") for va, (f, s) in by_code(exe, lib, candidates, seeds).items()}

    def names():
        return {**{va: f for va, (f, *_) in out.items()}, **seeds}

    def drop():
        kept = without_strays(names(), sure)
        for va in [va for va in out if va not in kept]:
            del out[va]
    drop()
    ordered, good, pairs = in_order(lib, names())
    if log:
        print(f"  {good} of {pairs} neighbours in a file are in the source's order")
    by_file = False
    for _ in range(3):
        before = len(out)
        if ordered:
            for va in [va for va in out if va not in ends(lib, names(), by_file) and out[va][2] == "library code"]:
                del out[va]  # out of order: a helper's name on the function it was inlined into, say
            at = [unit_of(f) for _, f in sorted(names().items())]
            changes = [(a, b) for a, b in zip(at, at[1:]) if a != b]
            by_file = len(changes) > 8 and sum(a < b for a, b in changes) >= 0.9 * len(changes)
            for va, f, s in by_code(exe, lib, candidates, names(), order=gaps(exe, lib, names(), candidates, by_file)):
                out[va] = (f, s, "library order")
        else:
            where = ranges(without_strays(names(), ()))
            slack = 0x400
            if sum(map(len, lib.order.values())) < 3 * len(lib.order):  # a function a file: anywhere among the library's
                lo, hi = min(names(), default=0), max(names(), default=0)
                where = {u: (lo, hi) for u in lib.order}
            for va, (f, s) in by_code(exe, lib, candidates, names(), floor=0.17, allowed=lambda f, va: unit_of(f) in where and
                                      where[unit_of(f)][0] - slack <= va <= where[unit_of(f)][1] + slack).items():
                out[va] = (f, s, "library file")
        if len(out) == before:
            break
    drop()
    return out


def trusted(va, found, named, foreign):
    """Whether a weaker identification stands: not against another's name, and not alone, away from the library's others."""
    _, score, method = found
    if method == "library code" and score >= 0.75:
        return True
    if method == "library code" and score < 0.5 and min((abs(x - va) for x in named if x != va), default=MARGIN) > 0x1000:
        return False
    near = sum(abs(x - va) <= MARGIN for x in named)
    return near >= 5 and (va not in foreign or method == "library code" and score >= 0.5)


def main():
    exe = Target(BUILD)
    with open(NAMES, newline="") as f:
        rows = list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))
    mine = [r for r in rows if r["build"] == BUILD and r["kind"] == "function" and not r["method"].startswith("library ")]
    carried = {int(r["va"], 16): r for r in mine if "+match:" in r["method"]}  # by the matcher: this tool's names win
    other = {int(r["va"], 16): r for r in mine if "+match:" not in r["method"]}
    with open(extent.RECORD, newline="") as f:
        recorded = {int(r["va"], 16): r["library"] for r in csv.DictReader(f, delimiter="\t") if r["build"] == BUILD}
    result = {}
    only = [a for a in sys.argv[1:] if not a.startswith("--")]
    for spec in check.LIBRARIES:
        if not spec.get("compiled", True) or only and spec["name"] not in only or spec.get("within"):
            continue
        parts = [spec] + [x for x in check.LIBRARIES if x.get("within") == spec["name"]]  # that call each other
        lib = Library(parts, exe)
        table = {va: x for va, x in lib.by_table().items() if va not in other}
        by_name = defaultdict(list)
        for f in lib.variants:
            by_name[f.split("|")[1]].append(f)

        def key(r):
            fs = by_name.get(r["name"].split("::")[-1], ())
            return fs[0] if len(fs) == 1 else None
        hand = {va: key(r) for va, r in other.items() if key(r)}
        names = {x["name"] for x in parts}
        owned = {va: lib.name if n in names else n for va, n in recorded.items()}
        for va in [*table, *hand, *(va for va, r in carried.items() if key(r))]:
            owned[va] = lib.name
        for x in parts:
            owned.update({int(va, 16): lib.name for va in x.get("at", [])})
        taken = {va for va, r in other.items() if va not in hand} | set(result)
        foreign = {va for va, r in carried.items() if r["name"].split("::")[-1] not in by_name} | {
            int(va, 16) for x in check.LIBRARIES if x not in parts for va in x.get("at", [])}
        lib.foreign = foreign
        candidates = pool(exe, lib.name, owned, taken) | set(table)
        print(f"{lib.name}: {len(lib.variants)} functions in the source, {len(candidates)} in reach in the exe")
        seeds = {va: f for va, (f, *_) in table.items()}
        for va, f in hand.items():
            if f not in seeds.values():
                seeds.setdefault(va, f)
        if "--validate" in sys.argv:
            validate(exe, lib, candidates, table, carried, hand, seeds)
        got = everything(exe, lib, candidates, seeds, set(table), log=True)
        got = {va: x for va, x in got.items() if trusted(va, x, {*got, *table}, foreign)}
        for va, (f, t, same) in table.items():
            result[va] = (f, lib, "library table", 0.98, f"pointer in {t}" + (f"; same code as {', '.join(x.split('|')[1] for x in same)}" if same else ""))
        how = {"library code": "closest of the library's functions", "library file": "closest of those of its source file",
               "library order": "in the source's order between named functions"}
        base = {"library code": 0.6, "library file": 0.5, "library order": 0.55}
        for va, (f, s, method) in got.items():
            result[va] = (f, lib, method, round(min(0.95, base[method] + 0.45 * s), 2), f"{how[method]}, score {s:.2f}")
        print(f"  {len(table)} by table, " + ", ".join(f"{n} by {m.split()[1]}" for m, n in Counter(m for *_, m in got.values()).items()))
    for spec in check.LIBRARIES:
        if spec["name"] in extent.SOURCE_ONLY and (not only or spec["name"] in only):
            got = {va: x for va, x in by_string(exe, spec, recorded).items() if va not in result}
            both = [va for va in got if va in other and not other[va]["name"].startswith("sub_")]
            same = [va for va in both if other[va]["name"].split("::")[-1] == got[va][0].split("::")[-1]]
            print(f"{spec['name']}: {len(got)} by string; {len(same)} of {len(both)} as already named by hand",
                  [(other[va]["name"], got[va][0]) for va in both if va not in same])
            for va, (name, file, text) in got.items():
                if va not in other:
                    text = re.sub(r"[\t\n]|\\[nt]", " ", text)[:60]
                    result[va] = (f"{file}|{name}", spec["dir"], "library string", 0.8, f"only user of '{text}' here and in the source")
    if "--write" in sys.argv:
        write(rows, result, other)


def validate(exe, lib, candidates, table, carried, hand, seeds):
    truth = {va: f for va, (f, _, same) in table.items() if not same}
    blind = everything(exe, lib, candidates, {}, ())

    def report(label, truth, got):
        both = [va for va in truth if va in got]
        wrong = [(f"{va:09X}", truth[va].split("|")[-1], *got[va]) for va in both if got[va][0].split("|")[-1] != truth[va].split("|")[-1]]
        print(f"  {label}: {len(both) - len(wrong)} of {len(both)} right, of {len(truth)} known", wrong[:9])
    report("without the tables, against them", truth, blind)
    report("without the tables, against other names", hand, blind)
    names = {f.split("|")[1] for f in lib.variants}
    report("without the tables, against the matcher's", {va: r["name"] for va, r in carried.items() if r["name"] in names}, blind)
    # by order: every second name is left out and found again from its place between the others
    got = everything(exe, lib, candidates, seeds, set(table))
    named = {**seeds, **{va: f for va, (f, *_) in got.items()}}
    if in_order(lib, named)[0]:
        sure = {va: f for va, (f, s, method) in got.items() if method == "library code"}
        out = dict(sorted(sure.items())[::2])
        rest = {va: f for va, f in named.items() if va not in out and (va not in got or got[va][2] == "library code")}
        again = by_code(exe, lib, candidates, rest, order=gaps(exe, lib, rest, candidates, True))
        report("by order, against by code", out, {va: (f, s, "") for va, f, s in again})
    # calls between named functions must be in the source (also through functions it inlined)
    calls = {f: {c for *_, cs in variants for c in cs} for f, variants in lib.variants.items()}

    def reach(f):
        seen, todo = set(), {f}
        while todo:
            todo = {c for x in todo for c in calls.get(x, ())} - seen
            seen |= todo
        return seen
    good, bad = 0, []
    for va, f in named.items():
        inside = reach(f)
        for c in set(target_features(exe, va)[1]) & named.keys():
            if named[c] in inside:
                good += 1
            else:
                bad.append((f.split("|")[1], named[c].split("|")[1]))
    print(f"  calls between named functions that the source has: {good} of {good + len(bad)}", bad[:8])


def write(rows, result, other):
    columns = ["build", "va", "kind", "symbol", "name", "source", "method", "confidence", "evidence"]
    keep = [r for r in rows if not (r["build"] == BUILD and (r["method"].startswith("library ") or r["kind"] == "function" and
                                                             "+match:" in r["method"] and int(r["va"], 16) in result))]
    used = {int(r["va"], 16) for r in keep if r["build"] == BUILD and r["kind"] == "function"}
    for va, (n, lib, method, confidence, evidence) in sorted(result.items()):
        if va not in used:
            keep.append(dict(zip(columns, (BUILD, f"{va:09X}", "function", "", n.split("|")[1],
                                           f"external/{lib if isinstance(lib, str) else lib.home[unit_of(n)]}/{unit_of(n)}", method, str(confidence), evidence))))
    with open(NAMES, "w", newline="") as f:
        f.write("\t".join(columns) + "\n")
        for r in keep:
            f.write("\t".join(r[c] for c in columns) + "\n")


if __name__ == "__main__":
    main()
