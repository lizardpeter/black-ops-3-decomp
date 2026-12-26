"""Water quadtree traversal and 40 by 40 simulation grids."""
import itertools
import math
import random
import struct

import syms
from harness import SCRATCH, TLS_BLOCK, _MACHINES, _unary
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8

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


def batch_case(size, after):
    def setup(w):
        w.u64(SCRATCH, SCRATCH + 0x400)
        w.u64(SCRATCH + 0x18, SCRATCH + 0x200)
        w.u32(SCRATCH + 0x208, size)
        for i, offset in enumerate((0x24, 0x400)):
            w.write(SCRATCH + offset, struct.pack("<QQ4f", 0x100000001 + i, 0x100000002 + i, 1.25, 0.125, -2.5, 16.0))

    def finish(mu):
        mu.mem_write(SCRATCH + 0x208, struct.pack("<I", after))

    def first_pass(mu):
        mu.mem_write(mu.reg_read(UC_X86_REG_R8), b"first pass")

    def second_pass(mu):
        _MACHINES[id(mu)].observed.append(("result", bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RDX), 10))))
        finish(mu)
    return {"args": [SCRATCH], "setup": setup,
            "fakes": {"R_WaveWaterUpdateCmd": finish, "sub_141E0C1F0": finish, "jqFreeBatchData": lambda mu: None,
                      "sub_141E0F8B0": first_pass, "sub_141E0FA80": second_pass}}


def water_setup(count, root):
    def setup(w):
        w.u64(syms.va("unk_1486EFDA0"), SCRATCH)
        w.u64(SCRATCH + 0x5E8, SCRATCH + 0x1000)
        w.u32(SCRATCH + 0x5E4, count)
        for i in range(4):
            at = SCRATCH + 0x1000 + i * 0xC0
            w.write(at, struct.pack("<f", i * -15.5))
            w.u32(at + 0x88, i)
            w.u64(at + 0x90, grid(i))
            w.write(grid(i), b"X" * (4 * 0x48))
            w.u64(syms.va("s_rootNodes") + 8 * i, node(i) if root else 0)
            w.write(node(i) + 0x30, struct.pack("<6f", -1, -2, -3, 5, 6, 7))
    return setup


def height_case(x, y, index, root, found):
    def sample(mu):
        xy = bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RDX), 8))
        _MACHINES[id(mu)].observed.append(("xy", xy))
        mu.mem_write(mu.reg_read(UC_X86_REG_R8), struct.pack("<f", 2.25))
        return found
    return {"args": [struct.pack("<3f", x, y, 70), index, b"X" * 4], "setup": water_setup(4, root),
            "fakes": {"sub_141E11320": sample}}


for name in ("update", "grid_update", "draw_node"):
    CASES.append({"symbol": f"?r_wavewater_{name}Callback@@YAHPEAD@Z", "ret": "int",
                  "observe": {"R_WaveWaterUpdateCmd": "q", "sub_141E0C1F0": "qqq", "jqFreeBatchData": "qq",
                              "sub_141E0F8B0": "qq", "sub_141E0FA80": "q"},
                  "inputs": [batch_case(size, after) for size, after in itertools.product((0, 208, 209, 0xFFFFFFFF), (0, 209))]})
CASES += [
    {"symbol": "?sub_141E12E00@@YAXXZ", "ret": "void",
     "inputs": [{"args": [], "setup": water_setup(i, False)} for i in (-1, 0, 1, 2, 3, 4)]},
    {"symbol": "?R_WaveWaterGetHeight@@YA_NPEBMHPEAM@Z", "ret": "char", "observe": {"sub_141E11320": "q"},
     "inputs": [height_case(*args) for args in itertools.product((-2, -1, 0, 5, 6), (-3, -2, 0, 6, 7), (0, 2), (0, 1), (0, 1))]},
]


def sample_cases():
    rng = random.Random(0x141E11320)
    samples = [struct.pack("<1600f", *(rng.uniform(-10, 10) for _ in range(1600))) for i in range(5)]

    def setup(mode):
        def prepare(w):
            tree(5, False)(w)
            for i in range(5):
                x = -16 + (32 if i > 2 else 0)
                y = -16 + (32 if i in (2, 4) else 0)
                size = 32 if i else 64
                w.write(node(i) + 0x30, struct.pack("<6fi", x, y, 0, x + size, y + size, 0, int(mode != i)))
                if mode == 5 and not i or mode == 6 and i:
                    w.u64(node(i) + 0x28, 0)
                mask = (b"\x7f" if mode == 7 and i or mode == 8 and not i else b"\x7f\0") * 1600
                w.write(grid(i), samples[i])
                w.write(grid(i) + 0x3200, mask[:1600])
        return prepare

    for x, y, mode in itertools.product((-18, -2.3, 16, 49), (-16, 15.75, 16, 47.2), range(10)):
        yield {"args": [node(0), struct.pack("<ff", x, y), struct.pack("<f", 1.25)], "setup": setup(mode)}


CASES.append({"symbol": "?sub_141E11320@@YA_NPEAUQNode@@PEBMPEAM@Z", "ret": "char", "inputs": list(sample_cases())})


def convolution_case(tap):
    def setup(w):
        rng = random.Random(0x141E0F8B0 + tap)
        w.write(grid(0), struct.pack("<1600f", *(rng.uniform(-12.0, 11.0) for _ in range(1600))))
        w.write(grid(1), struct.pack("<16f", *(rng.uniform(-0.5, 1.0) if tap == i or tap < 0 else 0 for i in range(16))))
        w.write(grid(2), b"X" * 6400)
    return {"args": [grid(0), grid(1), grid(2)], "setup": setup}


CASES.append({"symbol": "?sub_141E0F8B0@@YAXPEAUWaveWaterGrid@@PEBMPEAM@Z", "ret": "void",
              "inputs": [convolution_case(tap) for tap in range(-2, 16)]})


def wave_pass(enabled, seed, delta, damping, cell, depth):
    def setup(w):
        rng = random.Random(seed)
        w.u64(syms.va("unk_1486BF270"), 0x100200300)
        w.write(syms.va("unk_14C752A00"), struct.pack("<4f", 1, 1, 1, 1))
        w.write(grid(0), struct.pack("<3200f", *(rng.uniform(-20, 15) for _ in range(3200))))
        w.write(grid(1), struct.pack("<1600f", *(rng.uniform(-15, 20) for _ in range(1600))))
        w.write(grid(0) + 0x3200, bytes(rng.choice((0, 0, 1, 127, 255)) for _ in range(1600)))

    return {"args": [grid(0), grid(1), ("f", delta), ("f", damping), ("f", cell), ("f", depth)],
            "setup": setup, "fakes": {"Dvar_GetBool": lambda mu: enabled, TANHF: _unary(math.tanh, True)}}


TANHF = "api-ms-win-crt-math-l1-1-0.dll!tanhf"
CASES.append({"symbol": "?sub_141E0FA80@@YAXPEAUWaveWaterGrid@@PEBMMMMM@Z", "ret": "void",
              "observe": {"Dvar_GetBool": "q", TANHF: "f"},
              "inputs": [wave_pass(enabled, seed, *params)
                         for enabled, seed, params in itertools.product((0, 1), range(3),
                             ((0.0, 2.0, 5.0, 30.0), (0.016, 0, 1.25, 10), (0.02, 2, 8, 0), (0.03, 1.2, 2.34, 0.82)))]})


def bound_tree(n, sparse, direction):
    def setup(w):
        tree(n, sparse)(w)
        for i in range(n):
            z = direction * (20 + (i * 3) % 7)
            w.write(grid(i) + 0x6044, struct.pack("<ff", z - i * 0.5, z + i * 0.25))
            w.write(grid(i), b"X" * 12800)
    return setup


CASES += [
    {"symbol": "?R_WaveWaterComputeBoundsRecursive@@YAXPEAUQNode@@@Z", "ret": "void",
     "inputs": [{"args": [node(0)], "setup": bound_tree(*params)}
                for params in itertools.product((1, 5, 13, 21), (0, 1), (-1, 0, 1))]},
    {"symbol": "?sub_141E16CC0@@YAXPEAXPEBQEAUQNode@@@Z", "ret": "void",
     "inputs": [{"args": [0, struct.pack("<Q", node(0))], "setup": bound_tree(1, i, 0)} for i in (0, 1)]},
]
