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
    *({"symbol": f"?{name}@@YAXPEAX@Z", "ret": "void", "inputs": sampler_inputs(offset),
       "fakes": {"sub_141D4A500": record_sampler}}
      for name, offset in (("sub_141DF0B10", 0x50), ("sub_141DF0BB0", 0xD0), ("sub_141DF0C50", 0x208),
                           ("sub_141DF1F00", 0x230))),
]
