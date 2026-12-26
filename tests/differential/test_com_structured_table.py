"""Typed structured tables. Names and cells have separate permutations."""
import struct

from harness import HEAP
from test_com_stringtable import cell_hash


def structured(columns, rows, reverse=False, base=HEAP):
    image = bytearray(2048)
    strings = 0x400

    def text(s):
        nonlocal strings
        start = strings
        image[start:start + len(s)] = s
        strings += len(s) + 1
        return base + start

    def index(offset, keys):
        order = sorted(range(len(keys)), key=lambda i: (keys[i], -i if reverse else i))
        struct.pack_into(f"<{len(order)}i", image, offset, *order)

    cells = [item for row in rows for item in row]
    struct.pack_into("<8xiii4xQQQQ", image, 0, len(cells), len(columns), len(rows),
                     base + 0x40, base + 0x280, base + 0x300, base + 0x380)
    hashes = []
    for i, item in enumerate(cells):
        if isinstance(item, bytes):
            fields = 1, text(item), 0, cell_hash(item)
        elif item is None:
            fields = 0, 0, 0, 0
        else:
            fields = 2, 0, item, item
        struct.pack_into("<i4xQii", image, 0x40 + 24 * i, *fields)
        hashes.append(fields[3])
    index(0x280, hashes)
    for i, column in enumerate(columns):
        struct.pack_into("<Qi", image, 0x300 + 16 * i, text(column), cell_hash(column))
    index(0x380, [cell_hash(c) for c in columns])
    return bytes(image)


# "c " and "aB" differ by 66 in their second byte after case folding.
COLS = [b"name", b"index", b"id", b"c ", b"aB"]
ROWS = [(b"dm", 17, 3, b"one", 1), (b"TDM", -2, None, b"dm", 17),
        (b"dm", 20, 42, b"c ", b"aB"), (b"zombies", 3, 0, None, b"dm")]
TABLES = [structured(COLS, ROWS, rev) for rev in (False, True)] + [structured([], [])]
NAMES = [b"NAME\0", b"index\0", b"id\0", b"c \0", b"aB\0", b"missing\0", b"\0"]
VALUES = [(b"DM\0", 0), (b"zombies\0", 0), (b"absent\0", 0), (b"c \0", 0), (b"ab\0", 0),
          (17, 1), (0, 1), (-2, 1), (3, 1), (999, 1), (42, 2)]
CASES = [
    {"symbol": "?FindColumnIndexFromName@@YAHPEBUStructuredTable@@PEBD@Z", "ret": "int",
     "inputs": [[t, n] for t in TABLES + [0] for n in NAMES]},
    {"symbol": "?FindRowIndexByValue@@YAHPEBUStructuredTable@@HTStructuredTableValue@@W4StructuredTableValueType@@@Z",
     "ret": "int", "inputs": [[t, c, v, k] for t in TABLES + [0] for c in range(-1, 5) for v, k in VALUES]},
    {"symbol": "?FindCell@@YAPEBUStructuredTableCell@@PEBUStructuredTable@@PEBDTStructuredTableValue@@W4StructuredTableValueType@@1@Z",
     "ret": "int64", "inputs": [[t, src, v, k, dst] for t in TABLES for src, v, k in
                                  [(b"NAME\0", b"tdm\0", 0), (b"name\0", b"dm\0", 0), (b"index\0", -2, 1),
                                   (b"id\0", 3, 1), (b"index\0", 21, 1), (b"other\0", 17, 1)] for dst in NAMES]},
]
