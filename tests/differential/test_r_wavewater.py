"""Water quadtree traversal and 40 by 40 simulation grids."""
import itertools
import random
import struct

import syms
from harness import SCRATCH, _MACHINES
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
