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
- R_SetStateInternal: each of the three objects and the stencil reference equal to or different from the state's.
- sub_141DE9BE0: all eight draw methods, with the draw's second states and the list's decal flag alone and together.
  Record the pipeline already stored at the first call, the states selected, the shaders and the arguments.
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
- R_FlushViewportAndScissorUnconditional: whole-target or rectangle viewports, already sent or not; scissors wanted or not, with negative
  origins, sizes that overflow when added, rectangles outside the target, and the sent record equal to the result.
- sub_141DEEA80: a texture bound in some slots of every shader type, and a null texture (every empty vertex, pixel
  and compute slot matches it and is unbound, as in the original).
- sub_141DEEC00: targets with 0-8 colour views; some of the target's textures bound in the state.
- RB_SetRenderTarget: every pair of current and new target including the same one and target 0, with and without a
  device, with 0-2 unordered-access views; the colour views are compared by content and the depth view by identity.
- RB_SetRenderTargetSlice: slices 0-15 (the colour view index stops at 7, the depth view index does not), the state already
  on that target and slice or not.
- RB_SetRenderTargetCombo: groups of 0-8 colour targets with and without a depth target; only the views the function fills
  in are compared (the rest of its array is uninitialised stack in the original).
- R_SetPixelShaderUAVs: start slots and counts inside and past the eight slots (including a start that wraps), bindings
  equal to or different from the state's, textures and buffers, initial counts given, defaulted, all -1 or not.
- R_UpdateVertexDecl: pipelines with and without a declaration, declarations with and without a layout for the
  vertex type, the state's layout already right or not, pipeline types 1-3 (type 2 names another shader); the
  error's file, line, code, format and four arguments are compared as values and strings.
- R_SetShaderPipeline: pipeline types 0-5 (0 and 5 are the error), each shader present or not and equal to the
  state's last one or not, the state's last pipeline type equal or not, materials with and without each constant
  buffer and no material; the shader objects are compared by identity, the constant buffers by content and slot.
- The mesh functions of r_meshdata.cpp: the device context is the model's, Map hands out memory and Unmap records
  everything in it, so what was uploaded is compared byte for byte, with the order of the calls and of the
  critical section's enter and leave. The mesh is passed as bytes and compared afterwards; its index and vertex
  memory is in the image, so what is written there is compared too. Quad corners include infinities and NaN.
  R_BeginUpdateBatchedQuadMesh: sixty cases each of room found at once, found after starting again, and never
  found (there the original returns a value it never set (B0062), so the return value is not compared).
- R_DrawQuadMesh / R_DrawBatchedQuadMesh: every callee is replaced by a recorder, so the order of the calls and
  what each is given are compared. RB_Set2D's stand-in swaps the state's technique in some cases (what follows must
  be read from the state), and the constant-buffer flush's clears the state's device (the draw must use the device
  read before it). Materials without an unlit technique, index buffers already set, quad counts that overflow.
- DrawMesh / FxLensFlaresManager::KickOffVisibilityQueries (effectscore/fx_lens_flares_manager.cpp): the view
  info is written into scratch memory; every callee is recorded as for the quad mesh draws, plus the UAV binds
  (each binding's pointer and flag) and the dvar, answered true for about half the inputs. The
  manager's material pointer is passed to DrawMesh by reference: the stand-in changes what it points at, so a
  second draw that reread it instead of the manager's field would be caught. The compute shader already bound
  and not, a clearing shader of null.
- R_CreateBufferEx: NVIDIA, AMD with and without the extension device, Intel; every usage (2 and 3 force the AMD
  transfer argument to 0); bind flags with and without unordered access; creation succeeding and failing (the
  error's text and arguments, and the HRESULT passed for its name, are compared); the buffer written back.
- sub_141D7EE20: each vendor path, both creations succeeding or failing separately; sizes including negative
  ones (the view's element count is the sign-extended size shifted right). Each creation's description and
  initial data, the memory-statistics calls and the view's description are recorded; the two globals compared.
- The seven shader program loaders (database/db_load.cpp): Load_Stream answers from a script, so each path is
  taken (header not loaded, bytecode pointer not loaded, no bytecode, no length); constants variants equal to the
  device's, different, and 1. What Load_Stream is asked, each Create*Shader call, and the program header, the
  shader object and the loader globals afterwards are compared (the load area is in the image).
- RB_SetForwardLightingConstants: every code texture, code buffer and sampler record starts random, so every store is compared;
  the effect-image callee snapshots them, which checks what was set before it. Scene target the one drawn to or
  not, read as colour or as an image; image-pool kinds on both sides of 3; sampler records holding the fixed
  states or not, for each of the four stages. The pool handle's generation always matches (B0074).
- Load_BuildVertexDecl: declarations of 0-9 inputs drawn from the destinations the exe's stream tables have,
  in order, out of order, and with one no table has; both kinds of shader object; no device. Each
  CreateInputLayout records its elements (semantic names as strings, since the "TEXCOORD" literal lives at
  different addresses in the exe and the DLL; every other field byte for byte), count and bytecode; the
  declaration is in the image, so its layouts and flag are compared.
- sub_141D4A500: every filter mode with every mip setting, address-mode combinations, both borders, values made
  already (nothing to do) and not, filter quality 0-2. The description handed to CreateSamplerState is compared
  byte for byte and the table of made states after the call.
- R_SetShaderConstantFromCode: plain code constants and matrix rows on both sides of 0xD5, every constant buffer,
  slots whose cache already holds the key and slots that differ from it in one bit (low, version-high, top);
  the cache and the buffers' data are in the image, so both are compared. Matrix row counts 1-4 and 255 (not 0,
  which loops over the 32-bit range, B0071).
- R_SetShaderTextureFromCode: code textures pointed at a render target (whole surface or one slice, targets with
  and without per-frame surfaces), at an image (either of its textures), at a texture, and at nothing (the error,
  with the exe's own table of names: indexes found in it, one with no live entry, and past its end).
- R_HW_CreateBlendState / DepthStencilState / RasterizerState: the exe's arrays of states made so far are
  filled with up to eight entries in the order the function keeps them; the state map asked for is one of them
  in the fields that count (and different everywhere else) or is new. The description handed to the device is
  recorded byte for byte (for blend states, only the targets the function fills in), and the arrays afterwards
  are compared, so where the new entry was sorted to is checked. The exe's own sort runs.
  RB_GfxStateMap_*Less: equal keys with different unused fields, then each word deciding the order in turn,
  in both directions, including values on opposite sides of the sign bit.
  sub_141DED880: every operation with factors inside and past the table. sub_141DEFC30: sorted and unsorted
  arrays under each of the three comparators.
- R_SetupDrawMethodArgs: argument lists of every type, sorted as the engine stores them and not (an unsorted
  list stops early), with unknown types, counts one short and one long; material textures and samplers found and
  not found (the entry after the table is then used, as in the original), replaceable textures with the
  replacement on and off, images using either of their textures, all eight shader types, code buffers set and
  not (the error's text and arguments are compared). The texture and buffer setters run for real.
- R_DrawTessTechnique: the tess vertices and count and the dynamic vertex buffer's state are written into the
  image, so the new `used` is compared with what was uploaded (recorded at Unmap) and where; callees recorded as
  for the quad mesh draws. Map giving no memory, with the buffer empty (no copy) and not (the original faults).
- sub_141D45910: lists of up to eight prepared draws in which the key, group or flags change part-way (each
  ends the run), list counts shorter than the list, start indexes at and past the end; every stream count
  including ones the function ignores; objects with and without the textures flag, with the state already
  holding some of the textures; direct and indirect draws. The constant-buffer flush's stand-in swaps the state's
  device, so which device each draw goes to is compared (the model has two).
- sub_141D45060 / sub_141D45120: each stream unchanged or differing in its buffer, offset or stride alone; the first
  and last changed stream passed on to 141DED680 are recorded.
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


# ---- R_SetStateInternal -----------------------------------------------------------------------------------------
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
    _MACHINES[id(mu)].observed.append(("?sub_141D4A500@@YAXG@Z", mu.reg_read(UC_X86_REG_RCX) & 0xFFFF))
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


# ---- vertex stream sources ---------------------------------------------------------------------------------
def record_streams(mu):
    from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_RDX
    _MACHINES[id(mu)].observed.append(("sub_141DED680", mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF,
                                       mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF))
    return None


def stream_fields(r, want):
    """The state's three streams: each as wanted (unchanged), or differing in one of buffer, offset, stride."""
    fields = {}
    for i, (buffer, offset, stride) in enumerate(want):
        vary = r.choice(["same", "same", "buffer", "offset", "stride"])
        fields[0x40D0 + i * 8] = buffer + (0x10 if vary == "buffer" else 0)
        fields[0x40F4 + i * 4] = struct.pack("<i", offset + (4 if vary == "offset" else 0))
        fields[0x40E8 + i * 4] = struct.pack("<i", stride + (4 if vary == "stride" else 0))
    return fields


def one_stream_inputs():
    r = random.Random(0x141D45060)
    out = []
    for _ in range(200):
        buffer, offset, stride = r.choice([0, 0x1DB00000, 0x1DB00040]), r.choice([0, 0, 64, 4096]), r.choice([0, 12, 32])
        fields = stream_fields(r, [(buffer, offset, stride), (0, 0, 0), (0, 0, 0)])
        out.append({"args": [state_bytes(fields), buffer, offset, stride], "setup": lambda w: model()(w)})
    return out


def three_stream_inputs():
    r = random.Random(0x141D45120)
    out = []
    for _ in range(240):
        want = [(r.choice([0, 0x1DB00000 + i * 0x100]), 0, r.choice([0, 12, 16, 32])) for i in range(3)]
        fields = stream_fields(r, want)
        junk = [r.randrange(1 << 64) for _ in range(3)]
        out.append({"args": [state_bytes(fields), want[0][0], junk[0], want[0][2], want[1][0], junk[1], want[1][2],
                             want[2][0], junk[2], want[2][2]], "setup": lambda w: model()(w)})
    return out


# ---- R_DrawQuadMesh / R_DrawBatchedQuadMesh ----------------------------------------------------------------
DRAW_INDEXED_INSTANCED = 0xA0
SIGS[(CTX, DRAW_INDEXED_INSTANCED)] = "iiiii"
TECHNIQUES = SCRATCH + 0xC0000   # two techniques 0x1000 apart; the pointer before each is what RB_Set2D swaps in
QUAD_MATERIAL = SCRATCH + 0xC4000


def quad_fakes():
    from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RDX, UC_X86_REG_RSP

    def reg(mu, r):
        return mu.reg_read(r)

    def stack(mu, i):
        return struct.unpack("<Q", bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RSP) + 8 + 8 * i, 8)))[0]

    def note(mu, *what):
        _MACHINES[id(mu)].observed.append(what)

    def state_field(mu, offset, size=8):
        return bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RCX) + offset, size))

    def set_2d(mu):
        # Records what the function stored first, then replaces the state's technique with the one the test put
        # before it (when there is one): everything after must come from the state, not from the material.
        state = mu.reg_read(UC_X86_REG_RCX)
        note(mu, "RB_Set2D", state_field(mu, 0x1D60), state_field(mu, 0x1D68, 1), state_field(mu, 0x1D70),
             state_field(mu, 0x40C8, 4))
        technique = struct.unpack("<Q", state_field(mu, 0x1D70))[0]
        other = struct.unpack("<Q", bytes(mu.mem_read(technique - 8, 8)))[0]
        if other:
            mu.mem_write(state + 0x1D70, struct.pack("<Q", other))
        return None

    def flush_viewport(mu):
        note(mu, "R_FlushViewportAndScissorUnconditional")
        return None

    def set_state(mu):
        note(mu, "R_SetStateInternal", state_field(mu, 0x1D78), reg(mu, UC_X86_REG_RDX), reg(mu, UC_X86_REG_R8),
             reg(mu, UC_X86_REG_R9), stack(mu, 4) & 0xFF)
        return None

    def set_pipeline(mu):
        note(mu, "R_SetShaderPipeline", reg(mu, UC_X86_REG_RDX))
        return None

    def set_arguments(mu):
        note(mu, "R_SetupDrawMethodArgs", reg(mu, UC_X86_REG_RDX) & 0xFF, reg(mu, UC_X86_REG_R8))
        return None

    def update_decl(mu):
        note(mu, "R_UpdateVertexDecl")
        return None

    def set_stream(mu):
        note(mu, "sub_141D45060", reg(mu, UC_X86_REG_RDX), reg(mu, UC_X86_REG_R8) & 0xFFFFFFFF,
             reg(mu, UC_X86_REG_R9) & 0xFFFFFFFF, state_field(mu, 0x40C0))
        return None

    def flush_constants(mu):
        # The device is read before this call: clear the state's pointer so a later read would fault.
        note(mu, "sub_141DF1D00")
        mu.mem_write(mu.reg_read(UC_X86_REG_RCX) + 0x40B8, bytes(8))
        return None

    return {"RB_Set2D": set_2d, "?R_FlushViewportAndScissorUnconditional@@YAXPEAD@Z": flush_viewport,
            "?R_SetStateInternal@@YAXPEADPEAX11E@Z": set_state, "?R_SetShaderPipeline@@YAXPEADPEBD@Z": set_pipeline,
            "?R_SetupDrawMethodArgs@@YAXPEADHPEBUMaterialShaderArgument@@@Z": set_arguments,
            "?R_UpdateVertexDecl@@YAXPEAD@Z": update_decl,
            "?sub_141D45060@@YAXPEADPEAXHH@Z": set_stream, "?sub_141DF1D00@@YAXPEAD@Z": flush_constants}


def technique_state_inputs():
    r = random.Random(0x141DE9BE0)
    out = []
    for method in range(8):
        state = state_bytes({0x1D70: TECHNIQUES, 0x1D78: 0x7779000, 0x1D98: bytes([method])})
        methods = r.randbytes(8 * 0x58)
        states = r.randbytes(0x70)

        def setup(w, methods=methods, states=states):
            w.write(TECHNIQUES + 8, methods)
            w.u64(TECHNIQUES + 0x2C8, TECHNIQUES + 0x800)
            w.write(TECHNIQUES + 0x800, states)

        for second in (0, 1, 0x100):
            for decal in (0, 1, 0x80000000):
                out.append({"args": [state, second, decal], "setup": setup})
    return out


def quad_mesh_inputs(seed, batched):
    r = random.Random(seed)
    out = []
    for _ in range(200):
        has_technique = r.random() < 0.85
        swapped = r.random() < 0.4          # RB_Set2D leaves another technique in the state
        index_buffer = r.choice([0x1B000000, 0x1B000040, 0])
        mesh = bytearray(0x38)
        struct.pack_into("<IIQQiiQQI", mesh, 0, r.randrange(1 << 16), r.randrange(1 << 16), index_buffer,
                         0x1AD00000, r.randrange(1 << 16), r.randrange(1 << 16), r.choice([0x1BB00000, 0]),
                         0x1AE00000, r.choice([32, 44, 0x80000020]))
        fields = {0x1D98: bytes([r.randrange(4)]), 0x2308: bytes([r.choice([0, 0, 1, 2])]),
                  0x40C0: r.choice([index_buffer, index_buffer, 0x1B000080]),
                  0x40C8: struct.pack("<i", r.randrange(8)), 0x1D68: bytes([r.randrange(40)]),
                  0x1D70: 0x7777000, 0x1D60: 0x7778000, 0x1D78: 0x7779000}
        maps = [bytes(r.randrange(256) for _ in range(0x60)) for _ in range(2)]
        arguments = [bytes(r.randrange(256) for _ in range(4 * 0x58)) for _ in range(2)]

        def setup(w, has_technique=has_technique, swapped=swapped, maps=maps, arguments=arguments):
            model()(w)
            w.u64(QUAD_MATERIAL + 0x278, QUAD_MATERIAL + 0x1000)             # the technique set
            for t in range(8):                                               # its techniques: only type 5 is ours
                w.u64(QUAD_MATERIAL + 0x1000 + 0x10 + t * 8, TECHNIQUES + 0x3000 + t * 0x100)
            w.u64(QUAD_MATERIAL + 0x1000 + 0x38, TECHNIQUES if has_technique else 0)
            w.u64(TECHNIQUES - 8, TECHNIQUES + 0x1000 if swapped else 0)
            w.u64(TECHNIQUES + 0x1000 - 8, 0)
            for n in range(2):
                technique = TECHNIQUES + n * 0x1000
                w.write(technique + 8, arguments[n])                         # four draw methods of 0x58 bytes
                w.u64(technique + 0x2C8, technique + 0x800)
                w.write(technique + 0x800, maps[n])

        args = [state_bytes(fields), QUAD_MATERIAL, bytes(mesh)]
        if batched:
            args += [r.choice([0, 1, 7, 0x400, 0x2AAAAAAB, 0xFFFFFFFF]), r.choice([0, 1, 5, 0x3FF, 0x80000000])]
        out.append({"args": args, "setup": setup})
    return out


# ---- the rest of r_meshdata.cpp: mapping, uploading and writing quad meshes ---------------------------------
MESH_INDICES = 0x8000    # into the image's memory (see mesh_memory), so what is written there is compared
MESH_VERTS = 0x20000
FLOATS = [0.0, 1.0, -1.0, 0.5, 640.0, 1280.0, 719.5, 1e-30, 3.0e38, float("inf"), float("-inf"), float("nan")]
NANS = [0x7FC00001, 0xFFC12345, 0x7FA00000]  # as bits: which of two NaNs a sum keeps shows the order of its operands


def mesh_memory():
    return syms.va("unk_150013CC0") + 0x1000


def mesh_bytes(index_count=0, total_indices=0, ib=0, indices=0, used=0, total=0, vb=0, verts=0, vert_size=32):
    return struct.pack("<IIQQiiQQI4x", index_count & 0xFFFFFFFF, total_indices & 0xFFFFFFFF, ib, indices, used, total,
                       vb, verts, vert_size & 0xFFFFFFFF)


def mesh_model(index_data=None, null_map=False, map_at=None):
    """The device context as dx_context, with two buffers (OBJ(1) indices, OBJ(2) vertices). Map hands out 0x30000
    bytes of 0xEE; Unmap records everything in the mapping. Entering and leaving critical sections is recorded."""
    def setup(w):
        mapped = {}

        def on_map(call):
            va = 0 if null_map else call.model.alloc(b"\xEE" * 0x30000)
            mapped[call.arg(0)] = va
            if map_at is not None:   # an address of the test's choosing (nothing is recorded at Unmap)
                va, mapped[call.arg(0)] = map_at, 0
            call.write(call.arg(4), struct.pack("<QII", va, 0, 0))
            return 0

        def on_unmap(call):
            buffer = call.arg(0)
            if mapped.get(buffer):
                oid = call.model.objects.get(buffer, (None, buffer))[1]
                _MACHINES[id(call.mu)].observed.append(("mapped", oid, bytes(call.mu.mem_read(mapped[buffer], 0x30000))))
            return 0

        model(results={(CTX, MAP): on_map, (CTX, UNMAP): on_unmap}, objects=2, kind="ID3D11Resource")(w)
        w.u64(syms.va("dx_context"), DEVICE)
        if index_data is not None:
            w.write(mesh_memory() + MESH_INDICES, index_data)
    return setup


def lock_fakes():
    def note(what):
        def fake(mu):
            _MACHINES[id(mu)].observed.append((what, mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF))
            return None
        return fake
    return {"Sys_EnterCriticalSection": note("enter"), "Sys_LeaveCriticalSection": note("leave")}


def map_verts_inputs():
    r = random.Random(0x141DC63A0)
    return [{"args": [mesh_bytes(r.randrange(100), r.randrange(100), OBJ(1), 0x1111, r.choice([0, 0, 1, 0x80, -4]),
                                 r.randrange(1 << 20), OBJ(2), r.choice([0, 0x2222]))],
             "setup": mesh_model()} for _ in range(40)]


def unmap_verts_inputs():
    r = random.Random(0x141DC64A0)
    return [{"args": [mesh_bytes(r.randrange(100), r.randrange(100), OBJ(1), 0x1111, r.randrange(1 << 16),
                                 r.randrange(1 << 20), OBJ(2), r.choice([0, 0x2222, 1 << 40]))],
             "setup": mesh_model()} for _ in range(40)]


def upload_inputs(seed, with_verts):
    r = random.Random(seed)
    out = []
    for _ in range(120):
        index_data = bytes(r.randrange(256) for _ in range(0x1000))
        vert_data = bytes(r.randrange(256) for _ in range(0x1000))
        count, total = r.choice([0, 1, 6, 0x300, 0x7FF]), r.choice([0, 1, 6, 0x300, 0x7FF, 0xFFFFFFFF])
        used, limit = r.choice([0, 1, 0x80, 0xFFF]), r.choice([0, 1, 0x80, 0xFFF, 0x7FFFFFFF])
        ib = r.choice([OBJ(1), OBJ(1), OBJ(1), 0]) if with_verts else OBJ(1)
        vb = r.choice([OBJ(2), OBJ(2), OBJ(2), 0])
        base = mesh_model(index_data)

        def setup(w, base=base, vert_data=vert_data):
            base(w)
            w.write(mesh_memory() + MESH_VERTS, vert_data)

        mesh = mesh_bytes(count, total, ib, mesh_memory() + MESH_INDICES, used, limit, vb, mesh_memory() + MESH_VERTS)
        out.append({"args": [mesh, r.choice([0, 1, 0, 1, 2, 0xFF])], "setup": setup})
    return out


def quad_floats(r, i=99):
    if i < 24:  # the first cases: every value a NaN, each different from the others where it can be
        return [("f", struct.unpack("<f", struct.pack("<I", r.choice(NANS) ^ (n << 4)))[0]) for n in range(8)]
    return [("f", r.choice(FLOATS + [r.uniform(-2000, 2000)] * 12)) for _ in range(8)]


def set_quad_inputs():
    r = random.Random(0x141DC66A0)
    out = []
    for i in range(120):
        mesh = mesh_bytes(r.randrange(100), r.choice([0, 3, 6, 6, 100]), OBJ(1), mesh_memory() + MESH_INDICES,
                          r.choice([0, 0x80]), 0x80, OBJ(2), r.choice([0, 0x2222]))
        out.append({"args": [mesh, *quad_floats(r, i)], "setup": mesh_model(bytes(0x40))})
    return out


def init_batched_inputs():
    r = random.Random(0x141DC6A50)
    out = []
    for _ in range(12):
        mesh = mesh_bytes(r.randrange(100), r.choice([0, 6, 0x17FF, 0x1800, 0x1800, 0x4000]), OBJ(1),
                          mesh_memory() + MESH_INDICES, r.choice([0, 0x80]), 0x20000, OBJ(2), 0)
        out.append({"args": [mesh], "setup": mesh_model(b"\xAA" * 0x3100)})
    return out


def begin_update_inputs():
    """Room found at once, found after starting the mesh again, and never found (the function then returns a value
    it never set, so only what it did is compared)."""
    def s32(v):
        v &= 0xFFFFFFFF
        return v - (1 << 32) if v & 0x80000000 else v

    r = random.Random(0x141DC6C60)
    out = []
    kinds = {"first": 0, "second": 0, "never": 0}
    while min(kinds.values()) < 60:
        vert_size = r.choice([32, 32, 32, 44, 1, 12])
        total = r.choice([0x80, 0x1000, 0x20000, 0, 0x7FFFFFFF])
        used = r.choice([0, 0x80, total, max(total - 0x80, 0), total // 2, 0x20000, -0x80, -0x7FFFFF00])
        count = r.choice([0, 1, 2, 3, 8, 0x400, 0x401, 0x1000, -1, 0x2000000])
        size = s32(count * vert_size * 4)
        null_map = r.random() < 0.15  # Map gives no memory: nothing can be reserved
        kind = "never" if null_map else "first" if s32(used + size) <= total else "second" if size <= total else "never"
        if kinds[kind] >= 60:
            continue
        kinds[kind] += 1
        mesh = mesh_bytes(r.randrange(1, 100), 0x1800, OBJ(1), 0x1111, used, total, OBJ(2), 0, vert_size)
        inp = {"args": [mesh, count & 0xFFFFFFFF], "setup": mesh_model(null_map=null_map)}
        if kind == "never":
            inp["ret"] = "void"
        out.append(inp)
    return out


def update_batched_inputs():
    r = random.Random(0x141DC6D10)
    out = []
    for i in range(120):
        mesh = mesh_bytes(r.randrange(100), 0x1800, OBJ(1), 0x1111, 0x200, 0x20000, OBJ(2),
                          mesh_memory() + MESH_VERTS)
        # 0x40000001 and 0x80000002: the vertex index (quad * 4) is 32 bits wide before it is widened
        quad = r.choice([0, 1, 2, 7, 0x3FF, 0xFFFFFFFF, 0xFFFFFFF0, 0x40000001, 0x80000002])
        out.append({"args": [mesh, quad, *quad_floats(r, i)],
                    "setup": mesh_model()})
    return out


# ---- state objects: R_HW_CreateBlendState / DepthStencilState / RasterizerState ---------------------------
DEVICE_KIND = "ID3D11Device"
CREATE_BLEND, CREATE_DEPTH, CREATE_RASTER = 0xA0, 0xA8, 0xB0
SIGS.update({(DEVICE_KIND, o): "pp" for o in (CREATE_BLEND, CREATE_DEPTH, CREATE_RASTER)})
BLEND_BITS = [0, 0x00000040, 0x0F0002A4 | (5 << 2), 0x0F2A2A94, 0x0FFFFFFF, 0x0F020000, 0x031C0180, 0xFFFFFFFF]


def state_map(blend=(0,) * 8, depth=0, front=0, back=0, flags=0, filler=0):
    return struct.pack("<8I4I", *blend, depth, front, back, flags) + bytes([filler]) * 0x40


def state_model(described):
    """dx_device as the model's device. Each Create*State records the bytes of its description that the function
    sets (described(call) picks them out) and hands back a pointer that tells which call made it."""
    def setup(w):
        made = [0]

        def create(call):
            made[0] += 1
            _MACHINES[id(call.mu)].observed.append(("described", described(call)))
            call.write(call.arg(1), struct.pack("<Q", 0x5B500000 + made[0] * 0x10))
            return 0

        mdl = ComModel(SIGS, {(DEVICE_KIND, o): create for o in (CREATE_BLEND, CREATE_DEPTH, CREATE_RASTER)})
        mdl.install(w.m)
        w.u64(syms.va("dx_device"), mdl.new(DEVICE_KIND))
    return setup


def blend_described(call):
    # eight targets when the description says so, else the first; a target's last three bytes are padding
    head = bytes(call.mu.mem_read(call.arg(0), 8))
    targets = 8 if struct.unpack("<II", head)[1] else 1
    return head + b"".join(bytes(call.mu.mem_read(call.arg(0) + 8 + t * 0x20, 0x1D)) for t in range(targets))


def state_inputs(seed, table, count_name, key, random_map, described, extra=()):
    """Arrays of 0-8 state maps sorted the way the function keeps them, and a state map that is one of them in the
    fields that matter (with everything else different), or is not."""
    r = random.Random(seed)
    out = []
    for _ in range(160):
        entries = sorted((random_map(r) for _ in range(r.choice([0, 1, 2, 5, 8]))), key=key)
        if r.random() < 0.15:
            r.shuffle(entries)   # not how the function leaves them: what it does with an entry out of order
        if entries and r.random() < 0.5:
            fields = dict(random_map.fields(r.choice(entries)), filler=r.randrange(256))
            wanted = state_map(**random_map.same_key(r, fields))
        else:
            wanted = getattr(random_map, "fresh", random_map)(r)
        objects = [0x5B400000 + i * 0x10 for i in range(len(entries))]
        base = state_model(described)

        def setup(w, base=base, entries=entries, objects=objects):
            base(w)
            w.u32(syms.va(count_name), len(entries))
            for i, e in enumerate(entries):
                at = syms.va(table) + i * 0x70
                w.write(at, e)
                for offset in (0x38, 0x40, 0x58):   # each array keeps its own object; the others differ
                    w.u64(at + offset, objects[i] + offset)

        out.append({"args": [wanted, *(r.choice(e) for e in extra)], "setup": setup})
    return out


def _fields(packed):
    v = struct.unpack("<12I", packed[:0x30])
    return {"blend": v[:8], "depth": v[8], "front": v[9], "back": v[10], "flags": v[11]}


def random_blend_map(r):
    return state_map(blend=[r.choice(BLEND_BITS) for _ in range(8)], depth=r.randrange(1 << 32),
                     front=r.randrange(1 << 32), back=r.randrange(1 << 32), flags=r.choice([0, 1, 0x2A, 0x2B]),
                     filler=r.randrange(256))


def blend_key(packed):
    f = _fields(packed)
    return (f["flags"] & 1, f["blend"][:8 if f["flags"] & 1 else 1])


def _blend_same(r, f):   # the same blend state: the flag bit and the targets that count
    separate = f["flags"] & 1
    blend = list(f["blend"]) if separate else [f["blend"][0]] + [r.choice(BLEND_BITS) for _ in range(7)]
    return dict(f, blend=blend, depth=r.randrange(1 << 32), flags=separate | r.choice([0, 0x2A, 0x7FFFFFFE]))


random_blend_map.fields, random_blend_map.same_key = _fields, _blend_same
DEPTH_BITS = [0, 1, 0x5, 0xB, 0xF, 0x9, 0xFFFFFFFF, 0x10]
STENCIL_BITS = [0, 1, 0x1FE001, 0xFFFFFFFF, 0xFFE01FFE] + [random.Random(7).randrange(1 << 13) for _ in range(1)] + [
    random.Random(n).randrange(1 << 21) | (n & 1) for n in range(40)]


def random_depth_map(r):
    return state_map(blend=[r.randrange(1 << 32) for _ in range(8)], depth=r.choice(DEPTH_BITS),
                     front=r.choice(STENCIL_BITS), back=r.choice(STENCIL_BITS), flags=r.randrange(1 << 32),
                     filler=r.randrange(256))


def depth_key(packed):
    f = _fields(packed)
    return (f["depth"], f["front"], f["back"])


def stored_depth_map(r):   # as the function stores them: the mask bits set
    f = _fields(random_depth_map(r))
    return state_map(**dict(f, front=f["front"] | 0x1FE000, back=f["back"] | 0x1FE000), filler=r.randrange(256))


def _depth_same(r, f):     # the same but for the stencil mask bits, which the key ignores
    return dict(f, blend=[r.randrange(1 << 32) for _ in range(8)], flags=r.randrange(1 << 32),
                front=f["front"] & ~(r.choice([0, 0x1FE000, 0x2000])), back=f["back"] & ~(r.choice([0, 0x1FE000, 0x100000])))


stored_depth_map.fields, stored_depth_map.same_key, stored_depth_map.fresh = _fields, _depth_same, random_depth_map
RASTER_FLAGS = [0, 2, 4, 6, 8, 0x10, 0x18, 0x20, 0x3E, 0x80, 0xFFFFFF80]


def stored_raster_map(r):  # as stored: bit 0 clear, bit 6 the depth-clip choice
    return state_map(blend=[r.randrange(1 << 32) for _ in range(8)], depth=r.randrange(1 << 32),
                     flags=(r.choice(RASTER_FLAGS) & ~0x41) | r.choice([0, 0x40]), filler=r.randrange(256))


def _raster_same(r, f):    # the same flags; bits 0 and 6 of what is passed do not count
    return dict(f, blend=[r.randrange(1 << 32) for _ in range(8)], flags=f["flags"] ^ r.choice([0, 1, 0x40, 0x41]))


stored_raster_map.fields, stored_raster_map.same_key = _fields, _raster_same


def blend_target_inputs():
    r = random.Random(0x141DED880)
    values = BLEND_BITS + [r.randrange(1 << 32) for _ in range(200)] + [op << 6 | f << 2 | f2 << 9 for op in range(8)
                                                                        for f in (0, 5, 11, 12, 15) for f2 in (0, 6, 15)]
    return [[r.randrange(1 << 64), struct.pack("<I", v), b"\xEE" * 0x20] for v in values]


def state_less_inputs(words, separate=None):
    """The u32 indices of a key, in order. Leave everything outside the common prefix independent."""
    r = random.Random(0x141DC57D0)
    out = []
    pairs = [(0, 1), (0, 0x40), (0, 0x2000), (0x7FFFFFFF, 0x80000000), (0, 0xFFFFFFFF)]
    for prefix in range(len(words) + 1):
        for lo, hi in pairs:
            a, b = [[r.getrandbits(32) for _ in range(28)] for _ in range(2)]
            if separate is not None:
                a[11] = (a[11] & ~1) | separate
                b[11] = (b[11] & ~1) | separate
            for index in words[:prefix]:
                b[index] = a[index]
            if prefix < len(words):
                a[words[prefix]], b[words[prefix]] = lo, hi
            left, right = struct.pack("<28I", *a), struct.pack("<28I", *b)
            out.extend(([left, right], [right, left]))
    return out


def blend_less_inputs():
    shared = state_map(flags=0xFFFFFFFE, blend=[0xFFFFFFFF] * 8)
    separate = state_map(flags=1)
    return [[shared, separate], [separate, shared]] + state_less_inputs([0], 0) + state_less_inputs(range(8), 1)


def lower_bound_inputs():
    r = random.Random(0x141DEFC30)
    out = []
    for name, make, key in (("RB_GfxStateMap_BlendStateLess", random_blend_map, blend_key),
                            ("RB_GfxStateMap_DepthStencilStateLess", stored_depth_map, depth_key),
                            ("RB_GfxStateMap_PrimitiveStateLess", stored_raster_map, lambda p: _fields(p)["flags"])):
        for _ in range(40):
            entries = [make(r) for _ in range(r.choice([0, 1, 2, 3, 7, 16]))]
            if r.random() < 0.85:
                entries.sort(key=key)
            value = r.choice(entries) if entries and r.random() < 0.5 else make(r)

            def setup(w, entries=entries):
                for i, e in enumerate(entries):
                    w.write(mesh_memory() + i * 0x70, e)

            out.append({"args": [mesh_memory(), mesh_memory() + len(entries) * 0x70, value, syms.va(name)],
                        "setup": setup})
    return out


# ---- effectscore/fx_lens_flares_manager.cpp: DrawMesh and KickOffVisibilityQueries ------------------------
CS_SET_UAVS, CS_SET_SHADER = 0x220, 0x228
SIGS[(CTX, CS_SET_UAVS)] = "iipp"
SIGS[(CTX, CS_SET_SHADER)] = "ppi"
VIEW_INFO = SCRATCH + 0x30000        # what is read: +0x398, +0x1008..+0x1418, +0xB0DB4, +0xB0DFC
FLARE_MANAGER = SCRATCH + 0x8000     # its fields at +0xA000..+0xA050 are compared after the call
CLEAR_SHADER = SCRATCH + 0x6000


def dvar_answer(value):
    from unicorn.x86_const import UC_X86_REG_RCX

    def get_bool(mu):
        _MACHINES[id(mu)].observed.append(("Dvar_GetBool", mu.reg_read(UC_X86_REG_RCX)))
        return value
    return {"?Dvar_GetBool@@YA_NPEBUdvar_t@@@Z": get_bool}


def flare_fakes():
    from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RDX, UC_X86_REG_RSP

    def note(mu, *what):
        _MACHINES[id(mu)].observed.append(what)

    def stack(mu, i):
        return struct.unpack("<Q", bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RSP) + 8 + 8 * i, 8)))[0]

    def set_uavs(mu):
        # each binding: the pointer and the texture flag (the seven bytes after the flag are padding nobody reads)
        bindings, counts = mu.reg_read(UC_X86_REG_R9), stack(mu, 4)
        count = mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF
        entries = [bytes(mu.mem_read(bindings + i * 16, 9)) for i in range(count)] if bindings else None
        note(mu, "R_SetPixelShaderUAVs", mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF, count, bindings != 0, entries,
             counts)
        return None

    fakes = quad_fakes()
    flush = fakes["?sub_141DF1D00@@YAXPEAD@Z"]

    def flush_and_scribble(mu):
        # in the game, binding the code textures can change the control's last field; the clean-up must reset it
        mu.mem_write(mu.reg_read(UC_X86_REG_RCX) + 0x17A0 + 0x1A * 12 + 8, b"\x55" * 4)
        return flush(mu)

    fakes["?sub_141DF1D00@@YAXPEAD@Z"] = flush_and_scribble
    fakes["R_Set3D"] = fakes.pop("RB_Set2D")
    fakes["?R_SetPixelShaderUAVs@@YAXPEADIIPEBDPEBI@Z"] = set_uavs
    return fakes


def flare_mesh(r):
    return mesh_bytes(r.choice([0, 6, 36, 0xFFFFFFFF]), 0x100, r.choice([0x1B000000, 0x1B000040]), 0x1111, 0x80, 0x1000,
                      r.choice([0x1BB00000, 0]), 0x2222, r.choice([32, 16]))


def flare_view(w, r_values):
    alpha, depth, constant, sources = r_values
    w.write(VIEW_INFO + 0xB0DFC, struct.pack("<H", alpha))
    w.write(VIEW_INFO + 0xB0DB4, struct.pack("<H", depth))
    w.write(VIEW_INFO + 0x398, constant)
    w.u32(VIEW_INFO + 0x1414, len(sources))
    for i, src in enumerate(sources):
        w.write(VIEW_INFO + 0x1008 + i * 0x34, src)


def flare_view_values(r):
    sources = [struct.pack("<III", r.randrange(1 << 32), r.randrange(1 << 32), r.randrange(1 << 32))
               + bytes([r.choice([0, 1, 0x80]), r.choice([0, 1, 2])]) for _ in range(r.choice([0, 1, 2, 5]))]
    return (r.randrange(1 << 16), r.randrange(1 << 16), struct.pack("<I", r.choice([0, 0x3F800000, 0x7FC00001,
                                                                                    r.randrange(1 << 32)])), sources)


def flare_technique_setup(w, has_technique, swapped, maps, methods):
    w.u64(QUAD_MATERIAL + 0x278, QUAD_MATERIAL + 0x1000)
    for t in range(8):
        w.u64(QUAD_MATERIAL + 0x1000 + 0x10 + t * 8, TECHNIQUES + 0x3000 + t * 0x100)
    w.u64(QUAD_MATERIAL + 0x1000 + 0x38, TECHNIQUES if has_technique else 0)
    w.u64(TECHNIQUES - 8, TECHNIQUES + 0x1000 if swapped else 0)
    w.u64(TECHNIQUES + 0x1000 - 8, 0)
    for n in range(2):
        technique = TECHNIQUES + n * 0x1000
        w.write(technique + 8, methods[n])
        w.u64(technique + 0x2C8, technique + 0x800)
        w.write(technique + 0x800, maps[n])


def draw_mesh_inputs():
    r = random.Random(0x141582210)
    out = []
    for _ in range(160):
        view = flare_view_values(r)
        has_technique, swapped = r.random() < 0.85, r.random() < 0.3
        maps = [bytes(r.randrange(256) for _ in range(0x60)) for _ in range(2)]
        methods = [bytes(r.randrange(256) for _ in range(4 * 0x58)) for _ in range(2)]
        fields = {0x1D98: bytes([r.randrange(4)]), 0x2308: bytes([r.choice([0, 0, 1])]),
                  0x40C0: r.choice([0x1B000000, 0x1B000080]), 0x40C8: struct.pack("<i", r.randrange(8)),
                  0x2146: struct.pack("<H", r.choice([0, 7, 0xFFFF])), 0x830: bytes(r.randrange(256) for _ in range(16))}
        for offset in (0x17A0 + 0x1A * 12, 0x17A0 + 0x10 * 12):   # the code textures' render-target controls
            fields[offset] = bytes(r.randrange(256) for _ in range(12))
        for base in (0x1150, 0x1478):                             # their images and textures
            for index in (0x10, 0x1A):
                fields[base + index * 8] = r.choice([0, 0x7700000 + index])

        def setup(w, view=view, has_technique=has_technique, swapped=swapped, maps=maps, methods=methods):
            model()(w)
            flare_view(w, view)
            flare_technique_setup(w, has_technique, swapped, maps, methods)
            w.u64(QUAD_MATERIAL - 8, QUAD_MATERIAL)   # the caller's Material *

        out.append({"args": [state_bytes(fields), VIEW_INFO, QUAD_MATERIAL - 8, flare_mesh(r), r.randrange(1 << 32),
                             r.choice([0, 1, 7, 0x80000000, 0xFFFFFFFF, r.randrange(1 << 32)])],
                    "setup": setup, "fakes": dvar_answer(r.random() < 0.5)})
    return out


def kick_off_fakes():
    from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RDX, UC_X86_REG_RSP

    def note(mu, *what):
        _MACHINES[id(mu)].observed.append(what)

    def stack(mu, i):
        return struct.unpack("<Q", bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RSP) + 8 + 8 * i, 8)))[0]

    def draw_mesh(mu):
        material = mu.reg_read(UC_X86_REG_R8)
        note(mu, "DrawMesh", mu.reg_read(UC_X86_REG_RDX), bytes(mu.mem_read(material, 8)),
             mu.reg_read(UC_X86_REG_R9), stack(mu, 4) & 0xFFFFFFFF, stack(mu, 5) & 0xFFFFFFFF)
        mu.mem_write(material, struct.pack("<Q", 0xBAD0BAD0))   # a draw that changed it: the next must not see it
        return None

    def compute_args(mu):
        note(mu, "R_SetupComputeShaderArgs", bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RCX) + 0x830, 16)))
        return None

    def dispatch(mu):
        note(mu, "R_DispatchComputeShader", mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF,
             mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF, mu.reg_read(UC_X86_REG_R9) & 0xFFFFFFFF)
        return None

    return {"?DrawMesh@@YAXPEADPEBDPEBQEBDPEBUGfxMeshData@@II@Z": draw_mesh,
            "R_SetupComputeShaderArgs": compute_args, "?R_DispatchComputeShader@@YAXPEADIII@Z": dispatch}


def kick_off_inputs():
    r = random.Random(0x1415824A0)
    out = []
    for _ in range(120):
        view = flare_view_values(r)
        same_shader = r.random() < 0.4
        fields = {0x1DD0: CLEAR_SHADER + 0x10 if same_shader else r.choice([0, 0x7790000]),
                  0x1DE2: bytes([r.choice([0, 2])]), 0x2146: struct.pack("<H", r.choice([0, 7, 0xFFFF])),
                  0x830: bytes(r.randrange(256) for _ in range(16))}
        manager = bytes(r.randrange(256) for _ in range(0x60))
        shader = r.choice([0x5C500000, 0])

        def setup(w, view=view, manager=manager, shader=shader):
            model({(CTX, CS_SET_UAVS): {2: 8}})(w)
            flare_view(w, view)
            w.write(FLARE_MANAGER + 0xA000, manager)
            w.u64(syms.va("unk_1486EFEF0"), CLEAR_SHADER)
            w.u64(CLEAR_SHADER + 0x10, shader)
            w.u64(syms.va("g_totalAlphaBuffer") + 8, 0x5D100000)
            w.u64(syms.va("g_pixelCountBuffer") + 8, 0x5D200000)

        out.append({"args": [FLARE_MANAGER, VIEW_INFO, state_bytes(fields)], "setup": setup})
    return out


# ---- R_CreateBufferEx -----------------------------------------------------------------------------------
CREATE_BUFFER, AMD_CREATE_BUFFER = 0x18, 0x28
SIGS[(DEVICE_KIND, CREATE_BUFFER)] = "ppp"
SIGS[("ID3D11View", AMD_CREATE_BUFFER)] = "pppi"   # the AMD extension device: any other kind of object will do
HRESULT_NAME = SCRATCH + 0x7800


def create_buffer_fakes():
    from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RDX, UC_X86_REG_RSP

    def note(mu, *what):
        _MACHINES[id(mu)].observed.append(what)

    def hresult_name(mu):
        note(mu, "sub_141DA7680", mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF)
        return HRESULT_NAME

    def com_error(mu):
        m = _MACHINES[id(mu)]
        rsp = mu.reg_read(UC_X86_REG_RSP)
        arg = lambda i: struct.unpack("<Q", bytes(mu.mem_read(rsp + 8 + 8 * i, 8)))[0]  # noqa: E731
        note(mu, "Com_Error_", m.read_cstr(mu.reg_read(UC_X86_REG_RCX)), mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF,
             mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF, m.read_cstr(mu.reg_read(UC_X86_REG_R9)), m.read_cstr(arg(4)),
             m.read_cstr(arg(5)))
        return None

    def hint(mu):
        note(mu, "sub_141D6E5F0", mu.reg_read(UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_RDX) & 0xFF)
        return None

    return {"?sub_141DA7680@@YAPEBDH@Z": hresult_name, "Com_Error_": com_error,
            "?sub_141D6E5F0@@YAXPEAXE@Z": hint}


def create_buffer_inputs():
    r = random.Random(0x141DA8C50)
    out = []
    for _ in range(200):
        vendor = r.choice([1, 2, 2, 3])
        has_amd = r.random() < 0.8
        fails = r.random() < 0.3
        desc = struct.pack("<IIIIII", r.choice([0x100, 0x4000]), r.choice([0, 1, 2, 3, 4]),
                           r.choice([0, 0x80, 0x88, 0x40, 0xFF, 0x08, 0x28, 0x7F]), r.choice([0, 0x10000]), 0, 0)

        def setup(w, vendor=vendor, has_amd=has_amd, fails=fails):
            def creator(which):
                def create(call):
                    transfer = call.arg(3) & 0xFFFFFFFF if which == "amd" else None
                    _MACHINES[id(call.mu)].observed.append((which, bytes(call.mu.mem_read(call.arg(0), 24)),
                                                            call.arg(1), transfer))
                    if fails:
                        return 0x887A0005 - (1 << 32)
                    call.write(call.arg(2), struct.pack("<Q", 0x5B800000))
                    return 0
                return create

            mdl = ComModel(SIGS, {(DEVICE_KIND, CREATE_BUFFER): creator("device"),
                                  ("ID3D11View", AMD_CREATE_BUFFER): creator("amd")})
            mdl.install(w.m)
            w.u64(syms.va("dx_device"), mdl.new(DEVICE_KIND))
            w.u64(syms.va("unk_1486F0E78"), mdl.new("ID3D11View") if has_amd else 0)
            w.u32(syms.va("dx_vendor"), vendor)
            w.write(HRESULT_NAME, b"DXGI_ERROR_DEVICE_REMOVED\0")

        out.append({"args": [desc, r.choice([0, 0x5B700000]), struct.pack("<Q", 0x1111), r.choice([0, 1, 2, -1])],
                    "setup": setup})
    return out


# ---- 141D7EE20: an index buffer and a shader-read buffer --------------------------------------------------
CREATE_SRV = 0x38
SIGS[(DEVICE_KIND, CREATE_SRV)] = "ppp"


def read_buffer_fakes():
    from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_RDX

    def track(mu):
        _MACHINES[id(mu)].observed.append(("sub_141DD34C0", mu.reg_read(UC_X86_REG_RCX),
                                           bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RDX), 24)),
                                           mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF))
        return None

    return {**create_buffer_fakes(), "sub_141DD34C0": track}


def read_buffer_inputs():
    r = random.Random(0x141D7EE20)
    out = []
    for _ in range(160):
        vendor, has_amd = r.choice([1, 2, 2, 3]), r.random() < 0.8
        fails = [r.random() < 0.25, r.random() < 0.25]

        def setup(w, vendor=vendor, has_amd=has_amd, fails=fails):
            made = [0]

            def creator(which):
                def create(call):
                    n = made[0]
                    made[0] += 1
                    init = bytes(call.mu.mem_read(call.arg(1), 16))
                    transfer = call.arg(3) & 0xFFFFFFFF if which == "amd" else None
                    _MACHINES[id(call.mu)].observed.append((which, bytes(call.mu.mem_read(call.arg(0), 24)), init,
                                                            transfer))
                    if fails[min(n, 1)]:
                        return 0x887A0005 - (1 << 32)
                    call.write(call.arg(2), struct.pack("<Q", 0x5B800000 + n * 0x100))
                    return 0
                return create

            def create_view(call):
                _MACHINES[id(call.mu)].observed.append(("CreateShaderResourceView", call.arg(0),
                                                        bytes(call.mu.mem_read(call.arg(1), 24))))
                call.write(call.arg(2), struct.pack("<Q", 0x5B900000))
                return 0

            mdl = ComModel(SIGS, {(DEVICE_KIND, CREATE_BUFFER): creator("device"),
                                  ("ID3D11View", AMD_CREATE_BUFFER): creator("amd"),
                                  (DEVICE_KIND, CREATE_SRV): create_view})
            mdl.install(w.m)
            w.u64(syms.va("dx_device"), mdl.new(DEVICE_KIND))
            w.u64(syms.va("unk_1486F0E78"), mdl.new("ID3D11View") if has_amd else 0)
            w.u32(syms.va("dx_vendor"), vendor)
            w.write(HRESULT_NAME, b"DXGI_ERROR_DEVICE_REMOVED\0")
            w.write(syms.va("unk_14A32C210"), bytes(range(0x28)))
            w.u64(syms.va("unk_14A32C238"), 0x77)

        out.append({"args": [r.randrange(1 << 64), r.choice([0x5B700000, 0]),
                             r.choice([0, 8, 0x1000, 0x7FFFFFF8, -8, -1]), 0x5B710000, r.choice([0, 6, 0x6000])],
                    "setup": setup})
    return out


# ---- database/db_load.cpp: the shader program loaders -------------------------------------------------------
CREATE_SHADERS = {"vs": 0x60, "gs": 0x68, "ps": 0x78, "hs": 0x80, "ds": 0x88, "cs": 0x90}
for _offset in CREATE_SHADERS.values():
    SIGS[(DEVICE_KIND, _offset)] = "pppp"
SHADER_LOADERS = [  # (function, program global, shader global, its variant source)
    ("1414A6F20", "unk_147C79BA0", "unk_147C79A68"), ("1414A6FF0", "unk_147C79498", "unk_147C799A8"),
    ("1414A70C0", "unk_147C78BD8", "unk_147C79150"), ("1414A7190", "unk_147C793D0", "unk_147C79080"),
    ("1414A7260", "unk_147C78A70", "unk_147C78AC8"), ("1414A7330", "unk_147C798C0", "unk_147C79A38"),
    ("1414A7400", "unk_147C78CE0", "unk_147C78D80")]
def load_area():
    """In the image, so every write the loaders make there is compared: +0 the program header, +0x100 the shader or
    compute method, +0x200 the draw method, +0x1000 the stream position."""
    return mesh_memory() + 0x10000


def stream_fakes(answers):
    """Load_Stream answers from a script, one per call, and records what it was asked."""
    from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_RDX

    def load(mu):
        m = _MACHINES[id(mu)]
        calls = [o for o in m.observed if o[0] == "Load_Stream"]
        m.observed.append(("Load_Stream", mu.reg_read(UC_X86_REG_RCX) & 0xFF, mu.reg_read(UC_X86_REG_RDX),
                           mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF))
        return answers[len(calls)] if len(calls) < len(answers) else 1
    return {"Load_Stream": load}


def shader_loader_inputs(function, program_global, shader_global):
    r = random.Random(int(function, 16))
    out = []
    for _ in range(120):
        answers = [r.choice([1, 1, 1, 0]), r.choice([1, 1, 0]), r.choice([1, 0])]
        bytecode = r.choice([0, 0x5DE00000, 0x5DE00000])
        length = r.choice([0, 0x200, 0x1234])
        variant = r.choice([0, 1, 2, 3])
        device_variant = r.choice([variant, variant, variant ^ 2, 1])
        other = r.choice([variant, variant ^ 2, 1])   # the variant of whichever method this loader does not read

        def setup(w, bytecode=bytecode, length=length, variant=variant, device_variant=device_variant,
                  other=other, compute=function == "1414A7400"):
            def create(call):
                _MACHINES[id(call.mu)].observed.append(("Create*Shader", call.arg(0), call.arg(1), call.arg(2),
                                                        call.arg(3)))
                call.write(call.arg(3), struct.pack("<Q", 0x5DF00000))
                return 0

            mdl = ComModel(SIGS, {(DEVICE_KIND, o): create for o in CREATE_SHADERS.values()})
            mdl.install(w.m)
            w.u64(syms.va("dx_device"), mdl.new(DEVICE_KIND))
            w.u64(syms.va(program_global), load_area())
            w.write(load_area(), struct.pack("<QQI4x", 0x77, bytecode, length))
            w.u64(syms.va(shader_global), load_area() + 0x100)
            w.write(load_area() + 0x130, bytes([variant if compute else other]))  # the compute method's variant
            w.u64(syms.va("unk_147C790D0"), load_area() + 0x200)
            w.write(load_area() + 0x24A, bytes([other if compute else variant]))  # the draw method's variant
            w.write(syms.va("unk_1486F0F5C"), bytes([device_variant]))
            w.u64(syms.va("unk_14F93C388"), load_area() + 0x1000)

        out.append({"args": [], "setup": setup, "fakes": stream_fakes(answers)})
    return out


# ---- RB_SetForwardLightingConstants: what the post effects read ------------------------------------------------------------
SET_SAMPLERS = {"CS": 0x230, "PS": 0x50, "DS": 0x208, "VS": 0xD0}
for _offset in SET_SAMPLERS.values():
    SIGS[(CTX, _offset)] = "iip"
POSTFX_VIEW = SCRATCH + 0x30000
POSTFX_LIGHTS = SCRATCH + 0x10000
POSTFX_OBJECTS = SCRATCH + 0x8000   # +0 the 0x350 pointer's object, +0x100 the image owner, +0x200 the 0x358 object


def postfx_fakes():
    from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_RDX

    def note(mu, *what):
        _MACHINES[id(mu)].observed.append(what)

    def upload(mu):
        note(mu, "sub_141D5B530", mu.reg_read(UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_RDX) & 0xFF)
        return None

    def constant_buffer(mu):
        note(mu, "R_SetConstantBuffer", mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF, mu.reg_read(UC_X86_REG_R8))
        return None

    def effect_images(mu):
        # what was set before it, as it sees it: the code texture arrays and code buffers
        state = mu.reg_read(UC_X86_REG_RCX)
        note(mu, "sub_14156DE70", bytes(mu.mem_read(state + 0x1150, 0x1C60 - 0x1150 + 0xB0)))
        return None

    def make_sampler(mu):
        note(mu, "sub_141D4A500", mu.reg_read(UC_X86_REG_RCX) & 0xFFFF)
        return None

    return {"sub_141D5B530": upload, "?R_SetConstantBuffer@@YAXPEADIPEBX@Z": constant_buffer,
            "sub_14156DE70": effect_images, "?sub_141D4A500@@YAXG@Z": make_sampler}


def postfx_inputs():
    r = random.Random(0x141D5E360)
    out = []
    for _ in range(200):
        scene = r.randrange(1 << 16)
        fields = {0x1D40: struct.pack("<I", r.randrange(3)),
                  0x80C0: struct.pack("<H", r.choice([scene, scene ^ 1, scene ^ 0x100, 0]))}
        for base in (0x1150, 0x1478):                    # what the code textures held before
            fields[base] = bytes(r.randrange(256) for _ in range(0x328))
        fields[0x17A0] = bytes(r.randrange(256) for _ in range(101 * 12))
        fields[0x1C60] = bytes(r.randrange(256) for _ in range(0xB0))
        for stage in (0, 1, 5, 6):                       # the sampler records: holding the fixed states or not
            for slot, value in ((13, 0xA7), (14, 0xA9)):
                fields[0x2310 + stage * 0x20 + slot * 2] = struct.pack("<H", r.choice([value, value, 0, 0xA8]))
        kind = r.choice([2, 2, 0, 1, 3])
        image_kind = r.choice([0, 2, 3, 7])
        handle_index, generation = r.randrange(0x40), r.randrange(16)
        textures = [r.randrange(1 << 64) for _ in range(4)]
        depth = r.randrange(1 << 16)

        def setup(w, scene=scene, kind=kind, image_kind=image_kind, handle_index=handle_index,
                  generation=generation, textures=textures, depth=depth):
            model({(CTX, o): {2: 8} for o in SET_SAMPLERS.values()})(w)
            for state_index in (0xA7, 0xA9):
                w.u64(syms.va("dx_samplerStates") + state_index * 8, 0x5A300000 + state_index)
            w.u64(POSTFX_VIEW + 0x3B0, POSTFX_LIGHTS)
            w.write(POSTFX_VIEW + 0x1F18, struct.pack("<HH", depth, scene))
            w.u32(POSTFX_VIEW + 0xB2678, kind)
            w.write(POSTFX_VIEW + 0xB2688, struct.pack("<4Q", *textures))
            w.u64(POSTFX_VIEW + 0x350, POSTFX_OBJECTS)
            w.u64(POSTFX_OBJECTS + 0x68, POSTFX_OBJECTS + 0x100)
            w.u32(POSTFX_OBJECTS + 0x100, handle_index | generation << 14)
            w.u64(POSTFX_OBJECTS + 0x100 + 0x88, 0x5E900000)
            entry = syms.va("unk_15489DFD0") + handle_index * 0x38
            w.u32(entry, generation | 0x30)   # the generation matches (a mismatch reads through null, B0074)
            w.u32(entry + 0x20, image_kind)
            w.u64(POSTFX_VIEW + 0x358, POSTFX_OBJECTS + 0x200)
            w.u64(POSTFX_OBJECTS + 0x220, 0x5E800000)
            w.u64(syms.va("unk_1486C3960"), POSTFX_OBJECTS + 0x300)
            w.u64(POSTFX_OBJECTS + 0x308, 0x5E700000)
            w.u64(syms.va("unk_1486EFAD8"), 0x5E600000)
            w.u64(syms.va("unk_1486EFAE0"), 0x5E610000)

        out.append({"args": [state_bytes(fields), POSTFX_VIEW], "setup": setup})
    return out


# ---- Load_BuildVertexDecl --------------------------------------------------------------------------------
CREATE_INPUT_LAYOUT = 0x58
SIGS[(DEVICE_KIND, CREATE_INPUT_LAYOUT)] = "pipip"
VERTEX_SHADER = SCRATCH + 0x9000   # the shader object; its two possible programs at +0x100 and +0x200
DESTS = [0, 1, 2, 3, 10, 11, 12, 13, 27, 28, 29]


def build_vertex_decl_inputs():
    r = random.Random(0x141DC5150)
    out = []
    for _ in range(200):
        inputs = sorted(r.sample(DESTS, r.choice([0, 1, 2, 3, 4, 6, 8])))
        if inputs and r.random() < 0.15:
            r.shuffle(inputs)                        # out of order: a forward-only search misses some
        if r.random() < 0.1:
            inputs.insert(r.randrange(len(inputs) + 1), r.choice([4, 5, 30, 0xFF]))   # in no type's table
        decl = bytearray(0x78)
        decl[0], decl[1] = len(inputs), r.choice([0, 0, 1, 0x80])
        decl[2:2 + len(inputs)] = bytes(inputs)
        decl[2 + len(inputs):0x18] = bytes(r.randrange(256) for _ in range(0x16 - len(inputs)))
        decl[0x18:0x78] = bytes(r.randrange(256) for _ in range(0x60))
        program_kind, device = r.choice([2, 1, 0]), r.random() < 0.9

        def setup(w, decl=bytes(decl), program_kind=program_kind, device=device):
            made = [0]

            def create(call):
                m = _MACHINES[id(call.mu)]
                count = call.arg(1)
                elements = []
                for i in range(count):
                    e = bytes(call.mu.mem_read(call.arg(0) + i * 32, 32))
                    elements.append((m.read_cstr(struct.unpack_from("<Q", e)[0]), e[8:]))
                m.observed.append(("CreateInputLayout", count, elements, call.arg(2), call.arg(3)))
                made[0] += 1
                call.write(call.arg(4), struct.pack("<Q", 0x5C800000 + made[0] * 0x10))
                return 0

            mdl = ComModel(SIGS, {(DEVICE_KIND, CREATE_INPUT_LAYOUT): create})
            mdl.install(w.m)
            w.u64(syms.va("dx_device"), mdl.new(DEVICE_KIND) if device else 0)
            w.write(mesh_memory(), decl)
            w.u64(mesh_memory() + 0x100, mesh_memory())            # the caller's MaterialVertexDeclaration *
            w.u64(syms.va("unk_147C790D0"), VERTEX_SHADER)
            w.u32(VERTEX_SHADER, program_kind)
            w.u64(VERTEX_SHADER + 0x18, VERTEX_SHADER + 0x100)
            w.u64(VERTEX_SHADER + 0x30, VERTEX_SHADER + 0x200)
            for base, code in ((0x100, 0x5D500000), (0x200, 0x5D600000)):
                w.u64(VERTEX_SHADER + base + 0x18, code)
                w.u32(VERTEX_SHADER + base + 0x20, code >> 16)

        out.append({"args": [mesh_memory() + 0x100], "setup": setup})
    return out


# ---- sub_141D4A500: making sampler states ------------------------------------------------------------------
CREATE_SAMPLER = 0xB8
SIGS[(DEVICE_KIND, CREATE_SAMPLER)] = "pp"


def sampler_state_inputs():
    """Sampler-state values covering every filter, address and border bit, made or not made yet, at each filter
    quality the dvar allows (0-2; past that the original reads its own stack, B0072)."""
    r = random.Random(0x141D4A500)
    values = [0, 1, 0x18, 0x7FF, 0xFFF, 0x3FFF, 0xFFFF] + [r.randrange(1 << 16) for _ in range(120)] + [
        f | m << 3 | a << 5 | b << 11 for f in range(8) for m in range(4) for a in (0, 0x15, 0x2A, 0x3F) for b in (0, 1)]
    out = []
    for value in values:
        quality = r.randrange(3)
        made = r.random() < 0.15

        def setup(w, value=value, quality=quality, made=made):
            def create(call):
                _MACHINES[id(call.mu)].observed.append(("CreateSamplerState", bytes(call.mu.mem_read(call.arg(0), 0x34))))
                call.write(call.arg(1), struct.pack("<Q", 0x5C700000 + value))
                return 0

            mdl = ComModel(SIGS, {(DEVICE_KIND, CREATE_SAMPLER): create})
            mdl.install(w.m)
            w.u64(syms.va("dx_device"), mdl.new(DEVICE_KIND))
            w.u64(syms.va("dx_samplerStates") + value * 8, 0x5C600000 if made else 0)

        out.append({"args": [value], "setup": setup, "fakes": int_dvar(quality)})
    return out


def int_dvar(value):
    from unicorn.x86_const import UC_X86_REG_RCX

    def get_int(mu):
        _MACHINES[id(mu)].observed.append(("Dvar_GetInt", mu.reg_read(UC_X86_REG_RCX)))
        return value
    return {"?Dvar_GetInt@@YAHPEBUdvar_t@@@Z": get_int}


# ---- R_SetShaderConstantFromCode / R_SetShaderTextureFromCode ----------------------------------------------
CB_CACHE = 0x0          # into mesh_memory(): a cache of 0x800 bytes per constant buffer, then the buffers' data
CB_DATA = 0x6000
MATRIX_ROWS = SCRATCH + 0x6000


def code_constant_fakes():
    from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_RDX

    def get_matrix(mu):
        code, row = mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF, mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF
        _MACHINES[id(mu)].observed.append(("R_GetCodeMatrix", code, row))
        return MATRIX_ROWS + ((code * 4 + row) & 0x3F) * 16
    return {"?R_GetCodeMatrix@@YAPEBMPEADII@Z": get_matrix}


def code_constant_key(arg, version):
    return (struct.unpack_from("<I", arg, 8)[0] << 32) | version


def code_constant_inputs():
    r = random.Random(0x141DE8AF0)
    out = []
    for _ in range(400):
        code = r.choice([0, 1, 0x43, 0xD3, 0xD4, 0xD5, 0xD6, 0xD8, 0xD9, 0x100, 0x125, r.randrange(0xD5),
                         r.randrange(0xD5, 0x130)])
        buffer, dest = r.randrange(12), r.choice([0, 16, 0x40, 0x3F0, 4, 0x7C])
        rows = r.choice([1, 1, 2, 3, 4, 0xFF][:5 if dest > 0x300 else 6])
        arg = struct.pack("<BBHHHHBBI", r.randrange(8), 4, dest, r.randrange(1 << 16), buffer, code, r.randrange(4),
                          rows, r.randrange(1 << 32))
        versions = bytes(r.randrange(256) for _ in range(0x300))
        if code < 0xD5:
            version = struct.unpack_from("<H", versions, code * 2)[0]
        else:
            version = struct.unpack_from("<H", versions, 0x1CA + ((code - 0xD5) >> 2) * 2)[0]
        hit = r.random() < 0.3
        fields = {0x20C0: versions, 0x400: bytes(r.randrange(256) for _ in range(0xD5 * 16)),
                  0x5660: bytes(r.choice([0, 0, 2]) for _ in range(12))}
        for b in range(12):
            fields[0x8038 + b * 8] = mesh_memory() + CB_CACHE + b * 0x800
            fields[0x5600 + b * 8] = mesh_memory() + CB_DATA + b * 0x1000
        cache = bytearray(r.randrange(256) for _ in range(0x800))
        slot = dest >> 2
        struct.pack_into("<Q", cache, slot * 8, code_constant_key(arg, version) if hit else
                         code_constant_key(arg, version) ^ r.choice([1, 1 << 32, 1 << 63]))

        def setup(w, buffer=buffer, cache=bytes(cache)):
            w.write(mesh_memory() + CB_CACHE + buffer * 0x800, cache)
            w.write(mesh_memory() + CB_DATA + buffer * 0x1000, b"\xCC" * 0x1000)
            w.write(MATRIX_ROWS, bytes(range(256)) * 4)

        out.append({"args": [state_bytes(fields), arg], "setup": setup})
    return out


CODE_TARGETS = SCRATCH + 0x40000     # what gfx_renderTargetState points at: four targets of 0xAE0 bytes
CODE_IMAGES = (SCRATCH + 0x7400, SCRATCH + 0x7500)


def code_texture_fakes():
    from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RDX

    def set_texture(mu):
        _MACHINES[id(mu)].observed.append(("R_SetShaderTexture", mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF,
                                           mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF, mu.reg_read(UC_X86_REG_R9)))
        return None

    def com_error(mu):   # all five format arguments: index, name, material, technique, technique type
        from unicorn.x86_const import UC_X86_REG_RSP
        m = _MACHINES[id(mu)]
        rsp = mu.reg_read(UC_X86_REG_RSP)
        arg = lambda i: struct.unpack("<Q", bytes(mu.mem_read(rsp + 8 + 8 * i, 8)))[0]  # noqa: E731
        m.observed.append(("Com_Error_", m.read_cstr(mu.reg_read(UC_X86_REG_RCX)), mu.reg_read(UC_X86_REG_RDX),
                           mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF, m.read_cstr(mu.reg_read(UC_X86_REG_R9)),
                           arg(4) & 0xFFFFFFFF, m.read_cstr(arg(5)), m.read_cstr(arg(6)), m.read_cstr(arg(7)),
                           arg(8) & 0xFFFFFFFF))
        return None

    return {"?R_SetShaderTexture@@YAXPEADW4MaterialShaderType@@IPEBX@Z": set_texture, "Com_Error_": com_error}


def code_texture_inputs():
    r = random.Random(0x141DE8C20)
    out = []
    for _ in range(300):
        source = r.choice([0, 1, 0x10, 0x1A, 15, 23, 100, 103, 104, 200, r.randrange(101)])
        kind = r.choice(["target", "target", "image", "texture", "none"])
        fields = {0x1D40: struct.pack("<I", r.randrange(3)), 0x1D68: bytes([r.randrange(256)])}
        control = 0x17A0 + source * 12
        if kind == "target":
            fields[control] = struct.pack("<BBHBBBBi", r.choice([1, 0x80]), 0, r.randrange(4), r.randrange(8), 0, 0, 0,
                                          r.choice([-1, -1, 0, 1, 5, 0x7FFFFFFF, -2, -0x80000000]))
        else:
            fields[control] = struct.pack("<BxHBxxxi", 0, r.randrange(4), r.randrange(8), r.choice([-1, 2]))
        fields[0x1150 + source * 8] = r.choice(CODE_IMAGES) if kind == "image" else 0
        fields[0x1478 + source * 8] = 0x5E200000 + source if kind in ("image", "texture") else 0
        names = r.choice(["both", "none", "material", "technique"])
        fields[0x1D60] = SCRATCH + 0x7000 if names in ("both", "material") else 0
        fields[0x1D70] = SCRATCH + 0x7100 if names in ("both", "technique") else 0
        surfaces = [r.choice([0, 1]) for _ in range(4)]
        # no entry of the exe's name table has its pointer set; some cases set the one for this index, which
        # must then not count
        hide = r.random() < 0.3

        def setup(w, surfaces=surfaces, hide=hide, source=source):
            table = syms.va("unk_142ED04C0")
            for i in range(104) if hide else ():
                entry = bytes(w.m.mu.mem_read(table + i * 0x20, 0x20))
                if struct.unpack_from("<i", entry, 8)[0] == source:
                    w.u64(table + i * 0x20 + 0x10, 1)
            w.u64(syms.va("gfx_renderTargetState"), CODE_TARGETS)
            for t in range(4):
                w.write(CODE_TARGETS + t * 0xAE0 + 0xA8A, bytes([surfaces[t]]))
                for surface in range(3):
                    for part in range(8):   # each surface's slice tables
                        w.u64(CODE_TARGETS + t * 0xAE0 + surface * 0x150 + 0x100 + part * 8,
                              0x5F000000 + t * 0x10000 + surface * 0x1000 + part * 0x100)
            w.write(CODE_IMAGES[0] + 0xA4, b"\0")   # an image using its first texture, and one using its second
            w.write(CODE_IMAGES[1] + 0xA4, b"\x01")
            w.u64(SCRATCH + 0x7000, SCRATCH + 0x7200)
            w.write(SCRATCH + 0x7200, b"mc/lens_flare_query\0")
            w.u64(SCRATCH + 0x7100, SCRATCH + 0x7300)
            w.write(SCRATCH + 0x7300, b"unlit\0")

        out.append({"args": [state_bytes(fields), r.choice([0, 1, 5, 6]), r.choice([0, 3, 15]), source & 0xFFFFFFFF],
                    "setup": setup})
    return out


# ---- R_SetupDrawMethodArgs ---------------------------------------------------------------------------------
ARG_MATERIAL = SCRATCH + 0xE0000   # +0x1000 its textures, +0x2000 its samplers, +0x3000 images, +0x4000 names
TEXTURE_HASHES = [0x1000, 0x11000, 0xFFFF1000, 0x1003, 0x1004, 0x1005]   # three alike in their low 16 bits
SAMPLER_HASHES = [0x2000, 0x12000, 0xFFFF2000, 0x2003, 0x2004, 0x2005]
SAMPLER_VALUES = [0, 1, 0x12, 0x1000, 0x2001, 0x3FFF, 0x7003, 0xC012, 0xFFFF]  # a sampler state is the low 14 bits


def argument_fakes():
    from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RDX, UC_X86_REG_RSP

    def note(mu, *what):
        _MACHINES[id(mu)].observed.append(what)

    def make_sampler(mu):
        note(mu, "?sub_141D4A500@@YAXG@Z", mu.reg_read(UC_X86_REG_RCX) & 0xFFFF)
        return None

    def code_constant(mu):
        note(mu, "R_SetShaderConstantFromCode", bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RDX), 16)))
        return None

    def code_texture(mu):
        note(mu, "R_SetShaderTextureFromCode", mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF,
             mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF, mu.reg_read(UC_X86_REG_R9) & 0xFFFFFFFF)
        return None

    def com_error(mu):
        m = _MACHINES[id(mu)]
        rsp = mu.reg_read(UC_X86_REG_RSP)
        arg = lambda i: struct.unpack("<Q", bytes(mu.mem_read(rsp + 8 + 8 * i, 8)))[0]  # noqa: E731
        note(mu, "Com_Error_", m.read_cstr(mu.reg_read(UC_X86_REG_RCX)), mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF,
             mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF, m.read_cstr(mu.reg_read(UC_X86_REG_R9)), arg(4) & 0xFFFFFFFF,
             m.read_cstr(arg(5)), m.read_cstr(arg(6)))
        return None

    return {"?sub_141D4A500@@YAXG@Z": make_sampler,
            "?R_SetShaderConstantFromCode@@YAXPEADPEBUMaterialShaderArgument@@@Z": code_constant,
            "?R_SetShaderTextureFromCode@@YAXPEADW4MaterialShaderType@@II@Z": code_texture, "Com_Error_": com_error}


def argument_inputs():
    r = random.Random(0x141DE8E10)
    out = []
    for _ in range(400):
        n = r.choice([0, 1, 2, 4, 8, 12])
        types = [r.choice([2, 2, 3, 3, 4, 5, 6, 6]) for _ in range(n)]
        if r.random() < 0.8:
            types.sort()                       # as the engine stores them; unsorted lists stop early
        if n and r.random() < 0.1:
            types[r.randrange(n)] = r.choice([0, 1, 7, 0x82])
        args = bytearray()
        for t in types:
            value = {2: r.choice(TEXTURE_HASHES + [0x9999]), 3: r.choice(SAMPLER_HASHES + [0x9999]),
                     6: r.randrange(8)}.get(t, r.randrange(1 << 32))
            args += struct.pack("<BBHIII", r.choice([0, 1, 1, 5, 6, 2, 3, 4, 7]), t, r.choice([0, 1, 5, 15, 63, 0x105]),
                                r.randrange(1 << 32), value, r.randrange(1 << 32))
        args += struct.pack("<BBHIII", 1, r.choice([0, 2, 3, 6]), 0, 0, TEXTURE_HASHES[0], 0)  # what follows the list
        texture_count, sampler_count = r.choice([0, 1, 3, 6]), r.choice([0, 1, 3, 6])
        replaceable = [r.choice([0, 0, 1]) for _ in range(7)]
        second = [r.choice([0, 1]) for _ in range(8)]
        samplers = [r.choice(SAMPLER_VALUES) for _ in range(7)]
        fields = {0x1D60: ARG_MATERIAL, 0x1D70: ARG_MATERIAL + 0x4100, 0x1D58: SCRATCH}
        for i in range(8):
            fields[0x1C60 + i * 8] = r.choice([0, DATA + 0x100 * (i + 1), DATA + 0x100 * (i + 1)])
        replace = r.choice([0, 0, 1, 0x100])

        def setup(w, texture_count=texture_count, sampler_count=sampler_count, replaceable=replaceable,
                  second=second, samplers=samplers, replace=replace):
            model({(CTX, o): {2: 8} for o in (*SRV_SLOTS, *SAMPLER_SLOTS)})(w)
            for state_index in {v & 0x3FFF for v in SAMPLER_VALUES} | {v & 0xFFF for v in SAMPLER_VALUES}:
                w.u64(syms.va("dx_samplerStates") + state_index * 8, 0x5A300000 + state_index)  # which was passed
            w.write(ARG_MATERIAL + 0x270, bytes([texture_count, sampler_count]))
            w.u64(ARG_MATERIAL + 0x280, ARG_MATERIAL + 0x1000)
            w.u64(ARG_MATERIAL + 0x288, ARG_MATERIAL + 0x2000)
            for i in range(7):   # one entry more than the largest table: what a name that is not there finds
                entry = ARG_MATERIAL + 0x1000 + i * 0x20
                w.u64(entry, ARG_MATERIAL + 0x3000 + i * 0x100)
                w.u32(entry + 8, TEXTURE_HASHES[i] if i < 6 else 0x7777)
                w.write(entry + 0x1E, bytes([replaceable[i]]))
                w.write(ARG_MATERIAL + 0x2000 + i * 8, struct.pack("<IH", SAMPLER_HASHES[i] if i < 6 else 0x7777,
                                                                    samplers[i]))
            for i in range(8):   # the images (the eighth is the replacement): which of their two textures
                w.write(ARG_MATERIAL + 0x3000 + i * 0x100 + 0xA4, bytes([second[i]]))
                w.u64(ARG_MATERIAL + 0x3000 + i * 0x100 + 0xA8, 0x5A000000 + i)
                w.u64(ARG_MATERIAL + 0x3000 + i * 0x100 + 0xB0, 0x5B000000 + i)
            w.u64(syms.va("unk_1486EFA98"), ARG_MATERIAL + 0x3700)
            w.u32(SCRATCH + 0xF9518, replace)
            w.u64(ARG_MATERIAL, ARG_MATERIAL + 0x4000)
            w.write(ARG_MATERIAL + 0x4000, b"mc/mtl_arguments\0")
            w.u64(ARG_MATERIAL + 0x4100, ARG_MATERIAL + 0x4200)
            w.write(ARG_MATERIAL + 0x4200, b"lit_sun_shadow\0")
            for i in range(8):
                w.u64(DATA + 0x100 * (i + 1) + 0x10, 0xB0FF0000 + i)   # the code buffers' shader views

        count = r.choice([n, n, n, max(n - 1, 0), n + 1]) if n else r.choice([0, 0, 1])
        out.append({"args": [state_bytes(fields), count, bytes(args)], "setup": setup})
    return out


# ---- R_DrawTessTechnique -----------------------------------------------------------------------------------
def tess_draw_inputs():
    r = random.Random(0x141D6B7F0)
    out = []
    for _ in range(200):
        vertex_count = r.choice([0, 1, 4, 4, 6, 64, 200])
        used = r.choice([0, 0, 0x20, 0x1000, 0x20000])
        null_map = r.random() < 0.1            # Map gives no memory: nothing is copied when the buffer is empty
        verts = bytes(r.randrange(256) for _ in range(vertex_count * 32 + 64))
        # or memory that ends where the buffer's used part does: the copy is skipped when mapping + used is null
        wraps = used and r.random() < 0.15
        base = mesh_model(null_map=null_map, map_at=(1 << 64) - used if wraps else None)
        maps = bytes(r.randrange(256) for _ in range(0x60))
        methods = bytes(r.randrange(256) for _ in range(4 * 0x58))

        def setup(w, base=base, verts=verts, vertex_count=vertex_count, used=used, maps=maps, methods=methods):
            base(w)
            w.write(syms.va("tess"), verts)
            w.write(syms.va("tess") + 0x22FFCC, struct.pack("<i", vertex_count))
            w.write(syms.va("gfxBuf_dynamicVertexBuffer"), struct.pack("<iiQ", used, 0x1180000, OBJ(2)))
            w.write(TECHNIQUES + 8, methods)
            w.u64(TECHNIQUES + 0x2C8, TECHNIQUES + 0x800)
            w.write(TECHNIQUES + 0x800, maps)

        args = struct.pack("<6i", r.randrange(1 << 16), r.choice([0, 1, 2, 100, 0x55555556, -1]),
                           r.choice([0, 6, 0x1800]), r.choice([0, 0, 1, 16]), r.choice([0, 3, 0x1000]),
                           r.choice([0, 0, 1, 2, -1]))
        fields = {0x1D70: TECHNIQUES, 0x1D98: bytes([r.randrange(4)]), 0x1D78: 0x7779000,
                  0x40C0: r.choice([0x1B000000, 0])}
        out.append({"args": [state_bytes(fields), args], "setup": setup})
    return out


# ---- 141D45910: running prepared draws ---------------------------------------------------------------------
DRAW_INDIRECT = 0x138
SIGS[(CTX, DRAW_INDIRECT)] = "pi"
DRAWS = SCRATCH + 0xD0000          # the list at +0, its pointer array at +0x100, draws of 0x60 bytes from +0x400
DRAW_OBJECTS = SCRATCH + 0xD8000   # what the object table's entries point to


def draw_loop_fakes():
    from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RDX, UC_X86_REG_RSP

    def note(mu, *what):
        _MACHINES[id(mu)].observed.append(what)

    def u32(mu, r):
        return mu.reg_read(r) & 0xFFFFFFFF

    def stack(mu, i):
        return struct.unpack("<Q", bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RSP) + 8 + 8 * i, 8)))[0]

    def streams(mu):
        return bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RCX) + 0x40D0, 0x30))

    def update_decl(mu):
        note(mu, "R_UpdateVertexDecl", bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RCX) + 0x40C8, 4)))
        return None

    def one_stream(mu):
        note(mu, "sub_141D45060", mu.reg_read(UC_X86_REG_RDX), u32(mu, UC_X86_REG_R8), u32(mu, UC_X86_REG_R9))
        return None

    def three_streams(mu):  # the values it uses: buffers and strides
        note(mu, "sub_141D45120", mu.reg_read(UC_X86_REG_RDX), u32(mu, UC_X86_REG_R9), stack(mu, 4),
             stack(mu, 6) & 0xFFFFFFFF, stack(mu, 7), stack(mu, 9) & 0xFFFFFFFF)
        return None

    def send_streams(mu):
        note(mu, "sub_141DED680", u32(mu, UC_X86_REG_RDX), u32(mu, UC_X86_REG_R8), streams(mu))
        return None

    def flush_constants(mu):
        # Swaps the state's device for the model's second one (and back): a direct draw goes to the device read
        # before this call, an indirect draw to the one read after it.
        state = mu.reg_read(UC_X86_REG_RCX)
        device = struct.unpack("<Q", bytes(mu.mem_read(state + 0x40B8, 8)))[0]
        note(mu, "sub_141DF1D00")
        mu.mem_write(state + 0x40B8, struct.pack("<Q", OBJ(1) if device == DEVICE else DEVICE))
        return None

    return {"?R_UpdateVertexDecl@@YAXPEAD@Z": update_decl, "?sub_141D45060@@YAXPEADPEAXHH@Z": one_stream,
            "?sub_141D45120@@YAXPEADPEAX_KH12H12H@Z": three_streams, "?sub_141DED680@@YAXPEADHH@Z": send_streams,
            "?sub_141DF1D00@@YAXPEAD@Z": flush_constants}


def draw_loop_inputs():
    r = random.Random(0x141D45910)
    out = []
    for _ in range(300):
        n = r.choice([0, 1, 1, 2, 3, 5, 8])
        key, group, flags = r.randrange(1 << 16), r.randrange(1 << 16), r.choice([0, 0, 2, 2, 1, 3, 0xFFFD])
        draws = []
        for i in range(n):
            if i and r.random() < 0.12:   # one of the three things that end a run changes
                which = r.choice("kgf")
                key ^= (which == "k") << r.randrange(16)
                group ^= (which == "g") << r.randrange(16)
                flags ^= (which == "f") << r.randrange(16)
            obj = r.choice([0, 0, 1, 2, 3, 4])                      # the object's index + 1
            first = (r.randrange(1 << 21) << 43) | (key << 27) | (r.randrange(256) << 19) | (obj << 1) | r.choice([0, 1, 1])
            d = bytearray(0x60)
            struct.pack_into("<QQ3Q3iHHHH", d, 0, first, r.choice([0x1B000000, 0x1B000040]),
                             *(r.choice([0, 0x1DB00000 + s * 0x100]) for s in range(3)),
                             *(r.choice([0, 12, 32]) for s in range(3)), r.choice([0, 1, 2, 3, 3, 4, 0xFFFF]),
                             r.randrange(8), group, flags)
            if flags & 2:
                struct.pack_into("<QHH", d, 0x40, DRAW_OBJECTS + 0x800 + r.randrange(2) * 8, r.randrange(1 << 16),
                                 r.choice([0, 1, 1, 2, 5]))
            else:
                struct.pack_into("<5I", d, 0x40, *(r.choice([0, 1, 6, 0x1800, 0xFFFFFFFF, r.randrange(1 << 32)])
                                                    for _ in range(5)))
            draws.append(bytes(d))
        object_flags = bytes(r.choice([0, 2, 2, 3, 0xFD]) for _ in range(4))
        count = r.choice([n, n, n, max(n - 1, 0)])
        index = r.choice([0, 0, 0, 1, n, n + 1, 0xFFFFFFFF]) if n else r.choice([0, 1])
        fields = {0x40C0: r.choice([0x1B000000, 0x1B000040, 0]), 0x40C8: struct.pack("<i", r.randrange(8))}
        for slot in (1, 2, 3):   # the vertex shader's textures: already the first object's, or something else
            fields[0x23F0 + slot * 8] = r.choice([DRAW_OBJECTS + 0x40 + (slot - 1) * 8, 0, 0x7770000])
            fields[0x31F0 + slot * 8] = r.choice([0, 0x7780000])
        fields.update(stream_fields(r, [(0x1DB00000, 0, 32), (0x1DB00100, 0, 12), (0, 0, 0)]))

        def setup(w, draws=draws, count=count, object_flags=object_flags):
            mdl = model({(CTX, 0xC8): {2: 8}})(w)
            assert mdl.new(CTX) == OBJ(1)
            w.u64(DRAWS + 8, DRAWS + 0x100)
            w.u32(DRAWS + 0x10, count)
            for i, d in enumerate(draws):
                w.u64(DRAWS + 0x100 + i * 8, DRAWS + 0x400 + i * 0x60)
                w.write(DRAWS + 0x400 + i * 0x60, d)
            table = syms.va("unk_145BC9F60")
            for o in range(4):
                w.u64(table + o * 0x70 + 8, DRAW_OBJECTS + o * 0x100)
                w.write(table + o * 0x70 + 0x64, object_flags[o:o + 1])
                for t in range(3):
                    w.u64(DRAW_OBJECTS + o * 0x100 + 0x40 + t * 8, 0x5E000000 + o * 0x10 + t)
            w.u64(DRAW_OBJECTS + 0x800, 0x1A000000)   # the two argument buffers
            w.u64(DRAW_OBJECTS + 0x808, 0x1A000040)

        out.append({"args": [state_bytes(fields), DRAWS, index], "setup": setup})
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
    {"symbol": "?R_SetStateInternal@@YAXPEADPEAX11E@Z", "ret": "void", "inputs": render_state_inputs()},
    {"symbol": "?sub_141DE9BE0@@YAXPEADHH@Z", "ret": "void", "inputs": technique_state_inputs(),
     "fakes": quad_fakes()},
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
    {"symbol": "?R_FlushViewportAndScissorUnconditional@@YAXPEAD@Z", "ret": "void", "inputs": viewport_flush_inputs()},
    {"symbol": "?sub_141DEEA80@@YAXPEADPEBX@Z", "ret": "void", "inputs": texture_unbind_inputs()},
    {"symbol": "?sub_141DEEC00@@YAXPEADG@Z", "ret": "void", "inputs": target_textures_inputs()},
    {"symbol": "?RB_SetRenderTarget@@YAXPEADG@Z", "ret": "void", "inputs": set_target_inputs()},
    {"symbol": "?RB_SetRenderTargetSlice@@YAXPEADGI@Z", "ret": "void", "inputs": set_target_slice_inputs()},
    {"symbol": "?RB_SetRenderTargetCombo@@YAXPEADPEBD@Z", "ret": "void", "inputs": target_group_inputs()},
    {"symbol": "?R_SetPixelShaderUAVs@@YAXPEADIIPEBDPEBI@Z", "ret": "void", "inputs": uav_inputs()},
    {"symbol": "?R_UpdateVertexDecl@@YAXPEAD@Z", "ret": "void", "inputs": vertex_decl_inputs(),
     "fakes": {"Com_Error_": record_com_error}},
    {"symbol": "?R_SetShaderPipeline@@YAXPEADPEBD@Z", "ret": "void", "inputs": pipeline_inputs(),
     "fakes": {"Com_Error_": record_com_error_format}},
    {"symbol": "?sub_141DC63A0@@YAXPEAUGfxMeshData@@@Z", "ret": "void", "inputs": map_verts_inputs(),
     "fakes": lock_fakes()},
    {"symbol": "?sub_141DC64A0@@YAXPEAUGfxMeshData@@@Z", "ret": "void", "inputs": unmap_verts_inputs(),
     "fakes": lock_fakes()},
    {"symbol": "?sub_141DC6570@@YAXPEAUGfxMeshData@@E@Z", "ret": "void", "inputs": upload_inputs(0x141DC6570, False),
     "fakes": lock_fakes()},
    {"symbol": "?sub_141DC65F0@@YAXPEAUGfxMeshData@@E@Z", "ret": "void", "inputs": upload_inputs(0x141DC65F0, True),
     "fakes": lock_fakes()},
    {"symbol": "?R_SetQuadMesh@@YAXPEAUGfxMeshData@@MMMMMMMM@Z", "ret": "void", "inputs": set_quad_inputs(),
     "fakes": lock_fakes()},
    {"symbol": "?R_InitBatchedQuadMesh@@YAXPEAUGfxMeshData@@@Z", "ret": "void", "inputs": init_batched_inputs(),
     "fakes": lock_fakes()},
    {"symbol": "?R_BeginUpdateBatchedQuadMesh@@YAIPEAUGfxMeshData@@H@Z", "ret": "int",
     "inputs": begin_update_inputs(), "fakes": lock_fakes()},
    {"symbol": "?R_UpdateBatchedQuadMesh@@YAXPEAUGfxMeshData@@HMMMMMMMM@Z", "ret": "void",
     "inputs": update_batched_inputs()},
    {"symbol": "?R_DrawQuadMesh@@YAXPEADPEBDPEBUGfxMeshData@@@Z", "ret": "void",
     "inputs": quad_mesh_inputs(0x141DC6900, False), "fakes": quad_fakes()},
    {"symbol": "?R_DrawBatchedQuadMesh@@YAXPEADPEBDPEBUGfxMeshData@@HH@Z", "ret": "void",
     "inputs": quad_mesh_inputs(0x141DC6E30, True), "fakes": quad_fakes()},
    {"symbol": "?DrawMesh@@YAXPEADPEBDPEBQEBDPEBUGfxMeshData@@II@Z", "ret": "void",
     "inputs": draw_mesh_inputs(), "fakes": flare_fakes()},
    {"symbol": "?KickOffVisibilityQueries@FxLensFlaresManager@@QEAAXPEBDPEAD@Z", "ret": "void",
     "inputs": kick_off_inputs(), "fakes": kick_off_fakes()},
    {"symbol": "?R_CreateBufferEx@@YAXPEBX0PEAPEAXH@Z", "ret": "void", "inputs": create_buffer_inputs(),
     "fakes": create_buffer_fakes()},
    {"symbol": "?sub_141D7EE20@@YAXPEAXPEBXH1H@Z", "ret": "void", "inputs": read_buffer_inputs(),
     "fakes": read_buffer_fakes()},
    *({"symbol": "?sub_%s@@YAXXZ" % f, "ret": "void", "inputs": shader_loader_inputs(f, p, h)}
      for f, p, h in SHADER_LOADERS),
    {"symbol": "?RB_SetForwardLightingConstants@@YAXPEADPEBD@Z", "ret": "void", "inputs": postfx_inputs(), "fakes": postfx_fakes()},
    {"symbol": "?Load_BuildVertexDecl@@YAXPEAPEAUMaterialVertexDeclaration@@@Z", "ret": "void",
     "inputs": build_vertex_decl_inputs()},
    {"symbol": "?sub_141D4A500@@YAXG@Z", "ret": "void", "inputs": sampler_state_inputs()},
    {"symbol": "?R_SetShaderConstantFromCode@@YAXPEADPEBUMaterialShaderArgument@@@Z", "ret": "void",
     "inputs": code_constant_inputs(), "fakes": code_constant_fakes()},
    {"symbol": "?R_SetShaderTextureFromCode@@YAXPEADW4MaterialShaderType@@II@Z", "ret": "void",
     "inputs": code_texture_inputs(), "fakes": code_texture_fakes()},
    {"symbol": "?sub_141DED880@@YAXPEAXPEBIPEAUD3D11_RENDER_TARGET_BLEND_DESC@@@Z", "ret": "void",
     "inputs": blend_target_inputs()},
    {"symbol": "?RB_GfxStateMap_BlendStateLess@@YA_NAEBUGfxStateMap@@0@Z", "ret": "char",
     "inputs": blend_less_inputs()},
    {"symbol": "?RB_GfxStateMap_DepthStencilStateLess@@YA_NAEBUGfxStateMap@@0@Z", "ret": "char",
     "inputs": state_less_inputs([8, 9, 10])},
    {"symbol": "?RB_GfxStateMap_PrimitiveStateLess@@YA_NAEBUGfxStateMap@@0@Z", "ret": "char",
     "inputs": state_less_inputs([11])},
    {"symbol": "?sub_141DEFC30@@YAPEAUGfxStateMap@@PEAU1@0PEBU1@P6A_NAEBU1@2@Z@Z", "ret": "int64",
     "inputs": lower_bound_inputs()},
    {"symbol": "?R_HW_CreateBlendState@@YAPEAXPEBUGfxStateMap@@@Z", "ret": "int64",
     "inputs": state_inputs(0x141DED960, "unk_154895110", "unk_1546836B8", blend_key, random_blend_map,
                            blend_described)},
    {"symbol": "?R_HW_CreateDepthStencilState@@YAPEAXPEBUGfxStateMap@@@Z", "ret": "int64",
     "inputs": state_inputs(0x141DEDB30, "unk_154893510", "unk_1546836BC", depth_key, stored_depth_map,
                            lambda call: bytes(call.mu.mem_read(call.arg(0), 0x34)))},
    {"symbol": "?R_HW_CreateRasterizerState@@YAPEAXPEBUGfxStateMap@@E@Z", "ret": "int64",
     "inputs": state_inputs(0x141DEDE30, "unk_154891910", "unk_1546836B4", lambda p: _fields(p)["flags"],
                            stored_raster_map, lambda call: bytes(call.mu.mem_read(call.arg(0), 0x28)),
                            extra=([0, 1, 1, 2, 0xFF],))},
    {"symbol": "?R_SetupDrawMethodArgs@@YAXPEADHPEBUMaterialShaderArgument@@@Z", "ret": "void",
     "inputs": argument_inputs(), "fakes": argument_fakes()},
    {"symbol": "?R_DrawTessTechnique@@YAXPEADPEBUGfxDrawPrimArgs@@@Z", "ret": "void", "inputs": tess_draw_inputs(),
     "fakes": {**quad_fakes(), **lock_fakes()}},
    {"symbol": "?sub_141D45910@@YAHPEADPEBUGfxDrawCallList@@I@Z", "ret": "int", "inputs": draw_loop_inputs(),
     "fakes": draw_loop_fakes()},
    {"symbol": "?sub_141D45060@@YAXPEADPEAXHH@Z", "ret": "void", "inputs": one_stream_inputs(),
     "fakes": {"?sub_141DED680@@YAXPEADHH@Z": record_streams}},
    {"symbol": "?sub_141D45120@@YAXPEADPEAX_KH12H12H@Z", "ret": "void", "inputs": three_stream_inputs(),
     "fakes": {"?sub_141DED680@@YAXPEADHH@Z": record_streams}},
    {"symbol": "?sub_141DEE430@@YAXPEAD@Z", "ret": "void", "inputs": scissor_inputs()},
    {"symbol": "?sub_141DED680@@YAXPEADHH@Z", "ret": "void", "inputs": stream_inputs()},
    {"symbol": "?RB_SetImageRenderTarget@@YA_NPEADPEBD@Z", "ret": "char", "inputs": image_target_inputs()},
    {"symbol": "?RB_ClearRenderTargetForMultiGpu@@YAXPEADG@Z", "ret": "void", "inputs": multi_gpu_inputs()},
    *({"symbol": f"?{name}@@YAXPEAX@Z", "ret": "void", "inputs": sampler_inputs(offset),
       "fakes": {"?sub_141D4A500@@YAXG@Z": record_sampler}}
      for name, offset in (("sub_141DF0B10", 0x50), ("sub_141DF0BB0", 0xD0), ("sub_141DF0C50", 0x208),
                           ("sub_141DF1F00", 0x230))),
]
