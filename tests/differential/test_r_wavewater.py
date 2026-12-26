"""Water quadtree traversal and 40 by 40 simulation grids."""
import itertools
import random
import struct

import syms
from harness import SCRATCH, TLS_BLOCK, _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX

NODES = SCRATCH + 0x800
GRIDS = syms.va("unk_144F55D60")


def node(index):
    return NODES + index * 80


def grid(index):
    return GRIDS + index * 0x7000


def tree(size, sparse, fill=False):
    # A complete tree has 21 nodes. Stopping after the first two subdivided quadrants makes
    # one where a diagonal neighbour can be reached along one route but not the other.
    nodes = bytearray(80 * size)
    for i in range(size):
        parent = node((i - 1) // 4) if i else 0
        for j in range(4):
            child = 4 * i + 1 + j
            if child < size:
                struct.pack_into("<Q", nodes, 80 * i + 8 * j, node(child))
        struct.pack_into("<QQ", nodes, 80 * i + 32, parent, grid(i) if not sparse or i % 3 else 0)

    def setup(w):
        w.write(NODES, nodes)
        if fill:
            for i in range(size):
                at = grid(i)
                rng = random.Random(0x141E0F760 + i)
                w.write(at, struct.pack("<16f", *(rng.uniform(-32.0, 32.0) for _ in range(16))))
                w.u32(at + 0x6040, i % 7)
                for j, n in enumerate((0, 1, 2, 3, 2, 3)):
                    w.write(at + 0x3840 + 10 * j, struct.pack("<5h", n, j, j + 1, j + 2, 3 + j))
    return setup


def heights(mu):
    _MACHINES[id(mu)].observed.append(("copy", mu.reg_read(UC_X86_REG_RCX), bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RDX), 64))))


def polygon_inputs():
    for poly in (((0, 0), (2, 0), (2, 2), (0, 2)), ((1, 2), (0, 0), (3, -1)), ((0, 0), (1, 2), (3, -1))):
        data = b"".join(struct.pack("<ff", *p) for p in poly)
        for x, y in itertools.product((-1.0, 0.0, 1.0, 2.0, 3.0, float("nan")), repeat=2):
            yield [struct.pack("<ff", x, y), data, len(poly)]
    yield [bytes(8), 0, 0]
    yield [bytes(8), 0, -1]


TREES = [(size, tree(size, sparse)) for size, sparse in itertools.product((1, 5, 13, 21), (False, True))]
CASES = [
    {"symbol": "?sub_141E0ABB0@@YAPEAUWaveWaterFillSet@@PEAU1@@Z", "ret": "int64",
     "inputs": [[bytes([v]) * 10] for v in (0, 1, 127, 255)]},
    {"symbol": "?sub_141E0AC80@@YAPEADPEAD@Z", "ret": "int64",
     "inputs": [[bytes([v]) * 48] for v in (0, 1, 127, 255)]},
    {"symbol": "?GetNeighborNode@@YAPEAUQNode@@PEAU1@H@Z", "ret": "int64",
     "inputs": [{"args": [node(i), direction], "setup": setup} for n, setup in TREES for i in range(n) for direction in range(4)]},
    {"symbol": "?sub_141E0AED0@@YAXPEAUQNode@@PEAPEAUWaveWaterGrid@@@Z", "ret": "void",
     "inputs": [{"args": [node(i), b"X" * 64], "setup": setup} for n, setup in TREES for i in range(n)]},
    {"symbol": "?sub_141E0DA30@@YA_NPEBM0H@Z", "ret": "char", "inputs": list(polygon_inputs())},
    {"symbol": "?R_CopyGridHeights@@YAXPEAUQNode@@@Z", "ret": "void", "fakes": {"sub_141E0E770": heights},
     "inputs": [{"args": [node(0)], "setup": setup} for n, setup in TREES]},
    {"symbol": "?R_FillInObstructionsRecursive@@YAXPEAUQNode@@@Z", "ret": "void",
     "inputs": [{"args": [node(0)], "setup": tree(n, sparse, True)} for n, sparse in itertools.product((1, 5, 13, 21), (False, True))]},
]


def border_inputs():
    data = random.Random(0x141E0E770).randbytes(8 * 0x1900)
    base = SCRATCH + 0x1000
    dest = b"\xFF" * 0x3200
    for mask in [0, 255, 0x55, 0xAA] + [1 << i for i in range(8)] + [255 ^ (1 << i) for i in range(8)]:
        around = struct.pack("<8Q", *(base + 0x1900 * i if mask & (1 << i) else 0 for i in range(8)))
        yield {"args": [dest, around], "setup": lambda w: w.write(base, data)}


POOL = GRIDS + 0x100000
DISK = SCRATCH + 0x4000


def pool_setup(n, sparse):
    def setup(w):
        w.write(TLS_BLOCK + 0x10, b"\1")
        w.u64(TLS_BLOCK + 0x20, 0x10101010)
        w.u64(syms.va("unk_1548A2C78"), POOL + 0x10000)
        w.u64(syms.va("unk_1548A2C60"), 0x100200300)
        for name in ("unk_1548A2C80", "unk_148C83008", "unk_1548A2C68", "unk_148C84014"):
            w.u32(syms.va(name), n * 3)
        w.u64(SCRATCH + 0x20, DISK)
        for i in range(n):
            at = POOL + i * 80
            children = [4 * i + 1 + j if 4 * i + 1 < n else -1 for j in range(4)]
            w.write(DISK + i * 40, struct.pack("<5i4fi", *children, 123, -2.5 * i, 10, 50, i + 200.25, 1 + i))
            w.write(at, struct.pack("<4Q", *(0 if j < 0 else POOL + 80 * j for j in children)))
            w.u64(at + 0x28, grid(i) if not sparse or i % 2 else 0)
            w.write(at + 0x10000, struct.pack("<Q", at + 0x10000 + 80 if i + 1 < n else 0) + b"X" * 72)
    return setup


LOCKS = {"observe": {"Sys_EnterCriticalSection": "i", "Sys_LeaveCriticalSection": "i"},
         "fakes": {"Sys_EnterCriticalSection": lambda mu: None, "Sys_LeaveCriticalSection": lambda mu: None}}
for name, args in (("?sub_141E0ACA0@@YAPEAUQNode@@XZ", []), ("?sub_141E0F0E0@@YAXPEAUQNode@@@Z", [POOL]),
                   ("?R_FreeNodeBranch@@YAXPEAUQNode@@@Z", [POOL]),
                   ("?R_CreateRuntimeQuadTreeRecursive@@YAXPEBDPEBUGfxWaveWaterDiskNode@@PEAUQNode@@@Z", [SCRATCH, DISK, POOL])):
    CASES.append({"symbol": name, "ret": "void" if args else "int64", **LOCKS,
                  "inputs": [{"args": args, "setup": pool_setup(n, sparse)} for n, sparse in itertools.product((1, 5, 13, 21), (0, 1))]})
CASES.append({"symbol": "?sub_141E0E770@@YAXPEAUWaveWaterGrid@@PEBQEAU1@@Z", "ret": "void", "inputs": list(border_inputs())})
