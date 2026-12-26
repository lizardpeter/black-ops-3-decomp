"""Table lookups in the sound system (src/sound/snd_globals.cpp)."""
from harness import SCRATCH

G_SND = 0x1433BFD80


def alias(init, key, found):
    return {"args": [key], "setup": lambda w: w.u32(G_SND + 4, init),
            "fakes": {"SND_BankAliasLookup": lambda mu: SCRATCH if found else 0}}


CASES = [{"symbol": "?SND_FindRowAlias@@YAPEBXI@Z", "ret": "int64", "observe": {"SND_BankAliasLookup": "i"},
          "inputs": [alias(init, key, found) for init in (0, 1, 256) for key in (0, 123, 0xFFFFFFFF) for found in (False, True)]}]


DRIVER, ROWS = SCRATCH, SCRATCH + 0x1000
DEFAULT = 0xC0FFEE
TABLES = {
    "Group": (0x08, 0x9C, 0x80), "Curve": (0x18, 0x84, 0x40), "Pan": (0x28, 0x60, 0x40),
    "Master": (0x58, 0x14C, 0x40), "Futz": (0x68, 0x84, 0x40),
}


def table(kind, ids, key):
    def setup(w):
        w.u64(G_SND + 0x28, DRIVER if ids is not None else 0)
        w.u32(G_SND + 0x44, DEFAULT)
        offset, stride, field = TABLES[kind]
        w.u32(DRIVER + offset, len(ids or ()))
        w.u64(DRIVER + offset + 8, ROWS)
        for i, value in enumerate(ids or ()):
            w.u32(ROWS + stride * i + field, value)
    return {"args": [key], "setup": setup}


def rows(kind, nullable=True):
    layouts = [(), (1,), (1, 0xFFFFFFFF, 7, 0), (1, DEFAULT, 1, 0xFFFFFFFF)]
    if nullable:
        layouts.append(None)
    return [table(kind, ids, key) for ids in layouts for key in (0, 1, 7, DEFAULT, 0xFFFFFFFF, 8)]


def pans(names):
    def setup(w):
        w.u64(G_SND + 0x28, DRIVER)
        w.u32(DRIVER + 0x28, len(names))
        w.u64(DRIVER + 0x30, ROWS)
        for i, name in enumerate(names):
            w.write(ROWS + i * 0x60, name + b"\0")
    return {"args": [], "setup": setup}


for kind in ("Group", "Curve", "Pan", "Master"):
    CASES.append({"symbol": f"?SND_FindRow{kind}@@YAPEAXI@Z", "ret": "int64", "inputs": rows(kind)})
for kind in ("Curve", "Master", "Futz"):
    suffix = "ById" if kind == "Curve" else ""
    CASES.append({"symbol": f"?SND_Get{kind}{suffix}@@YAPEAUSnd{kind}@@I@Z", "ret": "int64",
                  "inputs": rows(kind, kind != "Curve")})
CASES.extend([
    {"symbol": "?SND_FindRowDuckGroup@@YAPEAXI@Z", "ret": "int64", "inputs": [[0], [DEFAULT], [0xFFFFFFFF]]},
    {"symbol": "?sub_14265C8A0@@YAPEAUSndPan@@XZ", "ret": "int64", "inputs": [
        pans(names) for names in ((), (b"default",), (b"other", b"DEFAULT"), (b"default2", b"Default", b"default"),
                                  (b"", b"defaul"), (b"default2", b"other", b"deFAult"))]},
])
