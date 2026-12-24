"""The fonts for FreeType's workload: one of every kind it reads, made here or taken from the reportlab package (Bitstream Vera
and some Type 1 fonts), none of them in this repository.    python3 tests/external/fonts.py <directory>

What is made: a TrueType font with a glyph for each instruction of the bytecode, every form of cmap, embedded bitmaps,
variations and vertical metrics; CFF with every operator, plain and CID-keyed; Type 42; CID Type 1; BDF, PCF (also gzip and
compress) and Windows bitmaps; a collection and Macintosh resources around the others.
"""
import gzip
import io
import random
import struct
import sys
from array import array
from pathlib import Path

import reportlab
from fontTools.fontBuilder import FontBuilder
from fontTools.misc.psCharStrings import T2CharString
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.t1Lib import T1Font
from fontTools.ttLib import TTFont, newTable
from fontTools.ttLib.tables import ttProgram
from fontTools.ttLib.ttCollection import TTCollection

GIVEN = Path(reportlab.__file__).parent / "fonts"
be = lambda f, *v: struct.pack(">" + f, *v)  # noqa: E731
le = lambda f, *v: struct.pack("<" + f, *v)  # noqa: E731


# ---- TrueType ------------------------------------------------------------------------------------------------------------
def shape(r, contours=2, curves=True):
    pen = TTGlyphPen(None)
    for c in range(contours):
        x, y, s = 100 + 350 * c + r.randrange(60), r.randrange(100), 200 + r.randrange(300)
        pen.moveTo((x, y))
        if curves:
            pen.qCurveTo((x + s, y - 40), (x + s, y + s))
        else:
            pen.lineTo((x + s, y)), pen.lineTo((x + s, y + s))
        pen.lineTo((x + s // 2, y + s + r.randrange(40))), pen.qCurveTo((x - 30, y + s), (x - 20, y + s // 2), (x, y + 20))
        pen.closePath()
    return pen.glyph()


def bytecode(*ops):
    p = ttProgram.Program()
    p.fromBytecode(bytes(ops))
    return p


def push(*values):
    return [0xB0 + len(values) - 1, *values] if all(0 <= v < 256 for v in values) else \
        [0xB8 + len(values) - 1, *be(f"{len(values)}h", *values)]


def instructions(r, op):
    """A program around one instruction, with points, distances and settings that differ."""
    settings = [0x18, 0x19, 0x7D, 0x7C, 0x3D, 0x7A]
    out = [r.choice([0, 1])] + push(r.randrange(8), r.randrange(8), r.randrange(8)) + [0x10, 0x11, 0x12]
    if r.random() < .5:
        out += [r.choice(settings)]
    if r.random() < .3:
        out += push(r.choice([0x48, 0x68, 0x88, 0xC1])) + [r.choice([0x76, 0x77])]
    if r.random() < .3:  # vectors along a line of two points
        out += push(r.randrange(6), r.randrange(6)) + [r.choice([6, 7, 8, 9])] + ([0x0E] if r.random() < .4 else [])
    if r.random() < .3:
        out += push(r.randrange(1, 3)) + [0x17]
    if 0x86 <= op <= 0x87:
        out += push(2, 5)
    if op in (0x40, 0x41):
        out += [op, 2, 3, 4, 0, 1]
    elif 0xB0 <= op <= 0xBF:
        n = (op & 7) + 1
        out += [op] + [r.randrange(4) for _ in range(n * (2 if op >= 0xB8 else 1))]
    elif op in (0x58, 0x1B, 0x59):  # if, else, endif, one inside another
        out += push(4, r.randrange(2), 6, r.randrange(2)) + [0x58, 0x58, *push(1), 0x21, 0x1B, 0x32, 0x59, 0x20, 0x1B, 0x58, 0x21, 0x59, *push(2), 0x59]
    elif op in (0x1C, 0x78, 0x79):
        out += push(3, 1) + ([0x78] if op == 0x78 else [0x79] if op == 0x79 else [0x21, 0x1C]) + push(1) + push(2)
    elif op in (0x2A, 0x2B):
        out += push(3, 4, 2, r.randrange(3)) + [0x2A] + push(r.randrange(3)) + [0x2B]
    elif op in (0x5D, 0x71, 0x72, 0x73, 0x74, 0x75):  # exceptions at sizes
        first = {0x5D: 0, 0x71: 16, 0x72: 32, 0x73: 0, 0x74: 16, 0x75: 32}[op]
        steps = [v for k in range(4) for v in (((r.randrange(9, 26) - 9 - first) % 16) * 16 + r.randrange(16), r.randrange(6))]
        out += push(*steps[:7]) + push(steps[7] if op < 0x73 and op != 0x5D else 3, 4) + [op]
    elif op == 0x0F:
        out += push(4, 0, 2, 1, 3) + [op]
    else:
        out += push(*(r.randrange(8) for _ in range(6))) + push(r.randrange(8), r.choice([1, 2, 3, 70, 130]), r.randrange(6)) + [op]
        if r.random() < .3:
            out += push(r.randrange(6), r.randrange(6)) + [op]
    return bytecode(*out, 0x30, 0x31)


def truetype(r, plain=False):
    names, glyphs, programs = [".notdef"], {".notdef": shape(r)}, []
    for k in range(3 if not plain else 0):
        for op in range(0xE0 + 0x20):
            programs.append(op)
    for i, op in enumerate(programs):
        g = shape(r, 1 + i % 3, i % 4 != 3)
        g.program = instructions(r, op)
        names.append(f"op{i}"), glyphs.__setitem__(f"op{i}", g)
    for i in range(12):  # made of others: moved, scaled, turned, by points
        pen = TTGlyphPen(glyphs)
        a, b = r.sample(names[:40] if len(names) > 40 else names, 1)[0], names[0]
        pen.addComponent(a, (1, 0, 0, 1, r.randrange(-50, 50), 20))
        pen.addComponent(b, [(1, 0, 0, 1, 40, 3), (.5, 0, 0, .5, 100, 0), (.7, 0, 0, 1.2, 0, 0), (.6, .4, -.4, .6, 10, 10)][i % 4])
        g = pen.glyph()
        g.components[0].flags |= r.choice([0, 4, 0x200, 0x800, 0x1000])
        if i % 3 == 0:
            g.components[1].firstPt, g.components[1].secondPt = 1, 2
            del g.components[1].x, g.components[1].y
        if i % 5 == 1 and not plain:
            g.program = instructions(r, 0x10)
        names.append(f"made{i}"), glyphs.__setitem__(f"made{i}", g)
    names += ["space", "A", "H", "o", "x", "p", "g"]
    for n in names[-7:]:
        glyphs[n] = TTGlyphPen(None).glyph() if n == "space" else shape(r, 2)
    fb = FontBuilder(1000, isTTF=True)
    fb.setupGlyphOrder(names)
    fb.setupCharacterMap({32: "space", 65: "A", 72: "H", 111: "o", 120: "x", 112: "p", 103: "g", **{0x4E00 + i: n for i, n in enumerate(names[1:200])}})
    fb.setupGlyf(glyphs)
    fb.setupHorizontalMetrics({n: (600 + i % 7 * 10, 50) for i, n in enumerate(names)})
    fb.setupHorizontalHeader(ascent=800, descent=-200)
    fb.setupVerticalHeader(ascent=500, descent=-500), fb.setupVerticalMetrics({n: (1000, 60 + i % 9) for i, n in enumerate(names)})
    fb.setupNameTable({"familyName": "Test", "styleName": "Regular", "psName": "Test-Regular"})
    fb.setupOS2(sTypoAscender=800, usWinAscent=900, usWinDescent=200), fb.setupPost()
    f = fb.font
    f["head"].flags |= 0x1F
    f["maxp"].maxStackElements, f["maxp"].maxFunctionDefs, f["maxp"].maxInstructionDefs, f["maxp"].maxStorage, f["maxp"].maxTwilightPoints, f["maxp"].maxSizeOfInstructions = 200, 20, 5, 20, 20, 300
    f["maxp"].maxZones = 2
    f["fpgm"], f["prep"], f["cvt "] = newTable("fpgm"), newTable("prep"), newTable("cvt ")
    f["fpgm"].program = bytecode(*push(0), 0x2C, 0x20, 0x21, 0x2D, *push(1), 0x2C, *push(3), 0x60, 0x21, 0x2D, *push(2), 0x2C, 0x20, 0x21, 0x2D, *push(0xE5), 0x89, 0x21, 0x2D)
    f["prep"].program = bytecode(*push(511), 0x85, *push(4), 0x8D, *push(1, 1), 0x21, 0x21, *push(68), 0x1D, *push(3, 10), 0x44, *push(4, 100), 0x70, *push(9), 0x5E, *push(3), 0x5F, *push(2, 5), 0x42)
    f["cvt "].values = array("h", [0, 50, 100, 350, 600, 700, -200, 1000])
    return f


def cmaps(f):
    """Every format, in the raw: format 2 and 8 and 10 and 13 aren't made by any program at hand."""
    n = len(f.getGlyphOrder())
    out = [(1, 0, be("3H", 0, 262, 0) + bytes(i % 250 for i in range(256)))]
    keys = [0] * 256
    keys[0x81], keys[0x82] = 8, 16
    heads = be("4H", 0, 256, 0, 2 + 2 * 8 * 2) + be("HHhH", 0x40, 100, 5, 2 + 8 + 512 - 0) + be("HHhH", 0x40, 60, -3, 2 + 512 + 200)
    ids = be("256H", *(i % n for i in range(256))) + be("100H", *range(1, 101)) + be("60H", *range(1, 61))
    body = be("256H", *keys) + heads + ids
    out.append((3, 2, be("3H", 2, 6 + len(body), 0) + body))
    out.append((3, 0, None))
    segments = [(0x20, 0x7E, 3, 0), (0x100, 0x140, 0, 1), (0x200, 0x220, -500, 0), (0xF000, 0xF0FF, 0, 1), (0xFFFF, 0xFFFF, 1, 0)]
    k, array, offsets = len(segments), [], []
    for i, (a, b, d, by_array) in enumerate(segments):
        offsets.append(2 * (k - i + len(array)) if by_array else 0)
        array += [(c * 7) % n for c in range(b - a + 1)] if by_array else []
    body = be("4H", 2 * k, 8, 2, 2 * k - 8) + be(f"{k}H", *(s[1] for s in segments)) + be("H", 0) + be(f"{k}H", *(s[0] for s in segments)) + \
        be(f"{k}h", *(s[2] for s in segments)) + be(f"{k}H", *offsets) + be(f"{len(array)}H", *array)
    out[-1] = (3, 0, be("3H", 4, 6 + len(body), 0) + body)
    out.append((0, 1, be("5H", 6, 10 + 2 * 90, 0, 40, 90) + be("90H", *range(90))))
    groups = [(0x20, 0x7F, 1), (0x4E00, 0x4E60, 100), (0x1F600, 0x1F620, 50)]
    out.append((3, 10, be("HHIII", 12, 0, 16 + 12 * len(groups), 0, len(groups)) + b"".join(be("3I", *g) for g in groups)))
    out.append((0, 6, be("HHIII", 13, 0, 16 + 12 * len(groups), 0, len(groups)) + b"".join(be("3I", *g) for g in groups)))
    out.append((0, 4, be("HHIIII", 10, 0, 20 + 2 * 50, 0, 0x10000, 50) + be("50H", *range(50))))
    is32 = bytearray(8192)
    is32[1 >> 3] |= 0x80 >> 1
    out.append((0, 3, be("HHII", 8, 0, 16 + 8192 + 24, 0) + bytes(is32) + be("I", 2) + be("3I", 0x20, 0x7F, 1) + be("3I", 0x1F600, 0x1F620, 50)))
    default, other = be("I", 2) + b"\0\0\x20\x30" + b"\0\x4E\0\x05", be("I", 3) + b"\0\0A" + be("H", 5) + b"\0\0H" + be("H", 9) + b"\0\x4E\x10" + be("H", 11)
    records = b"\0\xFE\0" + be("II", 10 + 22, 10 + 22 + len(default)) + b"\x0E\x01\0" + be("II", 0, 10 + 22 + len(default))
    out.append((0, 5, be("HII", 14, 10 + len(records) + len(default) + len(other), 2) + records + default + other))
    out.sort(key=lambda t: t[:2])
    at, head, data = 4 + 8 * len(out), be("HH", 0, len(out)), b""
    for platform, encoding, t in out:
        head += be("HHI", platform, encoding, at + len(data))
        data += t
    return head + data


def bitmaps(f, r):
    """EBLC and EBDT: strikes with each index and image format, in depths of 1, 2, 4 and 8."""
    data, strikes = be("I", 0x20000), []
    for depth, ppem in ((1, 12), (2, 14), (4, 16), (8, 18)):
        subtables, first = [], 1
        for index, image in ((1, 1), (1, 2), (2, 5), (3, 6), (3, 7), (4, 1), (5, 5), (1, 8), (1, 9)):
            count, start, offsets = 6, len(data), []
            w, h = 5 + index, 7
            row, bits = (w * depth + 7) // 8, (w * depth * h + 7) // 8
            small, big = be("BBbbB", h, w, 1, 6, w + 1), be("BBbbBbbB", h, w, 1, 6, w + 1, -2, 1, h + 2)
            for k in range(count):
                offsets.append(len(data) - start)
                noise = lambda n: bytes(r.randrange(256) for _ in range(n))  # noqa: E731
                data += {1: small + noise(row * h), 2: small + noise(bits), 5: noise(bits), 6: big + noise(row * h), 7: big + noise(bits),
                         8: small + b"\0" + be("H", 2) + be("HbbHbb", 1, 0, 0, 2, 2, 1), 9: big + be("H", 1) + be("Hbb", 3, 1, -1)}[image]
            offsets.append(len(data) - start)
            size = offsets[1]
            head = be("HHI", index, image, start)
            sub = {1: be("7I", *offsets), 2: be("I", size) + big, 3: be("7H", *offsets) + b"\0\0", 4: be("I", count) + b"".join(be("HH", first + k, offsets[k]) for k in range(7)),
                   5: be("I", size) + big + be("I", count) + be("6H", *range(first, first + 6))}[index]
            subtables.append((first, first + count - 1, head + sub))
            first += count
        strikes.append((depth, ppem, subtables, first - 1))
    records, arrays, base = b"", b"", 8 + 48 * len(strikes)
    for depth, ppem, subtables, last in strikes:
        at, table, bodies = base + len(arrays), b"", b""
        for a, b, body in subtables:
            table += be("HHI", a, b, 8 * len(subtables) + len(bodies))
            bodies += body
        line = be("bbBbbbbbbbbb", 10, -3, 9, 1, 0, 0, 0, 0, 9, -2, 0, 0)
        records += be("IIII", at, len(table + bodies), len(subtables), 0) + line + line + be("HHBBBb", 1, last, ppem, ppem, depth, 1)
        arrays += table + bodies
    return be("II", 0x20000, len(strikes)) + records + arrays, data


def raw(tag, data):
    from fontTools.ttLib.tables.DefaultTable import DefaultTable
    t = DefaultTable(tag)
    t.data = data
    return t


def save(f):
    out = io.BytesIO()
    f.save(out)
    return out.getvalue()


def replace_tables(data, changes):
    """An sfnt with some of its tables given as bytes."""
    n = struct.unpack(">H", data[4:6])[0]
    tables = {}
    for i in range(n):
        tag, _, at, size = struct.unpack(">4sIII", data[12 + 16 * i:28 + 16 * i])
        tables[tag] = data[at:at + size]
    tables.update(changes)
    tables = {t: d for t, d in sorted(tables.items()) if d is not None}
    n, out, body = len(tables), b"", b""
    at = 12 + 16 * n
    for t, d in tables.items():
        out += t + be("III", sum(struct.unpack(f">{(len(d) + 3) // 4}I", d + bytes(-len(d) % 4))) & 0xFFFFFFFF, at + len(body), len(d))
        body += d + bytes(-len(d) % 4)
    k = n.bit_length() - 1
    return data[:4] + be("4H", n, 16 << k, k, 16 * n - (16 << k)) + out + body


def variations(r):
    f = truetype(r, plain=True)
    from fontTools.ttLib.tables._f_v_a_r import Axis, NamedInstance
    from fontTools.ttLib.tables.TupleVariation import TupleVariation
    f["fvar"], f["gvar"], f["avar"], f["cvar"] = newTable("fvar"), newTable("gvar"), newTable("avar"), newTable("cvar")
    for tag, low, usual, high in (("wght", 100, 400, 900), ("wdth", 50, 100, 200)):
        a = Axis()
        a.axisTag, a.minValue, a.defaultValue, a.maxValue, a.axisNameID = tag, low, usual, high, 1
        f["fvar"].axes.append(a)
    i = NamedInstance()
    i.subfamilyNameID, i.coordinates = 2, {"wght": 900, "wdth": 100}
    f["fvar"].instances.append(i)
    f["avar"].segments = {"wght": {-1: -1, 0: 0, .5: .3, 1: 1}, "wdth": {-1: -1, 0: 0, 1: 1}}
    f["gvar"].version, f["gvar"].reserved, f["gvar"].variations = 1, 0, {}
    for n in f.getGlyphOrder():
        g = f["glyf"][n]
        points = (len(g.components) if g.isComposite() else len(getattr(g, "coordinates", []))) + 4
        change = lambda every: [(r.randrange(-400, 400), r.randrange(-90, 90)) if every or r.random() < .6 else None for _ in range(points)]  # noqa: E731
        f["gvar"].variations[n] = [TupleVariation({"wght": (0, 1, 1)}, change(True)), TupleVariation({"wght": (-1, -1, 0)}, change(False)),
                                   TupleVariation({"wght": (.2, .5, 1), "wdth": (0, 1, 1)}, change(False)), TupleVariation({"wdth": (0, 1, 1)}, change(True))]
    f["cvar"].version, f["cvar"].variations = 1, []
    f["cvar"].majorVersion, f["cvar"].minorVersion = 1, 0
    f["cvar"].variations = [TupleVariation({"wght": (0, 1, 1)}, [5, None, 9, -4, None, None, 7, 200]), TupleVariation({"wdth": (0, 1, 1)}, [1, 2, 3, 4, 5, 6, 7, 8])]
    return f


# ---- CFF -----------------------------------------------------------------------------------------------------------------
def operators(r, i):
    """A charstring: hints, each way of drawing, flexes, arithmetic, subroutines, by turns."""
    v = lambda n, m=90: [r.randrange(-m, m) for _ in range(n)]  # noqa: E731
    p = [r.randrange(200)] if i % 3 == 0 else []
    if i % 2:
        p += [10, 40, 200, 30, 100, 50, "hstemhm", 20, 60, 300, 70]
        p += ["vstemhm"] if i % 4 == 1 else []
        p += ["cntrmask", bytes([0xA0])] if i % 8 == 3 else []
        p += ["hintmask", bytes([0xF0 if i % 4 == 1 else 0xD0])]
    else:
        p += [-20, 20, 500, 21, "hstem", 100, 80, 250, 60, "vstem"]
    p += {0: [100, 50, "rmoveto"], 1: [100, "hmoveto"], 2: [60, "vmoveto"]}[r.randrange(3)]
    math = [[7, "abs"], [3, 4, "add"], [9, 4, "sub"], [9, 3, "div"], [5, "neg"], [3, 4, "mul"], [81, "sqrt"], [6, "dup", "drop"], [3, 4, "exch", "drop"], [5, 6, 7, 1, "index", "drop", "drop", "drop"],
            [1, 2, 3, 3, 1, "roll", "drop", "drop"], [8, 2, "put", 2, "get"], [1, 2, 3, 4, "ifelse"], [1, 0, "and"], [1, 0, "or"], [0, "not"], [4, 4, "eq"], ["random"]]
    draw = [lambda: v(2) + ["rlineto"], lambda: v(6) + ["rlineto"], lambda: v(3) + ["hlineto"], lambda: v(4) + ["vlineto"], lambda: v(6) + ["rrcurveto"], lambda: v(12) + ["rrcurveto"],
            lambda: v(8) + ["rcurveline"], lambda: v(8) + ["rlinecurve"], lambda: v(4) + ["hhcurveto"], lambda: v(5) + ["hhcurveto"], lambda: v(4) + ["vvcurveto"], lambda: v(9) + ["vvcurveto"],
            lambda: v(4) + ["hvcurveto"], lambda: v(5) + ["hvcurveto"], lambda: v(8) + ["hvcurveto"], lambda: v(9) + ["vhcurveto"], lambda: v(4) + ["vhcurveto"], lambda: v(13) + ["vhcurveto"],
            lambda: v(12) + [50, "flex"], lambda: v(7) + ["hflex"], lambda: v(9) + ["hflex1"], lambda: v(11) + ["flex1"], lambda: [r.randrange(-107, -102), "callsubr"], lambda: [r.randrange(-107, -103), "callgsubr"]]
    for k in range(9):
        p += draw[(i * 5 + k * 7) % len(draw)]()
        if k % 3 == 1:
            m = r.choice(math)
            p += (m if m[-1] == "drop" else [*m, "hmoveto"])
        if k == 5 and i % 2:
            p += ["hintmask", bytes([r.choice([0x50, 0xA0, 0xF0])])]
        if k == 4:
            p += [r.randrange(-60, 60), r.randrange(-60, 60), "rmoveto"]
    return p + ["endchar"]


def cff(r, count=90):
    names = [".notdef", "space", "A", "H", "o", "x", "grave", "Agrave"] + [f"g{i}" for i in range(count)]
    chars = {n: T2CharString(program=operators(r, i)) for i, n in enumerate(names)}
    chars["space"] = T2CharString(program=[300, "endchar"])
    chars["Agrave"] = T2CharString(program=[50, 200, 65, 193, "endchar"])  # two others by their places in the standard encoding
    fb = FontBuilder(1000, isTTF=False)
    fb.setupGlyphOrder(names)
    fb.setupCharacterMap({32: "space", 65: "A", 72: "H", 111: "o", 120: "x", 0xC0: "Agrave", **{0x100 + i: f"g{i}" for i in range(count)}})
    fb.setupCFF("Test-CFF", {"FullName": "Test CFF", "Notice": "made for a test", "FontBBox": [-100, -200, 900, 800], "ItalicAngle": -10},
                chars, {"BlueValues": [-15, 0, 500, 515, 700, 715], "OtherBlues": [-215, -200], "FamilyBlues": [-14, 0, 700, 714], "BlueScale": .05, "BlueShift": 6, "BlueFuzz": 1, "StdHW": 40, "StdVW": 80,
                        "StemSnapH": [30, 40, 50], "StemSnapV": [70, 80], "ForceBold": 1, "LanguageGroup": 0, "defaultWidthX": 500, "nominalWidthX": 400})
    top = fb.font["CFF "].cff.topDictIndex[0]
    from fontTools.cffLib import GlobalSubrsIndex, SubrsIndex
    subrs, everyone = SubrsIndex(), fb.font["CFF "].cff.GlobalSubrs
    assert isinstance(everyone, GlobalSubrsIndex)
    for i in range(6):
        subrs.append(T2CharString(program=[10 + i, 20, "rlineto", *([-107 + 3, "callgsubr"] if i == 5 else []), "return"]))
        everyone.append(T2CharString(program=[5, 6, 7, 8, 9, 10 + i, "rrcurveto", "return"]))
    top.Private.Subrs = subrs
    fb.setupHorizontalMetrics({n: (600, 0) for n in names}), fb.setupHorizontalHeader(ascent=800, descent=-200)
    fb.setupNameTable({"familyName": "Test", "styleName": "Regular"}), fb.setupOS2(), fb.setupPost(keepGlyphNames=False)
    return fb.font


def index(items, size=2):
    if not items:
        return be("H", 0)
    out, at = be("HB", len(items), size), 1
    for d in [b"", *items]:
        at += len(d)
        out += be("I", at)[4 - size:]
    return out + b"".join(items)


def number(v):
    return b"\x1D" + be("i", v)


def cff_cid(r, count=40):
    """CID-keyed CFF: no program at hand makes one from nothing."""
    strings = [b"Adobe", b"Identity"]
    chars = []
    for i in range(count):
        c = T2CharString(program=[x for x in operators(r, i * 2) if x not in ("callsubr", "callgsubr")] if i else [300, "endchar"])
        c.compile()
        chars.append(c.bytecode)
    dicts = [number(0) + number(1000) + b"\x14" + number(500) + number(-15) + number(15) + b"\x06" + number(50) + b"\x0A" + number(80) + b"\x0B" for _ in range(3)]
    subrs = index([b"\x8B\x8B\x05\x0B"] * 4)
    header, name, extra, gsubrs = b"\x01\0\x04\x02", index([b"Test-CID"]), index(strings), index([b"\x8C\x8C\x05\x0B"] * 4)
    size = lambda at: number(391) + number(392) + number(0) + b"\x0C\x1E" + number(count) + b"\x0C\x22" + number(at[0]) + b"\x0F" + number(at[1]) + b"\x11" + number(at[2]) + b"\x0C\x24" + number(at[3]) + b"\x0C\x25" \
        + number(-100) + number(-200) + number(900) + number(800) + b"\x05"  # noqa: E731
    base = len(header + name + index([size([0] * 4)]) + extra + gsubrs)
    charset = b"\x02" + be("HH", 1, count - 2)
    select = b"\x03" + be("H", 3) + be("HB", 0, 0) + be("HB", 10, 1) + be("HB", 25, 2) + be("H", count)
    body = index(chars, 4)
    at = [base, 0, 0, 0]
    at[3] = at[0] + len(charset)
    at[1] = at[3] + len(select)
    private_at = at[1] + len(body)
    privates, fonts = b"", []
    for d in dicts:
        own = d + number(len(d) + 6) + b"\x13"
        fonts.append(number(len(own)) + number(private_at + len(privates)) + b"\x12" + b"\x1E\x0A\x00\x1F" + b"".join([b"\x8B"] * 2) + b"\x1E\x0A\x00\x1F" + b"\x8B\x8B" + b"\x0C\x07")
        privates += own + subrs
    at[2] = private_at + len(privates)
    return header + name + index([size(at)]) + extra + gsubrs + charset + select + body + privates + index(fonts)


# ---- PostScript ----------------------------------------------------------------------------------------------------------
def pfb_parts(data):
    parts, at = [], 0
    while data[at] == 0x80 and data[at + 1] != 3:
        size = struct.unpack("<I", data[at + 2:at + 6])[0]
        parts.append((data[at + 1], data[at + 6:at + 6 + size]))
        at += 6 + size
    return parts


def pfa(data):
    return b"".join(d if kind == 1 else b"\n".join(d.hex().encode()[i:i + 64] for i in range(0, 2 * len(d), 64)) + b"\n" for kind, d in pfb_parts(data))


def type42(ttf):
    f = TTFont(io.BytesIO(ttf))
    ttf += bytes(-len(ttf) % 4)
    order = f.getGlyphOrder()[:60]
    text = [b"%!PS-TrueTypeFont-1.0-1.0", b"11 dict begin", b"/FontName /Test42 def", b"/FontType 42 def", b"/PaintType 0 def", b"/FontMatrix [1 0 0 1 0 0] def", b"/FontBBox [-0.1 -0.2 1 1] def",
            b"/FontInfo 6 dict dup begin /FullName (Test) def /FamilyName (Test) def /Weight (Bold) def /ItalicAngle -5 def /isFixedPitch false def /version (1.0) def end def",
            b"/Encoding 256 array", b"0 1 255 {1 index exch /.notdef put} for"]
    text += [f"dup {40 + i} /{n} put".encode() for i, n in enumerate(order[1:40])] + [b"readonly def", b"/sfnts ["]
    for i in range(0, len(ttf), 4000):
        part = ttf[i:i + 4000]
        text += [b"<", *(part[k:k + 32].hex().encode() for k in range(0, len(part), 32)), b"00>"]
    text += [b"] def", f"/CharStrings {len(order)} dict dup begin".encode()] + [f"/{n} {i} def".encode() for i, n in enumerate(order)] + [b"end readonly def", b"FontName currentdict end definefont pop", b""]
    return b"\n".join(text)


def encrypt(data, key):
    out = bytearray()
    for b in data:
        c = b ^ key >> 8
        key = (c + key) * 52845 + 22719 & 0xFFFF
        out.append(c)
    return bytes(out)


def type1_number(v):
    return bytes([v + 139]) if -107 <= v <= 107 else b"\xFF" + be("i", v)


def type1(r, designs=4, count=60):
    """A Type 1 font with every operator and, with four designs over two axes, everything a multiple-master font has."""
    ops = {"hsbw": 13, "hstem": 1, "vstem": 3, "vmoveto": 4, "rlineto": 5, "hlineto": 6, "vlineto": 7, "rrcurveto": 8, "closepath": 9, "callsubr": 10, "return": 11, "endchar": 14, "rmoveto": 21, "hmoveto": 22,
           "vhcurveto": 30, "hvcurveto": 31, "dotsection": (12, 0), "vstem3": (12, 1), "hstem3": (12, 2), "seac": (12, 6), "sbw": (12, 7), "div": (12, 12), "callothersubr": (12, 16), "pop": (12, 17), "setcurrentpoint": (12, 33)}
    code = lambda p: encrypt(bytes(4) + b"".join((bytes(ops[x]) if isinstance(ops[x], tuple) else bytes([ops[x]])) if isinstance(x, str) else type1_number(x) for x in p), 4330)  # noqa: E731
    subrs = [[3, 0, "callothersubr", "pop", "pop", "setcurrentpoint", "return"], [0, 1, "callothersubr", "return"], [0, 2, "callothersubr", "return"], ["return"], [1, 3, "callothersubr", "pop", "callsubr", "return"],
             [30, 40, "rlineto", "return"], [0, 30, "hstem", 100, 40, "vstem", "return"], [10, 20, "hstem", "return"]]
    flex = [1, "callsubr"] + [x for d in ((20, 5), (10, 0), (10, 3), (10, 0), (10, 0), (10, -3), (20, -5)) for x in (*d, "rmoveto", 2, "callsubr")] + [50, 300, 300, 0, "callsubr"]
    blend = lambda k, other: [v for v in [r.randrange(-60, 60) for _ in range(k * designs)]] + [k * designs, other, "callothersubr"] + ["pop"] * k  # noqa: E731
    math = [[7, 9, 2, 20, "callothersubr", "pop"], [9, 4, 2, 21, "callothersubr", "pop"], [3, 4, 2, 22, "callothersubr", "pop"], [90, 4, 2, 23, "callothersubr", "pop"], [33, 2, 2, 24, "callothersubr", 2, 1, 25, "callothersubr", "pop"],
            [1, 2, 3, 4, 4, 27, "callothersubr", "pop"], [0, 28, "callothersubr", "pop"], [5000, 7, "div"]]
    names, chars = [".notdef", "space", "A", "acute", "Aacute"] + [f"g{i}" for i in range(count)], {}
    for i, n in enumerate(names):
        v = lambda k: [r.randrange(-90, 90) for _ in range(k)]  # noqa: E731, B023
        p = [30, 600, "hsbw"] if i % 5 else [30, 5, 600, 0, "sbw"]
        if n == "Aacute":
            p += [10, 100, 150, 65, 194, "seac"]
        elif n == "space":
            p += ["endchar"]
        else:
            p += [0, 30, "hstem", 600, 40, "hstem", 80, 60, "vstem"] if i % 2 else [0, 20, 200, 20, 400, 20, "hstem3", 60, 30, 160, 30, 260, 30, "vstem3"]
            p += [100, 50, "rmoveto"] if i % 3 else [100, "hmoveto", 20, "vmoveto"]
            for k in range(4):
                p += [v(2) + ["rlineto"], v(1) + ["hlineto"] + v(1) + ["vlineto"], v(6) + ["rrcurveto"], v(4) + ["vhcurveto"], v(4) + ["hvcurveto"], [5, "callsubr"], ["dotsection"]][(i + k * 3) % 7]
                p += [math[(i * 3 + k) % len(math)] + ["hlineto"]][0] if k % 2 else []
                if designs > 1 and k > 1:
                    p += [blend(1, 14) + ["vlineto"], blend(2, 15) + ["rlineto"], blend(3, 16) + [4, "vhcurveto"], blend(4, 17) + ["hvcurveto"], blend(6, 18) + ["rrcurveto"], [0, 1, 19, "callothersubr"]][(i + k) % 6]
            if i % 4 == 1:
                p += flex
            if i % 3 == 1:
                p += [6 + i % 2, 4, "callsubr"]
            if i % 6 == 2:
                p += [1, 2, 3, 4, 5, 6, 6, 13 - i % 2, "callothersubr"]
            p += [*v(2), "rlineto", "closepath", *v(2), "rmoveto", *v(2), "rlineto", *v(6), "rrcurveto", "closepath", "endchar"]
        chars[n] = code(p)
    each = lambda *vs: "[" + " ".join("[" + " ".join(str(x + d * 3) for d in range(designs)) + "]" for x in vs) + "]"  # noqa: E731
    text = f"""%!PS-AdobeFont-1.0: TestMM 001.000
%%CreationDate: made for a test
14 dict begin
/FontInfo 14 dict dup begin
/version (001.000) readonly def /Notice (made for a \\(test\\) \\101) readonly def /FullName (Test MM) readonly def /FamilyName (Test) readonly def /Weight (Bold) readonly def
/ItalicAngle -5 def /isFixedPitch true def /UnderlinePosition -100 def /UnderlineThickness 50 def /FSType 8 def
"""
    if designs > 1:
        text += """/BlendDesignPositions [ [0 0] [1 0] [0 1] [1 1] ] def
/BlendDesignMap [[[200 0][500 0.4][900 1]][[300 0][700 1]]] def
/BlendAxisTypes [/Weight /Width ] def
"""
    text += """end readonly def
/FontName /TestMM def /PaintType 0 def /FontType 1 def /FontMatrix [0.001 0 0.0001 0.001 0 0] readonly def /UniqueID 5000 def /StrokeWidth 5 def
/Encoding 256 array
0 1 255 {1 index exch /.notdef put} for
dup 32 /space put
dup 8#101 /A put
dup 16#C1 /Aacute put
""" + "".join(f"dup {97 + i % 100} /g{i} put\n" for i in range(24)) + "readonly def\n/FontBBox {-100 -250 1000 900} readonly def\n"
    if designs > 1:
        text += f"""/WeightVector [0.1 0.2 0.3 0.4 ] def /DesignVector [400 500] def /$Blend {{0.1 mul exch 0.45 mul add add}} bind def
/Blend 3 dict dup begin /FontInfo 14 dict dup begin /UnderlinePosition {each(-100)[1:-1]} def /ItalicAngle {each(-5)[1:-1]} def end def
/FontBBox {{{{-100 -110 -120 -130}} {{-250 -250 -250 -250}} {{1000 1010 1020 1030}} {{900 900 900 900}}}} def
/Private 14 dict dup begin /BlueValues {each(-15, 0, 700, 715)} def /OtherBlues {each(-215, -200)} def /StdHW {each(30)} def /StdVW {each(70)} def /StemSnapH {each(30, 50)} def /StemSnapV {each(70, 90)} def
/BlueScale {each(0)[1:-1]} def /BlueShift {each(7)[1:-1]} def /BlueFuzz {each(1)[1:-1]} def /ForceBold [false false true true] def end def end def
"""
    text += "currentdict end\ncurrentfile eexec\n"
    private = b"""dup /Private 20 dict dup begin
/RD{string currentfile exch readstring pop}executeonly def /ND{noaccess def}executeonly def /NP{noaccess put}executeonly def
/BlueValues [-15 0 500 515 700 715] def /OtherBlues [-215 -200] def /FamilyBlues [-14 0 700 714] def /FamilyOtherBlues [-214 -200] def /BlueScale 0.04379 def /BlueShift 7 def /BlueFuzz 1 def
/StdHW [30] def /StdVW [70] def /StemSnapH [30 50] def /StemSnapV [70 90] def /ForceBold true def /LanguageGroup 0 def /ExpansionFactor 0.06 def /RndStemUp false def /password 5839 def /MinFeature{16 16} def /lenIV 4 def
/lenBuildCharArray 10 def /BuildCharArray [0 0 0 0 0 0 0 0 0 0] def /NDV 3 def /CDV 3 def /UniqueID 5000 def
/Subrs """ + str(len(subrs)).encode() + b" array\n"
    for i, x in enumerate(map(code, subrs)):
        private += f"dup {i} {len(x)} RD ".encode() + x + b" NP\n"
    private += b"ND\n2 index /CharStrings " + str(len(chars)).encode() + b" dict dup begin\n"
    for n, x in chars.items():
        private += f"/{n} {len(x)} RD ".encode() + x + b" ND\n"
    private += b"end\nend\nreadonly put\nnoaccess put\ndup/FontName get exch definefont pop\nmark currentfile closefile\n"
    part = lambda kind, d: b"\x80" + bytes([kind]) + le("I", len(d)) + d  # noqa: E731
    return part(1, text.encode()) + part(2, encrypt(b"abcd" + private, 55665)) + part(1, b"0" * 64 + b"\ncleartomark\n") + b"\x80\x03"


def afm(names):
    pairs = [f"KPX {names[i % len(names)]} {names[i * 7 % len(names)]} {-10 - i}" for i in range(1, 40)]
    return "\n".join(["StartFontMetrics 4.1", "Comment made for a test", "FontName TestMM", "FontBBox -100 -250 1000 900", "Ascender 750", "Descender -210.5", "IsFixedPitch false", "StartCharMetrics 2",
                      "C 32 ; WX 300 ; N space ; B 0 0 0 0 ;", "C 65 ; WX 600 ; N A ; B 10 0 590 700 ; L acute Aacute ;", "EndCharMetrics", "StartKernData", "StartTrackKern 3", "TrackKern -1 6 -.2 72 -2.5",
                      "TrackKern -2 6 -.5 72 -4", "TrackKern -3 6 -1 72 -6", "EndTrackKern", f"StartKernPairs {len(pairs) + 1}", *pairs, "KP g1 g2 5 6", "EndKernPairs", "EndKernData", "EndFontMetrics", ""]).encode()


def pfm(pairs=30):
    """The Windows metrics of a Type 1 font, of which only the kerning is read."""
    kern = le("H", pairs) + b"".join(le("BBh", 65 + i % 26, 97 + i % 20, -10 - i) for i in range(pairs))
    head = bytearray(le("HI", 0x100, 0) + bytes(0x75 - 6) + le("H", 30))
    extra = bytearray(30)
    extra[14:18] = le("I", 0x93 + 0)
    body = bytes(head).ljust(0x75, b"\0")[:0x75] + bytes(extra)
    at = len(body)
    body = bytearray(body + kern)
    body[0x75:0x77] = le("H", 30)
    body[0x83:0x87] = le("I", at)
    body[2:6] = le("I", len(body))
    return bytes(body)


def cid_type1(r, count=30):
    """A CID font for PostScript: text, then a map from CIDs to charstrings, subroutines and charstrings in binary.
    In upper case as text: 2.5.0 takes `a` to `f` for 0 to 5."""
    def glyph(i):
        ops = {"hsbw": b"\x0D", "hstem": b"\x01", "vstem": b"\x03", "rmoveto": b"\x15", "rlineto": b"\x05", "hlineto": b"\x06", "vlineto": b"\x07", "rrcurveto": b"\x08", "closepath": b"\x09", "endchar": b"\x0E",
               "callsubr": b"\x0A", "vhcurveto": b"\x1E", "hvcurveto": b"\x1F", "hstem3": b"\x0C\x02", "vstem3": b"\x0C\x01", "dotsection": b"\x0C\x00", "div": b"\x0C\x0C", "setcurrentpoint": b"\x0C\x21", "sbw": b"\x0C\x07"}
        p = [20, 600, "hsbw"] if i % 4 else [20, 0, 600, 0, "sbw"]
        p += [0, 40, "hstem", 100, 60, "vstem"] if i % 3 else [0, 20, 100, 20, 200, 20, "hstem3", 0, 30, 90, 30, 180, 30, "vstem3"]
        p += [50, 60, "rmoveto", 200 + i, "hlineto", r.randrange(300), "vlineto", -50, 60, "rlineto", *(r.randrange(-90, 90) for _ in range(6)), "rrcurveto", 30, 40, 50, 60, "vhcurveto", 30, 40, 50, 60, "hvcurveto",
              "dotsection", 90, 3, "div", 10, "rlineto", i % 3 + 4, "callsubr", "closepath", "endchar"]
        return encrypt(bytes(4) + b"".join(ops[x] if isinstance(x, str) else type1_number(x) for x in p), 4330)
    subrs = [encrypt(bytes(4) + b, 4330) for b in (b"\x8E\x8B\x0C\x10\x0C\x11\x0C\x11\x0C\x21\x0B", b"\x8B\x8C\x0C\x10\x0B", b"\x8B\x8D\x0C\x10\x0B", b"\x0B",
                                                   type1_number(5) + type1_number(9) + b"\x05\x0B", type1_number(-5) + b"\x06\x0B", type1_number(7) + b"\x07\x0B")]
    glyphs = [glyph(i) for i in range(count)]
    subr_at = 4 * (count + 1)
    data_at = subr_at + 3 * (len(subrs) + 1)
    table, offsets, body = b"", b"", b""
    for s in subrs:
        offsets += be("I", data_at + len(body))[1:]
        body += s
    offsets += be("I", data_at + len(body))[1:]
    for i, g in enumerate(glyphs):
        table += bytes([i % 2]) + be("I", data_at + len(body))[1:]
        body += g
    table += b"\0" + be("I", data_at + len(body))[1:]
    binary = table + offsets + body
    private = f"""/Private 14 dict dup begin /MinFeature {{16 16}} def /password 5839 def /BlueValues [-15 0 700 715] def /OtherBlues [-215 -200] def /BlueScale 0.04 def /BlueShift 7 def /BlueFuzz 1 def
/StdHW [40] def /StdVW [80] def /StemSnapH [30 40] def /StemSnapV [70 80] def /ForceBold false def /LanguageGroup 1 def /lenIV 4 def /SubrMapOffset {subr_at} def /SDBytes 3 def /SubrCount {len(subrs)} def end def"""
    text = f"""%!PS-Adobe-3.0 Resource-CIDFont
%%BeginResource: CIDFont (TestCID)
/CIDInit /ProcSet findresource begin
20 dict begin
/CIDFontName /TestCID def
/CIDFontVersion 1 def
/CIDFontType 0 def
/CIDSystemInfo 3 dict dup begin /Registry (Adobe) def /Ordering (Japan1) def /Supplement 1 def end def
/FontBBox [-100 -200 1000 900] def
/UIDBase 5 def /XUID [1 2] def
/FontInfo 5 dict dup begin /FullName (Test CID) def /FamilyName (Test) def /Weight (Regular) def /ItalicAngle 0 def /UnderlinePosition -100 def end def
/CIDMapOffset 0 def /FDBytes 1 def /GDBytes 3 def /CIDCount {count} def
/FDArray 2 array
dup 0 %ADOBeginFontDict
14 dict begin /FontName /TestCID-A def /FontType 1 def /FontMatrix [0.001 0 0 0.001 0 0] def /PaintType 0 def
%ADOBeginPrivateDict
{private}
currentdict end put
dup 1 %ADOBeginFontDict
14 dict begin /FontName /TestCID-B def /FontType 1 def /FontMatrix [0.0008 0 0.0002 0.001 0 0] def /PaintType 0 def
%ADOBeginPrivateDict
{private}
currentdict end put
def
""".encode()
    return text + f"(Binary) {len(binary)} StartData ".encode() + binary + b"%%EndData\n%%EndResource\n%%EOF\n", \
        text + f"(Hex) {len(binary)} StartData ".encode() + b"\n".join(binary.hex().upper().encode()[i:i + 70] for i in range(0, 2 * len(binary), 70)) + b">\n%%EndData\n%%EOF\n"


# ---- bitmap fonts --------------------------------------------------------------------------------------------------------
def bdf(r, depth=1):
    size = f"SIZE 12 75 75{' ' + str(depth) if depth > 1 else ''}"
    lines = ["STARTFONT 2.1", "COMMENT made for a test", "FONT -Test-Fixed-Medium-R-Normal--13-120-75-75-C-80-ISO10646-1", size, "FONTBOUNDINGBOX 9 13 0 -3", "STARTPROPERTIES 14",
             'FOUNDRY "Test"', 'FAMILY_NAME "Fixed"', 'WEIGHT_NAME "Bold"', 'SLANT "I"', 'SETWIDTH_NAME "Normal"', 'ADD_STYLE_NAME "Sans"', "PIXEL_SIZE 13", "POINT_SIZE 120", "RESOLUTION_X 75", "RESOLUTION_Y 75",
             'CHARSET_REGISTRY "ISO10646"', 'CHARSET_ENCODING "1"', "FONT_ASCENT 10", "FONT_DESCENT 3", "ENDPROPERTIES", "CHARS 40"]
    for i in range(40):
        w, h = 5 + i % 5, 6 + i % 7
        row = (w * depth + 7) // 8
        lines += [f"STARTCHAR c{i}", f"ENCODING {-1 if i == 38 else 32 + (i * 7) % 40}", "SWIDTH 600 0", f"DWIDTH {w + 1} 0", f"BBX {w} {h} {i % 3} {-(i % 4)}", "BITMAP"]
        lines += [bytes(r.randrange(256) for _ in range(row)).hex().upper() for _ in range(h)] + ["ENDCHAR"]
    return "\n".join(lines + ["ENDFONT", ""]).encode()


def pcf(r, big=True, compressed=True):
    n, pad = 60, 2
    end = be if big else le
    fmt = pad | (4 | 8 if big else 0)
    names = ["FONT", "FOUNDRY", "FAMILY_NAME", "WEIGHT_NAME", "SLANT", "SETWIDTH_NAME", "ADD_STYLE_NAME", "PIXEL_SIZE", "POINT_SIZE", "RESOLUTION_X", "RESOLUTION_Y", "AVERAGE_WIDTH", "CHARSET_REGISTRY", "CHARSET_ENCODING"]
    values = ["-Test-Fixed-", "Test", "Fixed", "Bold", "O", "Narrow", "", 13, 120, 75, 75, 80, "ISO8859", "1"]
    pool, records = b"", b""
    for k, v in zip(names, values):
        at = len(pool)
        pool += k.encode() + b"\0"
        if isinstance(v, str):
            records += end("IBI", at, 1, len(pool))
            pool += v.encode() + b"\0"
        else:
            records += end("IBI", at, 0, v)
    properties = le("I", fmt) + end("I", len(names)) + records + bytes(-len(names) & 3) + end("I", len(pool)) + pool
    metrics = [(r.randrange(0, 2), 5 + r.randrange(6), 9, 6 + r.randrange(5), r.randrange(0, 3)) for _ in range(n)]
    if compressed:
        table = le("I", fmt | 0x100) + end("H", n) + b"".join(bytes(v + 0x80 for v in m) for m in metrics)
    else:
        table = le("I", fmt) + end("I", n) + b"".join(end("5hH", *m, 0) for m in metrics)
    rows, offsets = b"", []
    for left, right, _, up, down in metrics:
        offsets.append(len(rows))
        w = ((right - left + 7) // 8 + 3) // 4 * 4
        rows += bytes(r.randrange(256) for _ in range(w * (up + down)))
    images = le("I", fmt) + end("I", n) + end(f"{n}I", *offsets) + end("4I", *[len(rows)] * 4) + rows
    encodings = le("I", fmt) + end("5H", 32, 126, 0, 0, 40) + end("95H", *(i if i < n else 0xFFFF for i in range(95)))
    accelerators = le("I", fmt | 0x100) + bytes([0, 0, 0, 1, 0, 0, 0, 0]) + end("3i", 10, 3, 1) + end("5hH", 0, 5, 9, 6, 0, 0) + end("5hH", 1, 11, 9, 11, 3, 0) * 3
    widths = le("I", fmt) + end("I", n) + end(f"{n}I", *[600] * n)
    pool = b"".join(f"c{i}".encode() + b"\0" for i in range(n))
    names = le("I", fmt) + end("I", n) + end(f"{n}I", *(sum(len(f"c{k}") + 1 for k in range(i)) for i in range(n))) + end("I", len(pool)) + pool
    tables = [(1, properties, fmt), (2, accelerators, fmt | 0x100), (4, table, fmt | (0x100 if compressed else 0)), (8, images, fmt), (32, encodings, fmt), (64, widths, fmt), (128, names, fmt), (256, accelerators, fmt | 0x100)]
    head, body, at = b"\1fcp" + le("I", len(tables)), b"", 8 + 16 * len(tables)
    for kind, data, f in tables:
        head += le("4I", kind, f, len(data), at + len(body))
        body += data + bytes(-len(data) & 3)
    return head + body


def compress(data, bits=12):
    """The Unix compress program's .Z."""
    table, code, width, out, word, have, written = {bytes([i]): i for i in range(256)}, 257, 9, bytearray(b"\x1F\x9D" + bytes([0x80 | bits])), 0, 0, 0
    def put(v):
        nonlocal word, have, written
        word |= v << have
        have += width
        written += 1
        while have >= 8:
            out.append(word & 255)
            word >>= 8
            have -= 8
    def align():
        nonlocal word, have, written
        while written % 8:
            put(0)
    w = b""
    for b in data:
        x = w + bytes([b])
        if x in table:
            w = x
            continue
        put(table[w])
        if code < 1 << bits:
            table[x] = code
            code += 1
            if code > 1 << width and width < bits:
                align()
                width += 1
                written = 0
        w = bytes([b])
    put(table[w])
    if have:
        out.append(word & 255)
    return bytes(out)


def windows(r, version=3):
    first, last, height = 32, 90, 12
    count = last - first + 2
    header = 148 if version == 3 else 118
    entry = 6 if version == 3 else 4
    widths = [6 + r.randrange(12) for _ in range(count)]
    at, table, rows = header + entry * (count + 0), b"", b""
    for w in widths:
        table += le("HI" if version == 3 else "HH", w, at + len(rows))
        rows += bytes(r.randrange(256) for _ in range((w + 7) // 8 * height))
    face = b"Test\0"
    size = at + len(rows) + len(face)
    head = le("HI", version << 8, size) + b"made for a test".ljust(60, b"\0") + le("7H", 0, 10, 96, 96, 9, 2, 1) + bytes([1, 0, 0]) + le("HB", 700, 0) + le("HH", 0, height) + bytes([0x31]) + \
        le("HH", 8, 17) + bytes([first, last, 5, 0]) + le("H", 4) + le("4I", 0, at + len(rows), 0, at) + b"\0"
    if version == 3:
        head += le("I4H", 0x11, 0, 0, 0, 0)[:12]
    return (head.ljust(header, b"\0")[:header] + table + rows + face)


def windows_program(fonts):
    """The fonts as resources of a 16-bit program, which is what a .fon is."""
    shift, start = 4, 0x400
    resources, data = le("H", shift) + le("HHI", 0x8008, len(fonts), 0), b""
    for i, f in enumerate(fonts):
        f = f.ljust((len(f) + 15) // 16 * 16, b"\0")
        resources += le("HHHHI", (start + len(data)) >> shift, len(f) >> shift, 0x1C30, 0x8001 + i, 0)
        data += f
    resources += le("H", 0)
    ne = b"NE" + bytes(0x22) + le("H", 0x40) + le("H", 0x40 + len(resources)) + bytes(0x40 - 0x28)
    return (b"MZ" + bytes(0x3A) + le("I", 0x80) + bytes(0x40) + ne + resources).ljust(start, b"\0") + data


# ---- Macintosh -----------------------------------------------------------------------------------------------------------
def resources(items):
    """A resource fork: {type: [data]}."""
    data, lists, types, at_types = b"", b"", b"", 2 + 8 * len(items)
    for kind, parts in items.items():
        types += kind + be("HH", len(parts) - 1, at_types + len(lists))
        for i, d in enumerate(parts):
            lists += be("HhI", 128 + i if kind != b"POST" else 501 + i, -1, len(data)) + bytes(4)
            data += be("I", len(d)) + d
    fork_map = bytes(16) + bytes(8) + be("HH", 28, 28 + 2 + len(types) + len(lists)) + be("H", len(items) - 1) + types + lists
    return be("4I", 256, 256 + len(data), len(data), len(fork_map)) + bytes(240) + data + be("4I", 256, 256 + len(data), len(data), len(fork_map)) + fork_map[16:]


def mac_binary(fork, name=b"Test"):
    head = bytearray(128)
    head[1], head[2:2 + len(name)] = len(name), name
    head[65:73] = b"FFILDMOV"
    head[83:87], head[87:91] = be("I", 0), be("I", len(fork))
    return bytes(head) + fork


def post_resources(pfb):
    out = []
    for kind, d in pfb_parts(pfb):
        out += [bytes([kind, 0]) + d[i:i + 2000] for i in range(0, len(d), 2000)]
    return out + [b"\5\0"]


def make(out):
    r = random.Random(7)
    given = {n: (GIVEN / n).read_bytes() for n in ("Vera.ttf", "VeraBI.ttf", "_a______.pfb", "DarkGardenMK.pfb", "sy______.pfb", "zd______.pfb", "com_____.pfb")}
    every = truetype(r)
    eblc, ebdt = bitmaps(every, r)
    sfnt = replace_tables(save(every), {b"cmap": cmaps(every), b"EBLC": eblc, b"EBDT": ebdt, b"kern": be("HH", 0, 1) + be("HHH4H", 0, 14 + 6 * 3, 1, 3, 12, 1, 6) + b"".join(be("HHh", a, b, -30) for a, b in ((1, 2), (3, 4), (5, 1)))})
    varied = variations(random.Random(8))
    drawn = cff(random.Random(9))
    drawn.recalcBBoxes = False
    otf = save(drawn)
    bare = TTFont(io.BytesIO(otf)).reader["CFF "]
    keyed = cff_cid(random.Random(10))
    small = truetype(random.Random(11), plain=True)
    small["post"].formatType = 2.0
    small["post"].extraNames, small["post"].mapping = [], {}
    small = save(small)
    collection = TTCollection()
    collection.fonts = [TTFont(io.BytesIO(small)), TTFont(io.BytesIO(small))]
    several = io.BytesIO()
    collection.save(several)
    cid_binary, cid_hex = cid_type1(random.Random(12))
    pcf_big = pcf(random.Random(13))
    fork = resources({b"sfnt": [small], b"FOND": [bytes(60)]})
    fonts = {
        "vera.ttf": given["Vera.ttf"], "vera_slanted.ttf": given["VeraBI.ttf"], "instructions.ttf": sfnt, "varied.ttf": save(varied), "collection.ttc": several.getvalue(), "small.ttf": small,
        "hinted.pfb": given["_a______.pfb"], "ornate.pfb": given["DarkGardenMK.pfb"], "symbol.pfb": given["sy______.pfb"], "dingbats.pfb": given["zd______.pfb"], "mono.pfa": pfa(given["com_____.pfb"]),
        "drawn.otf": otf, "drawn.cff": bare, "keyed.cff": keyed,
        "masters.pfb": type1(random.Random(21)), "test.pfb": type1(random.Random(22), 1), "test.t42": type42(small), "binary.cid": cid_binary, "hex.cid": cid_hex,
        "test.bdf": bdf(random.Random(14)), "gray.bdf": bdf(random.Random(15), 4), "big.pcf": pcf_big, "little.pcf": pcf(random.Random(16), False, False), "test.pcf.gz": gzip.compress(pcf_big, mtime=0),
        "stored.pcf.gz": gzip.compress(pcf_big, 0, mtime=0), "test.pcf.Z": compress(pcf_big), "test.fnt": windows(random.Random(17)), "old.fnt": windows(random.Random(18), 2),
        "test.fon": windows_program([windows(random.Random(19)), windows(random.Random(20), 2)]), "test.dfont": fork, "mac.bin": mac_binary(resources({b"POST": post_resources(given["_a______.pfb"])})),
    }
    # the last two are metrics, attached to the others
    fonts["test.afm"], fonts["test.pfm"] = afm(["A", "acute", "space", *(f"g{i}" for i in range(20))]), pfm()
    out.mkdir(parents=True, exist_ok=True)
    for name, data in fonts.items():
        (out / name).write_bytes(data)
    return [out / n for n in fonts]


if __name__ == "__main__":
    for p in make(Path(sys.argv[1])):
        print(p.name, p.stat().st_size)
