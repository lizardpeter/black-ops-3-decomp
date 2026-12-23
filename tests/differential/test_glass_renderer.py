"""Hand-written cases for the glass renderer's constructor (glass/glass_renderer.cpp).

It takes its memory from two arenas, which here are writable image memory filled with garbage, so every list, pool and table it makes
is compared byte by byte, with the renderer itself and the meshes in the frontend's data. The device, the dvars, the counters and
Reset are recorders; 142661F10, which sets up the two range allocators, runs for real.

- room for everything, at bases of every alignment; the GPU's arena too small for the vertices (some of them, none), for the
  indices, and with its end already behind what is used.
- few and many of everything; more outlines than are allowed.
- no glass, one and several, inside the map and past its edges, small enough for the smallest cell and larger; bounds that are no number.
- the counters registered already or not, and counting more or less than before.
"""
import random
import struct

import syms
from com import ComModel
from harness import TLS_BLOCK
from test_r_cmdbuf import Later, big, low, note, reg
from test_r_startup import DEV, R8, R9, RCX, RDX, VIEW, UC_X86_REG_XMM2, UC_X86_REG_XMM3, make_buffer, noted, returns, stack

ARENA, GPU_ARENA, SELF, GLASS = 0x10000, 0x100000, 0x200000, 0x210000


def cases():
    r = random.Random(0x142669A90)
    out = [dict(), dict(base=1), dict(base=8, gpu_base=0x80), dict(base=15, gpu_base=255), dict(used=5, gpu_used=0x101)]
    out += [dict(vertices=n) for n in (0, 1, 7, 400, 0xFFFFFFFC)] + [dict(gpu_size=n) for n in (0x4000, 0x2000, 0x1900, 0x1500, 0x1000)]
    out += [dict(gpu_size=0x480, gpu_used=0x400, indices=10, vertices=4, shards=0), dict(gpu_size=0x610, vertices=40, shards=1, indices=300),
            dict(gpu_size=0x510, gpu_used=0x500, vertices=40, shards=0, indices=0)]
    out += [dict(groups=1, shards=1, physics=1, outlines=1, blocks=4), dict(groups=0, shards=0, physics=0, outlines=0), dict(outlines=749, size=0x30000), dict(outlines=750, size=0x30000),
            dict(outlines=751, size=0x30000), dict(heap=0x80), dict(heap=0x1007), dict(heap=0x1008)]
    out += [dict(glasses=n) for n in (0, 1, 2, 9)] + [dict(glasses=3, spread=s) for s in (1.0, 200.0, 40000.0, 1e6)] + [dict(glasses=3, odd=i) for i in range(6)]
    out += [dict(guards=1), dict(guards=1, most=0), dict(most=0, gpu_size=0x1000), dict(most=1 << 40), dict(counters=2, gpu_size=0x1000)]
    for _ in range(6):
        out.append(dict(base=r.randrange(64), gpu_base=r.randrange(512), used=r.randrange(100), gpu_used=r.randrange(1000), vertices=r.randrange(300),
                        shards=r.randrange(1, 20), groups=r.randrange(1, 9), physics=r.randrange(1, 9), outlines=r.randrange(1, 60), blocks=r.randrange(3, 30),
                        indices=r.randrange(400), glasses=r.randrange(5), spread=r.choice([100.0, 5000.0]), gpu_size=r.choice([0x3000, 0x8000])))
    return out


def inputs():
    out = []
    for seed, c in enumerate(cases()):
        def setup(w, c=c, seed=seed):
            r = random.Random(seed)
            m = ComModel({(DEV, 0x38): "ppp"}, {(DEV, 0x38): lambda call: call.out_object(2, VIEW) and 0}, {(DEV, 0x38): {1: 24}})
            m.install(w.m)
            w.u64(syms.va("dx_device"), m.new(DEV))
            w.write(big() + ARENA, r.randbytes(0x400) * 0x40)
            w.write(big() + SELF, b"\xCC" * 0x8400)
            w.write(syms.va("unk_1494B2C88"), struct.pack("<QII", big() + ARENA + c.get("base", 0), c.get("size", 0x1C000), c.get("used", 0)))
            w.write(syms.va("unk_1494B2CA0"), struct.pack("<QII", big() + GPU_ARENA + c.get("gpu_base", 0), c.get("gpu_size", 0x8000), c.get("gpu_used", 0)))
            for i in range(2):
                w.write(syms.va("unk_14A8EABE0") + i * 0xF9760, b"\xCC" * 0x38)
            at = big() + GLASS
            count, spread = c.get("glasses", 2), c.get("spread", 3000.0)
            w.write(at, struct.pack("<8xI4xQ32xIIIiiiIi", count, at + 0x100, c.get("groups", 3), c.get("shards", 9), c.get("physics", 4), c.get("heap", 0x800),
                                    c.get("outlines", 20), c.get("blocks", 12), c.get("vertices", 120), c.get("indices", 200)))
            for i in range(count):
                low_corner = [r.uniform(-spread, spread) for _ in range(3)]
                bounds = low_corner + [v + r.uniform(0, spread / 4) for v in low_corner]
                if c.get("odd") is not None and i == 1:
                    bounds[c["odd"]] = float("nan")
                w.write(at + 0x100 + i * 0x88 + 0x28, struct.pack("<6f", *bounds))
            w.u64(syms.va("unk_1486B2BB8"), at + 0x1000)
            w.write(at + 0x1000 + 0x2C0, struct.pack("<6f", -20000, -5000, -700, 8000, 21000, 900))
            w.u32(TLS_BLOCK + 0x14, 0x80000000)
            for i, (guard, value) in enumerate((("unk_15A3FA4C4", "unk_15A3FA4F4"), ("unk_15A3FA500", "unk_15A3FA4A0"), ("unk_15A3FA4E8", "unk_15A3FA494"))):
                w.u32(syms.va(guard), 0x80000000 if c.get("guards") else 0)
                w.u32(syms.va(value), 1 + i)
            w.u32(syms.va("unk_1599AE1D8"), c.get("counters", 6))
            for i in range(8):
                w.u64(syms.va("unk_1599B2668") + i * 24, c.get("most", 0x100 * i))

        numbers = {}

        def counter(mu, numbers=numbers):
            from test_r_startup import text
            name = text(mu, reg(mu, RCX))
            note(mu, "counter", name)
            return {b"glass_missing_verts": 3, b"glass_unused_mem": 4, b"glass_unused_gfx_mem": 5}[name]

        out.append({"args": [Later(lambda: big() + SELF), Later(lambda: big() + GLASS)], "setup": setup, "fakes": {"sub_142380730": counter}})
    return out


def header(mu):
    note(mu, "static begins", reg(mu, RCX))
    mu.mem_write(reg(mu, RCX), b"\xFF" * 4)


def footer(mu):
    note(mu, "static ends", reg(mu, RCX))
    mu.mem_write(reg(mu, RCX), struct.pack("<I", 0x80000001))


def register(name, value):
    def fake(mu):
        float_values = [low(mu, x) for x in (UC_X86_REG_XMM2, UC_X86_REG_XMM3)] if name == "float" else []
        note(mu, name, low(mu, RCX), *float_values, *([] if float_values else [low(mu, R8) & (0xFF if name == "bool" else 0xFFFFFFFF), low(mu, R9)]),
             *[stack(mu, i) & 0xFFFFFFFF for i in {"int": (4, 5), "bool": (), "float": (4, 5)}[name]],
             stack(mu, 5 if name == "bool" else 7) & 0xFF)  # a bool: the exe writes one byte and leaves the rest as it was
        return value + (reg(mu, RCX) & 0xFFFF)
    return fake


CASES = [{"symbol": "?GlassRenderer_Construct@@YAPEAXPEAUGlassRenderer@@PEBUGlasses@@@Z", "ret": "int64", "inputs": inputs(), "limit": 5_000_000, "fakes": {
    "?R_CreateBufferEx@@YAXPEBX0PEAPEAXH@Z": make_buffer, "sub_141DD34C0": noted("sub_141DD34C0", "q", 24, "i"),
    "GlassRenderer_Reset": noted("GlassRenderer_Reset", "q"), "_Init_thread_header": header, "_Init_thread_footer": footer,
    "Dvar_RegisterInt": register("int", 0x10000), "Dvar_RegisterFloat": register("float", 0x20000), "Dvar_RegisterBool": register("bool", 0x30000)}}]
