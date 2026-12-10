"""Hand-written cases for the first functions of the renderer's device layer: the ones that bind state on the
device and nothing else (gfx_d3d/r_state.cpp, r_constantbuffers.cpp, r_state_utils.cpp, sub_141DAB1C0 in r_init.cpp).

The state is passed as a 0x8200-byte buffer, so everything a function stores in it is compared. Its device (+0x40B8)
is a model ID3D11DeviceContext (com.py): every call the original and the reconstruction make on it is compared in
order, with the object, the scalar arguments and the content of what pointer arguments point at (the bound view,
buffer or sampler pointers; the viewport). State objects, buffers and samplers are model objects, so they are compared
by identity.

- R_SetShaderTexture / R_SetBuffer: every shader type 0-6 (and a negative one), slots across 0-63, the slot already
  holding the pointer or not, the other table's entry set (it must be cleared).
- R_SetConstantBuffer: any slot; six stages in the original's order.
- R_FlushConstantBuffers / sub_141DF1D00: random dirty bytes over the twelve buffers; Map hands out memory, and what
  was copied into it is recorded at Unmap; the dirty bytes must be cleared.
- R_DispatchComputeShader / sub_141DED7F0: counts 0, 1, exact multiples and remainders, group sizes including 0
  (the original's division faults: skipped) and counts whose rounding wraps 32 bits; the flush is faked and recorded.
- sub_141D451F0: each of the three objects and the stencil reference equal to or different from the state's.
- sub_141D4A790: rectangles including negative and large coordinates; depth ranges including NaN.
- sub_141DEFC00, sub_141DAB1C0, the four sampler resets: the one call each makes, with its array's content.
- sub_141DEE430: scissor set or not, targets with one surface or several (the state's selection), surface sizes.
- sub_141DED680: first stream negative, 0-2, counts 1-3; stream 15 already bound or differing in buffer, stride or
  offset. The stream arrays are compared by content, so the position in each array is checked.
- RB_SetImageRenderTarget: pointers to table entries (first, last, inside an entry), just before and after the
  table and far away; entries with and without a view. The table is the exe's own, so what is read is compared.
- sub_141DECF50 / sub_141DECF20, sub_141DEE880, sub_141DEE310: binding tables from empty to mostly full, with and
  without a device; the table the function does not own is filled too and must be left alone.
- sub_141DEE0A0: the surface texture's address bound in some slots of every shader type, near-miss addresses in
  others, the texture present or not.
- sub_141D4A9C0: the reset mark and the global that enables it on and off, an index buffer bound or not.
- sub_141DEE500: target sizes including 0 and negative (the divisions give infinities, compared bit for bit).
- sub_141DEE620: whole-target or rectangle viewports, already sent or not; scissors wanted or not, with negative
  origins, sizes that overflow when added, rectangles outside the target, and the sent record equal to the result.
- sub_141DEEA80: a texture bound in some slots of every shader type, and a null texture (every empty vertex, pixel
  and compute slot matches it and is unbound, as in the original).
- sub_141DEEC00: targets with 0-8 colour views; some of the target's textures bound in the state.
- sub_141DEECD0: every pair of current and new target including the same one and target 0, with and without a
  device, with 0-2 unordered-access views; the colour views are compared by content and the depth view by identity.
- sub_141DEEF70: slices 0-15 (the colour view index stops at 7, the depth view index does not), the state already
  on that target and slice or not.
- sub_141DEF180: groups of 0-8 colour targets with and without a depth target; only the views the function fills
  in are compared (the rest of its array is uninitialised stack in the original).
- sub_141DEFA50: start slots and counts inside and past the eight slots (including a start that wraps), bindings
  equal to or different from the state's, textures and buffers, initial counts given, defaulted, all -1 or not.
- R_UpdateVertexDecl: pipelines with and without a declaration, declarations with and without a layout for the
  vertex type, the state's layout already right or not, pipeline types 1-3 (type 2 names another shader); the
  error's file, line, code, format and four arguments are compared as values and strings.
- R_SetShaderPipeline: pipeline types 0-5 (0 and 5 are the error), each shader present or not and equal to the
  state's last one or not, the state's last pipeline type equal or not, materials with and without each constant
  buffer and no material; the shader objects are compared by identity, the constant buffers by content and slot.
- RB_ClearRenderTargetForMultiGpu: GPU counts 0-4, surfaces already cleared or not; the target table is put in the
  exe's writable data so the cleared mark is compared as a global write.

Mutation check: see the commit adding this file.
"""
import random
import struct

import com
import syms
from com import ComModel
from harness import _MACHINES, SCRATCH
from unicorn.x86_const import UC_X86_REG_RCX

CTX = "ID3D11DeviceContext"
STATE_SIZE = 0x8200
DEVICE = com.OBJECTS                      # the first model object every setup makes
OBJ = lambda n: com.OBJECTS + n * com.OBJ_SIZE  # noqa: E731  (the n-th object made after the device)
DATA = SCRATCH + 0x20000                  # constant data, views, sampler arrays

SRV_SLOTS = {0x40: "PS", 0xC8: "VS", 0x1F8: "DS", 0x218: "CS"}
CB_SLOTS = (0x38, 0x80, 0xB0, 0x210, 0x1F0, 0x238)
SAMPLER_SLOTS = (0x50, 0xD0, 0x208, 0x230)
MAP, UNMAP, DISPATCH = 0x70, 0x78, 0x148
OM_BLEND, OM_DEPTH, RS_STATE, RS_VIEWPORTS = 0x118, 0x120, 0x158, 0x160

SIGS = {(CTX, o): "iip" for o in (*SRV_SLOTS, *CB_SLOTS, *SAMPLER_SLOTS)}
SIGS.update({(CTX, MAP): "piiip", (CTX, UNMAP): "pi", (CTX, DISPATCH): "iii", (CTX, OM_BLEND): "ppi",
             (CTX, OM_DEPTH): "pi", (CTX, RS_STATE): "p", (CTX, RS_VIEWPORTS): "ip"})


def state_bytes(fields):
    s = bytearray(STATE_SIZE)
    struct.pack_into("<Q", s, 0x40B8, DEVICE)
    for offset, value in fields.items():
        if isinstance(value, bytes):
            s[offset:offset + len(value)] = value
        else:
            struct.pack_into("<Q", s, offset, value)
    return bytes(s)


def model(dumps=None, results=None, objects=0, kind="ID3D11State"):
    def apply(w):
        mdl = ComModel(SIGS, results, dumps)
        mdl.install(w.m)
        assert mdl.new(CTX) == DEVICE
        for _ in range(objects):
            mdl.new(kind)
        return mdl
    return apply


# ---- R_SetShaderTexture / R_SetBuffer ----------------------------------------------------------------------
def bind_inputs(table, other, view_offset):
    r = random.Random(table)
    out = []
    for _ in range(160):
        shader = r.choice([0, 1, 2, 3, 4, 5, 6, 1, 6, -1 & 0xFFFFFFFF])
        slot = r.choice([0, 1, 7, 31, 63, r.randrange(64)])
        resource = DATA + 0x100 * r.randrange(1, 8)
        index = ((shader - (1 << 32) if shader >> 31 else shader) * 0x40 + slot) * 8
        fields = {}
        if 0 <= table + index < STATE_SIZE - 0x100:
            fields[table + index] = r.choice([resource, resource, DATA + 0x900, 0])
            fields[other + index] = r.choice([0, DATA + 0xA00])

        def setup(w, resource=resource):
            model({(CTX, o): {2: 8} for o in SRV_SLOTS})(w)
            for i in range(1, 12):  # what each resource's view pointer field holds
                w.u64(DATA + 0x100 * i + view_offset, 0x5000 + i)

        out.append({"args": [state_bytes(fields), shader, slot, resource], "setup": setup})
    return out


# ---- R_SetConstantBuffer -----------------------------------------------------------------------------------
def constant_buffer_inputs():
    r = random.Random(0x141D7FFF0)
    out = []
    for _ in range(60):
        slot = r.choice([0, 1, 3, 8, 11, 13, r.randrange(1 << 32)])
        buffer = DATA + 0x40 * r.randrange(16)

        def setup(w, buffer=buffer):
            model({(CTX, o): {2: 8} for o in CB_SLOTS})(w)
            w.u64(buffer, 0xB0FF0000 + buffer)

        out.append({"args": [state_bytes({}), slot, buffer], "setup": setup})
    return out


# ---- R_FlushConstantBuffers --------------------------------------------------------------------------------
SIZES = (0, 3024, 944, 256, 144, 160, 1040, 240, 2016, 65520, 61152, 65472)


def flush_inputs(seed):
    r = random.Random(seed)
    out = []
    for _ in range(40):
        dirty = bytes(r.choice([0, 0, 1, 0x80]) for _ in range(12))
        fields = {0x5660: dirty}
        for i in range(12):
            fields[0x5600 + i * 8] = SCRATCH + 0x40000 + i * 0x10000
        fill = r.randrange(256)

        def setup(w, fill=fill):
            mapped = {}

            def on_map(call):
                va = call.model.alloc(b"\xEE" * 0x10000)
                mapped[call.arg(0)] = va
                call.write(call.arg(4), struct.pack("<QII", va, 0, 0))
                return 0

            def on_unmap(call):
                # everything the function copied into the mapping, by the buffer it mapped
                buffer = call.arg(0)
                kind, oid = call.model.objects[buffer]
                data = bytes(call.mu.mem_read(mapped[buffer], 0x10000))
                _MACHINES[id(call.mu)].observed.append(("mapped", oid, data))
                return 0

            model(results={(CTX, MAP): on_map, (CTX, UNMAP): on_unmap}, objects=12, kind="ID3D11Resource")(w)
            for i in range(12):
                w.u64(syms.va("dx_constantBuffers") + i * 8, OBJ(1 + i))
                w.write(SCRATCH + 0x40000 + i * 0x10000, bytes((fill + i + j) & 0xFF for j in range(256)) * 16)
            w.write(syms.static("gfx_d3d/r_init.cpp", "s_constantBufferSize"), struct.pack("<12I", *SIZES))

        out.append({"args": [state_bytes(fields)], "setup": setup})
    return out


# ---- dispatch ----------------------------------------------------------------------------------------------
SHADER = DATA + 0x2000


def dispatch_inputs(seed):
    r = random.Random(seed)
    out = []
    for _ in range(120):
        counts = [r.choice([0, 1, 7, 8, 64, 1920, 1080, 0xFFFFFFFF, 0xFFFFFFF9, r.randrange(1 << 32)]) for _ in range(3)]
        groups = [r.choice([1, 8, 8, 16, 64, 0, 0xFFFFFFFF, r.randrange(1, 1 << 16)]) for _ in range(3)]

        def setup(w, groups=groups):
            model()(w)
            w.write(SHADER + 0x18, struct.pack("<3I", *groups))

        out.append({"args": [state_bytes({0x1DD0: SHADER}), *counts], "setup": setup})
    return out


def record_flush(mu):
    _MACHINES[id(mu)].observed.append(("R_FlushConstantBuffers", bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RCX) + 0x1DD0, 8))))
    return None


# ---- sub_141D451F0 -----------------------------------------------------------------------------------------
def render_state_inputs():
    r = random.Random(0x141D451F0)
    out = []
    for _ in range(200):
        objs = [OBJ(i) for i in range(1, 7)] + [0]
        current = [r.choice(objs) for _ in range(3)]
        wanted = [r.choice([current[i], current[i], r.choice(objs)]) for i in range(3)]
        ref_now = r.choice([0, 1, 0x80, 0xFF, 0x100, 0xFFFFFF00])
        ref = r.choice([ref_now & 0xFF, 0, 1, 0xFF, r.randrange(256)])
        fields = {0x1D80: current[0], 0x1D88: current[1], 0x1D90: current[2],
                  0x80FC: struct.pack("<I", ref_now)}
        out.append({"args": [state_bytes(fields), *wanted, ref], "setup": lambda w: model(objects=6)(w)})
    return out


# ---- sub_141D4A790 -----------------------------------------------------------------------------------------
def viewport_inputs():
    r = random.Random(0x141D4A790)
    out = []
    values = [0, 1, 1920, 1080, 2560, 1440, -1, -4096, 0x7FFFFFFF, -0x80000000, 16777217]
    depths = [0.0, 1.0, 0.984375, 0.5, -0.0, float("nan"), 1e30]
    for _ in range(80):
        rect = struct.pack("<4i", *(r.choice(values) for _ in range(4)))
        out.append({"args": [DEVICE, rect, ("f", r.choice(depths)), ("f", r.choice(depths))],
                    "setup": lambda w: model({(CTX, RS_VIEWPORTS): {1: 24}})(w)})
    return out


# ---- one-call functions ------------------------------------------------------------------------------------
def unbind_inputs():
    r = random.Random(0x141DEFC00)
    return [{"args": [DEVICE, r.choice([0, 1, 5, 63, r.randrange(1 << 32)])],
             "setup": lambda w: model({(CTX, 0x218): {2: 8}})(w)} for _ in range(30)]


def all_buffers_inputs():
    def setup(seed):
        def apply(w):
            model({(CTX, o): {2: 96} for o in CB_SLOTS})(w)
            r = random.Random(seed)
            for i in range(12):
                w.u64(syms.va("dx_constantBuffers") + i * 8, r.choice([0, 0xC0DE0000 + i * 0x100 + seed]))
        return apply
    return [{"args": [DEVICE], "setup": setup(seed)} for seed in range(24)]


def sampler_inputs(offset):
    def setup(seed):
        def apply(w):
            model({(CTX, offset): {2: 128}}, objects=2)(w)
            w.u64(syms.va("dx_samplerStates") + 0x12 * 8, [OBJ(1), OBJ(2), 0][seed % 3])
        return apply
    return [{"args": [DEVICE], "setup": setup(seed)} for seed in range(24)]


def record_sampler(mu):
    _MACHINES[id(mu)].observed.append(("sub_141D4A500", mu.reg_read(UC_X86_REG_RCX) & 0xFFFF))
    return None


# ---- targets, scissor, streams -----------------------------------------------------------------------------
RS_SCISSOR, IA_VERTEX, OM_TARGETS, CLEAR_TARGET = 0x168, 0x90, 0x108, 0x190
SIGS.update({(CTX, RS_SCISSOR): "ip", (CTX, IA_VERTEX): "iippp", (CTX, OM_TARGETS): "ipp", (CTX, CLEAR_TARGET): "pp"})
TARGETS_OFFSET = 0x1000   # the target table, inside the exe's image table (writable data both builds share)


def targets_base():
    return syms.va("unk_150013CC0") + TARGETS_OFFSET


def write_targets(w, r, several, cleared=None):
    """Targets 0-7, each with surfaces 0-3 of random sizes; `several`: which targets have more than one surface."""
    base = targets_base()
    w.u64(syms.va("gfx_renderTargetState"), base)
    for t in range(8):
        w.write(base + t * 0xAE0 + 0xA8A, bytes([several[t]]))
        for surface in range(4):
            at = base + t * 0xAE0 + surface * 0x150
            w.write(at, struct.pack("<HH", r.choice([64, 1280, 1920, 8192, 0xFFFF]), r.choice([64, 720, 1080, 1])))
            w.write(at + 4, bytes([cleared[t][surface] if cleared else 0]))
            w.u64(at + 8, OBJ(1 + t * 4 + surface))


def scissor_inputs():
    r = random.Random(0x141DEE430)
    out = []
    for i in range(80):
        fields = {0x80B8: struct.pack("<I", r.choice([0, 1, 1, 0x100])),
                  0x80C0: struct.pack("<H", r.randrange(8)), 0x1D40: struct.pack("<I", r.randrange(4))}
        several = [r.choice([0, 1, 0x80]) for _ in range(8)]

        def setup(w, several=several, seed=i):
            model({(CTX, RS_SCISSOR): {1: 16}}, objects=32, kind="ID3D11View")(w)
            write_targets(w, random.Random(seed), several)

        out.append({"args": [state_bytes(fields)], "setup": setup})
    return out


def stream_inputs():
    r = random.Random(0x141DED680)
    out = []
    instance_buffer = 0x1D570000
    for _ in range(120):
        first = r.choice([-1, -1, 0, 0, 1, 2, -0x80000000])
        last = r.choice([first, first + 1, 2, 0]) if first >= 0 else r.choice([0, 2, -1])
        fields = {0x80F0: SCRATCH, 0x4100: r.choice([instance_buffer, instance_buffer, 0, 0x1D570008]),
                  0x4108: struct.pack("<II", r.choice([4, 4, 0, 8]), r.choice([0, 0, 4]))}
        for i in range(3):
            fields[0x40D0 + i * 8] = 0xBF000000 + i * 0x10
            fields[0x40E8 + i * 4] = struct.pack("<I", 12 + i * 8)
            fields[0x40F4 + i * 4] = struct.pack("<I", 0x100 * (i + 1))

        def setup(w):
            model({(CTX, IA_VERTEX): {2: 8, 3: 4, 4: 4}})(w)  # the first element: stream 15 passes one
            w.u64(SCRATCH + 0xF9520, instance_buffer)

        out.append({"args": [state_bytes(fields), first & 0xFFFFFFFF, last & 0xFFFFFFFF], "setup": setup})
    return out


def image_target_inputs():
    r = random.Random(0x141DEF480)
    out = []
    for _ in range(140):
        index = r.choice([0, 1, 7, 0x100, 0x200, 0x200, 0x201, 0x202, -1, -2, r.randrange(0x201)])
        inside = r.choice([0, 0, 0, 1, 0x177, 0xC0])
        has_view = r.choice([1, 1, 0])
        fields = {0x22C0: struct.pack("<I", 0x11111111), 0x80C0: struct.pack("<H", 0x2222),
                  0x80C4: 0x3333333333333333, 0x2300: struct.pack("<II", 0x4444, 0x5555)}

        size = struct.pack("<HH", r.choice([1920, 64, 0xFFFF]), r.choice([1080, 64, 0x8000]))

        def setup(w, index=index, has_view=has_view, size=size):
            model({(CTX, OM_TARGETS): {1: 8}}, objects=1, kind="ID3D11View")(w)
            table = syms.va("unk_150013CC0")
            if 0 <= index <= 0x200:
                w.u64(table + index * 0x178 + 0x168, OBJ(1) if has_view else 0)
                w.write(table + index * 0x178 + 0xC4, size)
                w.write(table + index * 0x178 + 0xC4 + 0x177, size[::-1])  # what a pointer inside the entry reads

        # run.py selects the build before it loads the tests, so the table's address is known here
        image = (syms.va("unk_150013CC0") + index * 0x178 + inside) & 0xFFFFFFFFFFFFFFFF
        out.append({"args": [state_bytes(fields), image], "setup": setup})
    return out


def multi_gpu_inputs():
    r = random.Random(0x141DEF570)
    out = []
    for i in range(120):
        gpus = r.choice([0, 1, 1, 2, 2, 2, 4, -1 & 0xFFFFFFFF])
        target = r.randrange(8)
        several = [r.choice([0, 1]) for _ in range(8)]
        cleared = [[r.choice([0, 0, 1]) for _ in range(4)] for _ in range(8)]
        fields = {0x1D40: struct.pack("<I", r.randrange(4))}

        def setup(w, gpus=gpus, several=several, cleared=cleared, seed=i):
            model({(CTX, CLEAR_TARGET): {1: 16}}, objects=32, kind="ID3D11View")(w)
            write_targets(w, random.Random(seed), several, cleared)
            w.u32(syms.va("dx_gpuCount"), gpus)

        out.append({"args": [state_bytes(fields), target | r.choice([0, 0x10000])], "setup": setup})
    return out


# ---- unbinding and the viewport/scissor flush --------------------------------------------------------------
IA_INDEX = 0x98
SIGS[(CTX, IA_INDEX)] = "pii"
SRV_DUMPS = {(CTX, o): {2: 8} for o in SRV_SLOTS}


def unbind_one_inputs(seed):
    r = random.Random(seed)
    return [{"args": [DEVICE, r.choice([0, 1, 63, r.randrange(1 << 32)])], "setup": lambda w: model(SRV_DUMPS)(w)}
            for _ in range(24)]


def random_bindings(r, table, density):
    """Some of the 7 x 64 entries of a binding table set."""
    fields = {}
    for shader in range(7):
        for slot in range(64):
            if r.random() < density:
                fields[table + (shader * 64 + slot) * 8] = 0x7E000000 + shader * 0x1000 + slot * 8
    return fields


def clear_bindings_inputs(seed, table):
    r = random.Random(seed)
    out = []
    for i in range(40):
        fields = random_bindings(r, table, r.choice([0.0, 0.02, 0.1, 0.6]))
        fields.update(random_bindings(r, 0x23F0 + 0x31F0 - table, 0.05))  # the other table: left alone
        if i % 8 == 7:
            fields[0x40B8] = 0  # no device: nothing happens
        out.append({"args": [state_bytes(fields)], "setup": lambda w: model(SRV_DUMPS)(w)})
    return out


def target_texture_inputs():
    r = random.Random(0x141DEE0A0)
    out = []
    for i in range(100):
        target, texture, surface = r.randrange(8), r.randrange(8), r.randrange(4)
        several = [r.choice([0, 1]) for _ in range(8)]
        has_texture = r.choice([1, 1, 1, 0])
        fields = {0x1D40: struct.pack("<I", surface)}
        used = surface if several[target] else 0
        address = syms.va("unk_150013CC0") + TARGETS_OFFSET + target * 0xAE0 + used * 0x150 + 0x60 + texture * 8
        for shader in range(7):
            for slot in range(64):
                roll = r.random()
                if roll < 0.04:
                    fields[0x23F0 + (shader * 64 + slot) * 8] = address
                elif roll < 0.08:
                    fields[0x23F0 + (shader * 64 + slot) * 8] = address + r.choice([8, -8, 0x150])

        def setup(w, several=several, seed=i, address=address, has_texture=has_texture):
            model(SRV_DUMPS, objects=32, kind="ID3D11View")(w)
            write_targets(w, random.Random(seed), several)
            w.u64(address, 0x5EED0000 if has_texture else 0)

        out.append({"args": [state_bytes(fields), target | r.choice([0, 0x10000]), texture | r.choice([0, 0x100])],
                    "setup": setup})
    return out


def reset_inputs():
    r = random.Random(0x141D4A9C0)
    out = []
    for _ in range(60):
        fields = random_bindings(r, 0x23F0, 0.03)
        fields.update(random_bindings(r, 0x31F0, 0.03))
        fields[0x8104] = bytes([r.choice([0, 1, 1, 0x80])])
        fields[0x40C0] = r.choice([0, 0x1DB00000])
        fields[0x4100] = 0x1111111111111111
        fields[0x4108] = 0x2222222222222222
        fields[0x1DD8] = struct.pack("<I", 0x33333333)
        enabled = r.choice([0, 1, 1])

        def setup(w, enabled=enabled):
            model(SRV_DUMPS)(w)
            w.write(syms.va("unk_1486F0DA7"), bytes([enabled]))

        out.append({"args": [state_bytes(fields)], "setup": setup})
    return out


RECT_VALUES = [0, 1, 64, 640, 1280, 1920, 1080, 8192, -1, -64, -100000, 0x7FFFFFFF, -0x80000000]


def viewport_constants_inputs():
    r = random.Random(0x141DEE500)
    out = []
    for _ in range(120):
        fields = {0x2300: struct.pack("<ii", r.choice([1920, 1280, 1, 0, -1, 3, 16777217]),
                                      r.choice([1080, 720, 1, 0, -7, 3])),
                  0x2308: bytes([1]), 0x20C2: struct.pack("<H", r.choice([0, 7, 0xFFFF])),
                  0x2114: struct.pack("<HH", r.choice([0, 0xFFFF]), r.choice([5, 0xFFFF])),
                  0x6A8: 0x4444444444444444, 0x6B8: 0x5555555555555555}
        rect = struct.pack("<4i", *(r.choice(RECT_VALUES) for _ in range(4)))
        out.append({"args": [state_bytes(fields), rect], "setup": lambda w: model()(w)})
    return out


def viewport_flush_inputs():
    r = random.Random(0x141DEE620)
    out = []
    depths = [0.0, 1.0, 0.984375, 0.5]
    for i in range(240):
        viewport = [r.choice([0, 0, 64, 1280, 1920, 1080, -8]) for _ in range(4)]
        whole = r.choice([0, 1, 1, 2])
        size = (r.choice([1920, 1280, 64]), r.choice([1080, 720, 64]))
        expected = [0, 0, *size] if whole == 1 else viewport
        sent = expected if r.random() < 0.4 else [r.choice([0, 1, 1920]) for _ in range(4)]
        scissor = [r.choice([0, 0, 10, 100, 2000, -5, -3000, 0x7FFFFFF0, -0x80000000]),
                   r.choice([0, 0, 10, 100, 2000, -5, -3000]),
                   r.choice([0, 1, 100, 640, 5000, -4, 0x7FFFFFF0]), r.choice([0, 1, 100, 360, 5000, -4])]
        target, surface = r.randrange(8), r.randrange(4)
        several = [r.choice([0, 1]) for _ in range(8)]
        fields = {0x22FC: bytes([whole]), 0x2300: struct.pack("<ii", *size),
                  0x22D8: struct.pack("<4i", *viewport), 0x8098: struct.pack("<4i", *sent),
                  0x5670: struct.pack("<ff", r.choice(depths), r.choice(depths)),
                  0x80BC: struct.pack("<I", r.choice([0, 1, 1, 1, 0x100])),
                  0x80B8: struct.pack("<I", r.choice([0, 1, 1])),
                  0x22E8: struct.pack("<4i", *scissor),
                  0x80C0: struct.pack("<H", target), 0x1D40: struct.pack("<I", surface)}
        # sometimes what was last sent is exactly what this call works out (so nothing is sent again)
        fields[0x80A8] = struct.pack("<4i", *(r.choice([0, 10, 100, 640, 360, 1]) for _ in range(4)))
        seed = i

        def setup(w, several=several, seed=seed):
            model({(CTX, RS_SCISSOR): {1: 16}, (CTX, RS_VIEWPORTS): {1: 24}}, objects=32, kind="ID3D11View")(w)
            write_targets(w, random.Random(seed), several)

        out.append({"args": [state_bytes(fields)], "setup": setup})
    return out + scissor_unchanged_inputs()


def scissor_unchanged_inputs():
    """Scissor rectangles inside the target with the sent record equal to them: no call to the device."""
    r = random.Random(0x141DEE621)
    out = []
    for i in range(40):
        x, y, width, height = r.choice([0, 4]), r.choice([0, 8]), r.choice([16, 32]), r.choice([16, 24])
        same = r.random() < 0.7
        fields = {0x22FC: bytes([1]), 0x2300: struct.pack("<ii", 64, 64), 0x8098: struct.pack("<4i", 0, 0, 64, 64),
                  0x80BC: struct.pack("<I", 1), 0x80B8: struct.pack("<I", r.choice([1, 1, 0])),
                  0x22E8: struct.pack("<4i", x, y, width, height),
                  0x80A8: struct.pack("<4i", x, y, width if same else width + 1, height),
                  0x80C0: struct.pack("<H", r.randrange(8))}

        def setup(w, seed=i):
            model({(CTX, RS_SCISSOR): {1: 16}, (CTX, RS_VIEWPORTS): {1: 24}}, objects=32, kind="ID3D11View")(w)
            write_targets(w, random.Random(1000 + seed), [0] * 8)

        out.append({"args": [state_bytes(fields)], "setup": setup})
    return out


# ---- render targets ----------------------------------------------------------------------------------------
OM_TARGETS_UAV = 0x110
SIGS[(CTX, OM_TARGETS_UAV)] = "ippiipp"
DEPTH_ARRAYS = SCRATCH + 0x80000   # per surface, 16 depth-view pointers


def surface_address(target, surface):
    return syms.va("unk_150013CC0") + TARGETS_OFFSET + target * 0xAE0 + surface * 0x150


def write_full_targets(w, seed, several, counts):
    """Targets 0-7 with everything the target setters read: sizes, eight colour views and sixteen depth views per
    surface (the depth views are model objects 1.., so they are compared by identity), the colour count."""
    r = random.Random(seed)
    w.u64(syms.va("gfx_renderTargetState"), targets_base())
    for t in range(8):
        w.write(targets_base() + t * 0xAE0 + 0xA8A, bytes([several[t]]))
        w.write(targets_base() + t * 0xAE0 + 0xA80, struct.pack("<H", counts[t]))
        for surface in range(4):
            at = surface_address(t, surface)
            index = t * 4 + surface
            w.write(at, struct.pack("<HH", r.choice([64, 1280, 1920, 4096]), r.choice([64, 720, 1080, 2160])))
            for view in range(8):
                w.u64(at + 8 + view * 8, 0xC0100000 + index * 0x100 + view)
            w.u64(at + 0x48, DEPTH_ARRAYS + index * 0x80)
            for slice_ in range(16):
                w.u64(DEPTH_ARRAYS + index * 0x80 + slice_ * 8, OBJ(1 + index * 16 + slice_))


def target_model(dumps):
    return model(dumps, objects=8 * 4 * 16, kind="ID3D11View")


def texture_unbind_inputs():
    r = random.Random(0x141DEEA80)
    out = []
    for i in range(60):
        texture = r.choice([0x7E000100, 0x7E000100, 0x7E000100, 0])
        fields = {}
        for shader in range(7):
            for slot in range(64):
                roll = r.random()
                if roll < 0.05:
                    fields[0x23F0 + (shader * 64 + slot) * 8] = 0x7E000100
                elif roll < (0.08 if texture else 0.95):
                    fields[0x23F0 + (shader * 64 + slot) * 8] = 0x7E000108
        out.append({"args": [state_bytes(fields), texture], "setup": lambda w: model(SRV_DUMPS)(w)})
    return out


def bound_target_textures(r, fields, target, several, surface, density):
    """Binds some of a target's textures (as 141DEEC00 looks for them) into random slots."""
    used = surface if several[target] else 0
    for shader in range(7):
        for slot in range(64):
            if r.random() < density:
                fields[0x23F0 + (shader * 64 + slot) * 8] = (
                    surface_address(target, used) + 0x60 + r.choice([0, 0, 2, 3, 4, 9, 1]) * 8)


def target_textures_inputs():
    r = random.Random(0x141DEEC00)
    out = []
    for i in range(80):
        target, surface = r.randrange(8), r.randrange(4)
        several = [r.choice([0, 1]) for _ in range(8)]
        counts = [r.choice([0, 1, 1, 2, 4, 8]) for _ in range(8)]
        fields = {0x1D40: struct.pack("<I", surface)}
        bound_target_textures(r, fields, target, several, surface, 0.06)

        def setup(w, seed=i, several=several, counts=counts):
            target_model(SRV_DUMPS)(w)
            write_full_targets(w, seed, several, counts)

        out.append({"args": [state_bytes(fields), target | r.choice([0, 0x10000])], "setup": setup})
    return out


def set_target_fields(r, target_now, surface):
    uavs = r.choice([0, 0, 0, 1, 2])
    fields = {0x80C0: struct.pack("<H", target_now), 0x1D40: struct.pack("<I", surface),
              0x80C8: struct.pack("<I", r.choice([0, 0, 1, 5])),
              0x3FF0: struct.pack("<II", r.choice([1, 2, 7]), uavs),
              0x4078: 0x0A000001, 0x4080: 0x0A000002,
              0x5670: struct.pack("<ff", r.choice([1.0, 0.5]), r.choice([0.0, 0.984375])),
              0x8098: struct.pack("<4i", 3, 4, 5, 6),
              0x80C4: struct.pack("<I", 0x77), 0x80D0: 0x1234567812345678, 0x22C0: struct.pack("<I", 9),
              0x22FC: bytes([7]), 0x2300: struct.pack("<II", 11, 12)}
    return fields


TARGET_DUMPS = {(CTX, OM_TARGETS): {1: 64}, (CTX, OM_TARGETS_UAV): {1: 64, 5: 16, 6: 16}, (CTX, RS_VIEWPORTS): {1: 24},
                **{(CTX, o): {2: 8} for o in SRV_SLOTS}}
SLICE_DUMPS = {**TARGET_DUMPS, (CTX, OM_TARGETS): {1: 8}, (CTX, OM_TARGETS_UAV): {1: 8, 5: 16, 6: 16}}


def set_target_inputs():
    r = random.Random(0x141DEECD0)
    out = []
    for i in range(200):
        target = r.choice([0, 0, 1, 2, 3, 4, 5, 6, 7])
        now = r.choice([target, 0, 1, 2, 3, 4, 5, 6, 7])
        surface = r.randrange(4)
        several = [r.choice([0, 1]) for _ in range(8)]
        counts = [r.choice([0, 1, 1, 2, 4, 8]) for _ in range(8)]
        fields = set_target_fields(r, now, surface)
        if r.random() < 0.15:
            fields[0x40B8] = 0
        bound_target_textures(r, fields, target, several, surface, 0.02)

        def setup(w, seed=i, several=several, counts=counts):
            target_model(TARGET_DUMPS)(w)
            write_full_targets(w, seed, several, counts)

        out.append({"args": [state_bytes(fields), target | r.choice([0, 0x10000])], "setup": setup})
    return out


def set_target_slice_inputs():
    r = random.Random(0x141DEEF70)
    out = []
    for i in range(200):
        target = r.randrange(8)
        now = r.choice([target, target, r.randrange(8)])
        slice_ = r.choice([0, 1, 2, 5, 6, 7, 8, 9, 15])
        surface = r.randrange(4)
        several = [r.choice([0, 1]) for _ in range(8)]
        counts = [r.choice([0, 1, 2, 8]) for _ in range(8)]
        fields = set_target_fields(r, now, surface)
        fields[0x80C8] = struct.pack("<I", r.choice([slice_, slice_, 0, 3]))

        def setup(w, seed=i, several=several, counts=counts):
            target_model(SLICE_DUMPS)(w)
            write_full_targets(w, seed, several, counts)

        out.append({"args": [state_bytes(fields), target | r.choice([0, 0x10000]), slice_], "setup": setup})
    return out


def target_group_inputs():
    r = random.Random(0x141DEF180)
    out = []
    for i in range(160):
        count = r.choice([0, 1, 1, 2, 3, 4, 8])
        depth = r.choice([0, 0, 1, 2, 5, 7])
        group = bytearray(0x2C)
        struct.pack_into("<H", group, 0, depth)
        for c in range(8):
            struct.pack_into("<HBB", group, 8 + c * 4, r.randrange(8), r.randrange(2, 10), r.randrange(256))
        struct.pack_into("<I", group, 0x28, count)
        surface = r.randrange(4)
        several = [r.choice([0, 1]) for _ in range(8)]
        fields = set_target_fields(r, r.randrange(8), surface)

        def setup(w, seed=i, several=several, count=count):
            dumps = {(CTX, RS_VIEWPORTS): {1: 24}}
            if count:  # only the views the function fills in: the rest of its array is whatever the stack held
                dumps[(CTX, OM_TARGETS)] = {1: 8 * count}
                dumps[(CTX, OM_TARGETS_UAV)] = {1: 8 * count, 5: 16, 6: 16}
            else:
                dumps[(CTX, OM_TARGETS_UAV)] = {5: 16, 6: 16}
            target_model(dumps)(w)
            write_full_targets(w, seed, several, [1] * 8)

        out.append({"args": [state_bytes(fields), bytes(group)], "setup": setup})
    return out


UAV_RESOURCES = SCRATCH + 0x90000   # sixteen resources: a texture's view at +0, a buffer's at +8


def uav_inputs():
    r = random.Random(0x141DEFA50)
    out = []
    for i in range(240):
        start = r.choice([0, 1, 2, 4, 7, 8, 9, 0xFFFFFFFF])
        count = r.choice([0, 1, 1, 2, 3, 8])
        bindings = bytearray(8 * 16)
        fields = set_target_fields(r, r.randrange(8), r.randrange(4))
        fields[0x80C8] = struct.pack("<I", r.randrange(16))
        same = r.random() < 0.45
        fields[0x3FF0] = struct.pack("<II", start if same else r.choice([start, 3]),
                                     (count if start + count <= 8 else 0) if same else r.choice([0, 1, 2, count]))
        for b in range(8):
            resource, kind = UAV_RESOURCES + r.randrange(16) * 0x10, r.choice([0, 1, 2])
            struct.pack_into("<QB", bindings, b * 16, resource, kind)
            bindings[b * 16 + 9:b * 16 + 16] = bytes(r.randrange(256) for _ in range(7))
            if same and r.random() < 0.9:
                fields[0x3FF8 + b * 16] = bytes(bindings[b * 16:b * 16 + 16])
            else:
                fields[0x3FF8 + b * 16] = struct.pack("<QQ", UAV_RESOURCES + r.randrange(16) * 0x10, r.choice([0, 1]))
        counts_kind = r.choice(["none", "none", "default", "given"])
        given = struct.pack("<8I", *(r.choice([0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0, 5]) for _ in range(8)))
        defaults = struct.pack("<8I", *([0xFFFFFFFF] * 8 if counts_kind != "default" else
                                        [r.choice([0xFFFFFFFF, 0]) for _ in range(8)]))
        several = [r.choice([0, 1]) for _ in range(8)]
        used = count if (start + count) & 0xFFFFFFFF <= 8 else 0

        def setup(w, seed=i, several=several, defaults=defaults, used=used):
            dumps = {(CTX, OM_TARGETS): {1: 64}}
            if used:
                dumps[(CTX, OM_TARGETS_UAV)] = {1: 64, 5: 8 * used, 6: 4 * used}
            target_model(dumps)(w)
            write_full_targets(w, seed, several, [seed % 9] * 8)
            w.write(syms.va("unk_1487D9AC0"), defaults)
            for n in range(16):
                w.u64(UAV_RESOURCES + n * 0x10, 0x7E700000 + n)
                w.u64(UAV_RESOURCES + n * 0x10 + 8, 0xB0F00000 + n)

        out.append({"args": [state_bytes(fields), start, count, bytes(bindings),
                             given if counts_kind == "given" else 0], "setup": setup})
    # The state already holds exactly this call, except for one thing (or nothing: then the device is not called).
    for i in range(90):
        start, count = r.choice([0, 1, 2]), r.choice([1, 2, 3])
        bindings = bytearray(8 * 16)
        fields = set_target_fields(r, r.randrange(8), r.randrange(4))
        fields[0x80C8] = struct.pack("<I", r.randrange(16))
        for b in range(8):
            struct.pack_into("<QB", bindings, b * 16, UAV_RESOURCES + r.randrange(16) * 0x10, r.choice([0, 1]))
            fields[0x3FF8 + b * 16] = bytes(bindings[b * 16:b * 16 + 16])
        vary = ("nothing", "start", "kind", "count")[i % 4]
        state_start, state_count = start, count
        if vary == "start":
            state_start = start + 1
        elif vary == "count":
            state_count = count + 1
        elif vary == "kind":
            at = 0x3FF8 + r.randrange(count) * 16
            entry = bytearray(fields[at])
            entry[8] ^= r.choice([1, 2, 0x80])
            fields[at] = bytes(entry)
        fields[0x3FF0] = struct.pack("<II", state_start, state_count)

        def setup(w, seed=i, used=count):
            target_model({(CTX, OM_TARGETS): {1: 64}, (CTX, OM_TARGETS_UAV): {1: 64, 5: 8 * used, 6: 4 * used}})(w)
            write_full_targets(w, 500 + seed, [0] * 8, [seed % 9] * 8)
            w.write(syms.va("unk_1487D9AC0"), struct.pack("<8I", *[0xFFFFFFFF] * 8))
            for n in range(16):
                w.u64(UAV_RESOURCES + n * 0x10, 0x7E700000 + n)
                w.u64(UAV_RESOURCES + n * 0x10 + 8, 0xB0F00000 + n)

        out.append({"args": [state_bytes(fields), start, count, bytes(bindings), 0], "setup": setup})
    return out


# ---- R_UpdateVertexDecl ------------------------------------------------------------------------------------
IA_LAYOUT = 0x88
SIGS[(CTX, IA_LAYOUT)] = "p"
PIPELINE = SCRATCH + 0xA0000


def record_com_error(mu):
    """Com_Error_(file, line, code, format, vertex type, type name, shader name, material name)."""
    from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RDX, UC_X86_REG_RSP
    m = _MACHINES[id(mu)]
    rsp = mu.reg_read(UC_X86_REG_RSP)
    arg = lambda i: struct.unpack("<Q", bytes(mu.mem_read(rsp + 8 + 8 * i, 8)))[0]  # noqa: E731
    m.observed.append(("Com_Error_", m.read_cstr(mu.reg_read(UC_X86_REG_RCX)), mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF,
                       mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF, m.read_cstr(mu.reg_read(UC_X86_REG_R9)),
                       arg(4) & 0xFFFFFFFF, m.read_cstr(arg(5)), m.read_cstr(arg(6)), m.read_cstr(arg(7))))
    return None


def vertex_decl_inputs():
    r = random.Random(0x141DE9B10)
    out = []
    for i in range(120):
        vertex_type = r.randrange(8)
        has_decl = r.choice([1, 1, 1, 0])
        has_layout = r.choice([1, 1, 0])
        pipeline_type = r.choice([1, 2, 3])
        current = r.choice([0, 1, 2])  # the state's layout: none, the right one, another

        def setup(w, vertex_type=vertex_type, has_decl=has_decl, has_layout=has_layout, pipeline_type=pipeline_type):
            model(objects=10, kind="ID3D11InputLayout")(w)
            decl = PIPELINE + 0x1000
            w.u32(PIPELINE, pipeline_type)
            w.u64(PIPELINE + 8, decl if has_decl else 0)
            for name, at, text in (("vs", 0x18, b"vs_lit\0"), ("tess", 0x30, b"vs_tessellated\0")):
                w.u64(PIPELINE + at, PIPELINE + 0x2000 + at)       # the shader
                w.u64(PIPELINE + 0x2000 + at, PIPELINE + 0x3000 + at)  # its name
                w.write(PIPELINE + 0x3000 + at, text)
            for t in range(8):
                w.u64(decl + 0x18 + t * 8, OBJ(1 + t) if (has_layout or t != vertex_type) else 0)
            w.u64(PIPELINE + 0x4000, PIPELINE + 0x4100)             # the material: its name
            w.write(PIPELINE + 0x4100, b"mc/mtl_test_material\0")

        layout_now = [0, OBJ(1 + vertex_type), OBJ(9)][current]
        fields = {0x1D78: PIPELINE, 0x1D60: PIPELINE + 0x4000, 0x40C8: struct.pack("<i", vertex_type),
                  0x4110: layout_now}
        out.append({"args": [state_bytes(fields)], "setup": setup})
    return out


# ---- R_SetShaderPipeline -----------------------------------------------------------------------------------
SHADER_METHODS = {0x48: "PS", 0x58: "VS", 0xB8: "GS", 0x1E0: "HS", 0x200: "DS"}
IA_TOPOLOGY = 0xC0
SIGS.update({(CTX, o): "ppi" for o in SHADER_METHODS})
SIGS[(CTX, IA_TOPOLOGY)] = "i"
SHADERS = SCRATCH + 0xB0000     # twelve shaders, 0x40 apart: the device's object at +0x10
MATERIAL = SCRATCH + 0xB8000
CONSTANTS = SCRATCH + 0xBC000   # the material's constant buffers, 0x80 apart: buffer at +0, slot at +0x40


def record_com_error_format(mu):
    from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RDX
    m = _MACHINES[id(mu)]
    m.observed.append(("Com_Error_", m.read_cstr(mu.reg_read(UC_X86_REG_RCX)), mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF,
                       mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF, m.read_cstr(mu.reg_read(UC_X86_REG_R9))))
    return None


def pipeline_inputs():
    r = random.Random(0x141DE9360)
    out = []
    offsets = {"vs": 0x18, "ps": 0x20, "gs": 0x28, "tvs": 0x30, "hs": 0x38, "ds": 0x40}
    cache = {"ps": 0x1DA0, "vs": 0x1DA8, "gs": 0x1DB0, "tvs": 0x1DB8, "hs": 0x1DC0, "ds": 0x1DC8}
    for i in range(400):
        kind = r.choice([1, 1, 2, 2, 3, 3, 4, 4, 0, 5])
        pipeline = bytearray(0x50)
        struct.pack_into("<i", pipeline, 0, kind)
        struct.pack_into("<I", pipeline, 0x10, r.choice([4, 5, 33, 34]))
        pipeline[0x4A] = r.randrange(6)
        fields = {0x1D60: r.choice([MATERIAL, MATERIAL, MATERIAL, 0]), 0x1D68: bytes([r.randrange(4)]),
                  0x1DD8: struct.pack("<i", r.choice([kind, kind, 1, 2, 3, 4, 0])),
                  0x1DDC: bytes(r.choice([0, 0, 1]) for _ in range(6))}
        for name, at in offsets.items():
            shader = r.choice([0, *(SHADERS + n * 0x40 for n in range(12))])
            struct.pack_into("<Q", pipeline, at, shader)
            # the state's last shader: the same (nothing to set), another, or none
            fields[cache[name]] = r.choice([shader, shader, SHADERS + r.randrange(12) * 0x40, 0])
        present = [r.random() < 0.7 for _ in range(48)]

        def setup(w, present=present):
            dumps = {(CTX, o): {2: 8} for o in CB_SLOTS}
            model(dumps, objects=12, kind="ID3D11Shader")(w)
            for n in range(12):
                w.u64(SHADERS + n * 0x40 + 0x10, OBJ(1 + n))
            for n in range(48):  # the material's table, from +0x30: 8 bytes an entry
                at = CONSTANTS + n * 0x80
                w.u64(MATERIAL + 0x30 + n * 8, at if present[n] else 0)
                w.u64(at, 0xCB000000 + n)
                w.u32(at + 0x40, (n * 5) % 14)

        out.append({"args": [state_bytes(fields), bytes(pipeline)], "setup": setup})
    return out


FLUSH = "?R_FlushConstantBuffers@@YAXPEAD@Z"
CASES = [
    {"symbol": "?R_SetShaderTexture@@YAXPEADW4MaterialShaderType@@IPEBX@Z", "ret": "void",
     "inputs": bind_inputs(0x23F0, 0x31F0, 0)},
    {"symbol": "?R_SetBuffer@@YAXPEADW4MaterialShaderType@@IPEBX@Z", "ret": "void",
     "inputs": bind_inputs(0x31F0, 0x23F0, 0x10)},
    {"symbol": "?R_SetConstantBuffer@@YAXPEADIPEBX@Z", "ret": "void", "inputs": constant_buffer_inputs()},
    {"symbol": FLUSH, "ret": "void", "inputs": flush_inputs(0x141DF1E00)},
    {"symbol": "?sub_141DF1D00@@YAXPEAD@Z", "ret": "void", "inputs": flush_inputs(0x141DF1D00)},
    {"symbol": "?R_DispatchComputeShader@@YAXPEADIII@Z", "ret": "void", "inputs": dispatch_inputs(0x141DED760),
     "fakes": {FLUSH: record_flush}},
    {"symbol": "?sub_141DED7F0@@YAXPEADIII@Z", "ret": "void", "inputs": dispatch_inputs(0x141DED7F0),
     "fakes": {FLUSH: record_flush}},
    {"symbol": "?sub_141D451F0@@YAXPEADPEAX11E@Z", "ret": "void", "inputs": render_state_inputs()},
    {"symbol": "?sub_141D4A790@@YAXPEAXPEBHMM@Z", "ret": "void", "inputs": viewport_inputs()},
    {"symbol": "?sub_141DEFC00@@YAXPEAXI@Z", "ret": "void", "inputs": unbind_inputs()},
    {"symbol": "?sub_141DAB1C0@@YAXPEAX@Z", "ret": "void", "inputs": all_buffers_inputs()},
    {"symbol": "?sub_141DECF50@@YAXPEAXI@Z", "ret": "void", "inputs": unbind_one_inputs(0x141DECF50)},
    {"symbol": "?sub_141DECF20@@YAXPEAXI@Z", "ret": "void", "inputs": unbind_one_inputs(0x141DECF20)},
    {"symbol": "?sub_141DEE880@@YAXPEAD@Z", "ret": "void", "inputs": clear_bindings_inputs(0x141DEE880, 0x23F0)},
    {"symbol": "?sub_141DEE310@@YAXPEAD@Z", "ret": "void", "inputs": clear_bindings_inputs(0x141DEE310, 0x31F0)},
    {"symbol": "?sub_141DEE0A0@@YAXPEADGE@Z", "ret": "void", "inputs": target_texture_inputs()},
    {"symbol": "?sub_141D4A9C0@@YAXPEAD@Z", "ret": "void", "inputs": reset_inputs()},
    {"symbol": "?sub_141DEE500@@YAXPEADPEBH@Z", "ret": "void", "inputs": viewport_constants_inputs()},
    {"symbol": "?sub_141DEE620@@YAXPEAD@Z", "ret": "void", "inputs": viewport_flush_inputs()},
    {"symbol": "?sub_141DEEA80@@YAXPEADPEBX@Z", "ret": "void", "inputs": texture_unbind_inputs()},
    {"symbol": "?sub_141DEEC00@@YAXPEADG@Z", "ret": "void", "inputs": target_textures_inputs()},
    {"symbol": "?sub_141DEECD0@@YAXPEADG@Z", "ret": "void", "inputs": set_target_inputs()},
    {"symbol": "?sub_141DEEF70@@YAXPEADGI@Z", "ret": "void", "inputs": set_target_slice_inputs()},
    {"symbol": "?sub_141DEF180@@YAXPEADPEBD@Z", "ret": "void", "inputs": target_group_inputs()},
    {"symbol": "?sub_141DEFA50@@YAXPEADIIPEBDPEBI@Z", "ret": "void", "inputs": uav_inputs()},
    {"symbol": "?R_UpdateVertexDecl@@YAXPEAD@Z", "ret": "void", "inputs": vertex_decl_inputs(),
     "fakes": {"Com_Error_": record_com_error}},
    {"symbol": "?R_SetShaderPipeline@@YAXPEADPEBD@Z", "ret": "void", "inputs": pipeline_inputs(),
     "fakes": {"Com_Error_": record_com_error_format}},
    {"symbol": "?sub_141DEE430@@YAXPEAD@Z", "ret": "void", "inputs": scissor_inputs()},
    {"symbol": "?sub_141DED680@@YAXPEADHH@Z", "ret": "void", "inputs": stream_inputs()},
    {"symbol": "?RB_SetImageRenderTarget@@YA_NPEADPEBD@Z", "ret": "char", "inputs": image_target_inputs()},
    {"symbol": "?RB_ClearRenderTargetForMultiGpu@@YAXPEADG@Z", "ret": "void", "inputs": multi_gpu_inputs()},
    *({"symbol": f"?{name}@@YAXPEAX@Z", "ret": "void", "inputs": sampler_inputs(offset),
       "fakes": {"sub_141D4A500": record_sampler}}
      for name, offset in (("sub_141DF0B10", 0x50), ("sub_141DF0BB0", 0xD0), ("sub_141DF0C50", 0x208),
                           ("sub_141DF1F00", 0x230))),
]
