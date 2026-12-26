"""Indexed and linear Store string-table lookups, including a last-group nearest-row miss."""
import struct

from harness import HEAP
import syms


def cell_hash(text):
    value = 5381
    for c in text.lower():
        value = (value * 33 + c) & 0xFFFFFFFF
    return value if value < 2**31 else value - 2**32


def table(rows, reverse=False):
    # The table, cells, index and strings share the first argument's buffer.
    columns = len(rows[0]) if rows else 0
    strings = [s for row in rows for s in row]
    data = bytearray(0x400)
    struct.pack_into("<8xiiQQ", data, 0, columns, len(rows), HEAP + 0x20, HEAP + 0x180)
    hashes = []
    for i, text in enumerate(strings):
        address = 0x200 + i * 24
        if text is not None:
            data[address:address + len(text)] = text
        h = 0 if text is None else cell_hash(text)
        hashes.append(h)
        struct.pack_into("<Qi", data, 0x20 + i * 16, HEAP + address if text is not None else 0, h)
    order = sorted(range(len(strings)), key=lambda i: (hashes[i], -i if reverse else i))
    struct.pack_into(f"<{len(order)}h", data, 0x180, *order)
    return bytes(data)


ROWS = [(b"a", b"X", b"one"), (b"b", b"x", b"two"), (b"A", b"x", b"two"),
        (b"a", b"Y", b"two"), (None, b"", b"signed")]
TABLES = [table(ROWS), table(ROWS, True), table([(b"a", b"z", b"a")]), table([])]
KEYS = [(0, b"a\0"), (0, b"A\0"), (0, b"z\0"), (1, b"x\0"), (2, b"two\0"), (2, b"signed\0"),
        (1, b"\0"), (0, 0), (2, b"missing\0"), (3, b"a\0"), (-1, b"a\0"), (1, b"z\0")]


def mode(value):
    def setup(w):
        w.u32(syms.va("com_sessionModeState"), value)
    return setup


CASES = [
    {"symbol": "?sub_14238D8E0@@YAHPEBUStringTable@@H@Z", "ret": "int",
     "inputs": [[t, h] for t in TABLES for h in (-2**31, -1, 0, 5381, cell_hash(b"a"), cell_hash(b"x"), 2**31 - 1)]},
    {"symbol": "?StringTable_LookupRowNumForValue@@YAHPEBUStringTable@@HPEBD@Z", "ret": "int",
     "inputs": [[t, c, v] for t in TABLES for c, v in KEYS]},
    {"symbol": "?StringTable_LookupNearestRowNumForValue@@YAHPEBUStringTable@@HPEBDH@Z", "ret": "int",
     "inputs": [[t, c, v, n] for t in TABLES for c, v in KEYS for n in (-1, 0, 1, 3, 11, -2**31)]},
    {"symbol": "?StringTable_LookupRowNumForValue@@YAHPEBUStringTable@@HPEBDH1H1@Z", "ret": "int",
     "inputs": [[t, 0, b"a\0", c, v, 2, z] for t in TABLES for c, v in ((1, b"X\0"), (1, b"y\0"),
                (1, 0), (1, b"n\0"), (3, 0)) for z in (0, b"two\0", b"ONE\0", b"absent\0")]},
    {"symbol": "?StringTable_GetColumnValueForRow@@YAPEBDPEBUStringTable@@HH@Z", "ret": "cstr",
     "inputs": [[t, r, c] for t in TABLES for r in range(-1, 6) for c in range(-1, 4)]},
    {"symbol": "?StringTable_Find@@YAHPEBUStringTable@@PEAHHHPEBDH2@Z", "ret": "int",
     "inputs": [[t, b"\xCC" * 32, n, 0, b"A\0", c, v] for t in TABLES for n in (0, 1, 2, 5)
                for c, v in ((1, 0), (1, b"x\0"), (2, b"two\0"), (1, b"no\0"), (3, 0))]},
    {"symbol": "?GetCoreAssetName@@YAPEBDH@Z", "ret": "int64",
     "inputs": [{"args": [n], "setup": mode(m)} for n in (0, 19, 49, 50, 51, 55, 59)
                for m in (0, 1, 2, 3, 4, 15, 0x12340002)]},
]
