"""Game type fallbacks, sorted global maps and unsorted map table queries."""
import struct

from harness import HEAP, SCRATCH
import syms
from test_com_stringtable import cell_hash
from test_com_structured_table import structured


COLUMNS = [b"name", b"index", b"id", b"label"]
PRIMARY = [(b"dm", 15, None, b"Solo"), (b"tdm", b"two", 12, 12), (b"hq", 3, 4, b"HQ")]
EXTRA = [(b"tdm", 2, 5, b"Team"), (b"DM", 9, 0, b"Single"), (b"ctf", 5, 17, b"Flag")]
TYPES = [b"dm\0", b"TDM\0", b"hq\0", b"CTF\0", b"missing\0", b"0123456789abcdef\0", b"\0"]


def game_types(first, second, count):
    def setup(w):
        a, b = SCRATCH, SCRATCH + 0x1000
        w.write(a, structured(COLUMNS, PRIMARY, base=a))
        w.write(b, structured(COLUMNS, EXTRA, base=b))
        w.u64(syms.va("s_gameTypesTable"), a if first else 0)
        w.u64(syms.va("s_extraGameTypesTable"), b if second else 0)
        info = syms.va("s_gameInfo")
        w.u32(info, count)
        for i, name in enumerate((b"dm", b"tdm", b"hq", b"DM")):
            w.write(info + 8 + 20 * i, struct.pack("<ii12s", 7, 49, name))
    return setup


def type_cases(args):
    return [{"args": a, "setup": game_types(first, second, count)}
            for a in args for first in (False, True) for second in (False, True) for count in (0, 2, 4)]


def map_table(names, parts):
    data = bytearray(0x800)
    struct.pack_into("<8xI4xQiii", data, 0, len(names), HEAP + 0x40, *parts)
    for i, name in enumerate(names):
        at = 0x600 + 32 * i
        if name is not None:
            data[at:at + len(name)] = name
            struct.pack_into("<Q", data, 0x40 + 248 * i, HEAP + at)
    return bytes(data)


def maps(names):
    def setup(w):
        info = syms.va("s_gameInfo")
        w.u32(info + 0x288, len(names))
        order = sorted(names, key=lambda s: cell_hash(s) & 0xFFFFFFFF)
        for i, name in enumerate(order):
            entry = SCRATCH + i * 0x100
            w.write(entry + 0x78, bytes([int(name in (b"house", b"zombies"))]))
            w.write(info + 0x290 + i * 16, struct.pack("<QiI", 0 if name == b"null" else entry,
                                                      cell_hash(name), 0xABCD + i))
    return setup


MAPS = [(), (b"house",), (b"null", b"abc", b"zombies", b"end", b"house"), (b"ab", b"c ")]
QUERIES = [0, b"house\0", b"HOUSE\0", b"null\0", b"zombies\0", b"end\0", b"abc\0", b"ab\0", b"c \0", b"miss\0"]
MAP_INPUTS = [{"args": [name], "setup": maps(names)} for names in MAPS for name in QUERIES]
TABLES = [map_table(names, parts) for names in MAPS + [(b"house", None, b"abc", b"HOUSE")]
          for parts in ((1, 2, 3), (0, 0, 100), (-1, 7, -101))]
CASES = [
    {"symbol": "?Com_GameInfo_EnumerateGameTypes@@YAXPEBUStructuredTable@@HPEBDPEAX@Z", "ret": "void",
     "inputs": [{"args": [t, i, name, 0], "setup": game_types(True, True, 4)} for i in [0, 1, 3]
                for t in (0, structured(COLUMNS, PRIMARY), structured(COLUMNS, EXTRA)) for name in TYPES]},
    {"symbol": "?Com_GameInfo_FindArrayIndexForGameType@@YAHPEBD@Z", "ret": "int",
     "inputs": type_cases([[name] for name in TYPES])},
    {"symbol": "?Com_GameInfo_GetGameTypeString@@YAPEBDPEBD0@Z", "ret": "cstr",
     "inputs": type_cases([[name, field] for name in TYPES for field in (b"label\0", b"index\0", b"bad\0")])},
    {"symbol": "?Com_GameInfo_GetIndexForGameType@@YAHPEBD@Z", "ret": "int",
     "inputs": type_cases([[name] for name in TYPES])},
    {"symbol": "?Com_GameInfo_GetGameTypeForIndex@@YAPEBDH@Z", "ret": "cstr",
     "inputs": type_cases([[i] for i in (-1, 0, 2, 3, 5, 9, 15, 27)])},
    {"symbol": "?EnumerateMapTables@@YAXPEAUMapTable@@PEAX@Z", "ret": "void",
     "inputs": [{"args": [t, 0], "setup": maps(names)} for t in TABLES for names in MAPS]},
    {"symbol": "?Com_GameInfo_GetArrayIndexForMap@@YAHPEBD@Z", "ret": "int", "inputs": MAP_INPUTS},
    {"symbol": "?Com_GameInfo_IsSafeHouse@@YA_NPEBD@Z", "ret": "char", "inputs": MAP_INPUTS},
    {"symbol": "?Com_GetMapTableEntryFromMapTable@@YAPEAUMapTableEntry@@PEAUMapTable@@PEBD@Z", "ret": "int64",
     "inputs": [[t, name] for t in TABLES + [0] for name in QUERIES]},
]
