"""Worker batch ordering, inline/external commands and effect update ranges."""
import itertools
import struct

import syms
from harness import SCRATCH, TLS_BLOCK, _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_R9, UC_X86_REG_RSP

COUNTER = syms.va("unk_144F55D60")


def batch_case(size, ticket, enabled, first, last, missing=False):
    def setup(w):
        w.u64(SCRATCH, 0 if missing else SCRATCH + 0x400)
        w.u64(SCRATCH + 0x18, SCRATCH + 0x200)
        w.u32(SCRATCH + 0x20, ticket)
        w.u32(SCRATCH + 0x208, size)
        w.u64(SCRATCH + 0x218, COUNTER)
        w.u32(COUNTER, 5)
        w.u64(syms.va("unk_147D47998"), 0x101010101)
        for i, offset in enumerate((0x24, 0x400)):
            system = SCRATCH + 0x1000 + 0x1000 * i
            w.write(SCRATCH + offset, struct.pack("<Qiii", system, -2, first, last))
            w.u64(system + 0xB60, system + 0x100)
            w.write(system + 0x118, struct.pack("<ii", -7, 123))
    return {"args": [SCRATCH], "setup": setup,
            "fakes": {**{name: lambda mu: None for name in CALLS}, "Dvar_GetBool": lambda mu: enabled}}


CALLS = {"Dvar_GetBool": "q", "FX_Update": "qiii", "R_ProcessCmd_FxPostUpdate": "q", "R_SetFxShadowCamera": "q",
         "R_DrawDepthCmd": "q", "R_DrawLitCmd": "q", "jqFreeBatchData": "qq"}
CASES = []
for name in ("r_draw_lit", "r_draw_depth", "fx_update", "fx_update_remaining", "fx_update_nonsprite",
             "fx_update_portalled", "fx_update_shadowing", "fx_post_update", "fx_set_shadow_camera"):
    if name.startswith("r_"):
        inputs = [batch_case(size, ticket, 1, 0, 0, missing)
                  for size, ticket, missing in itertools.product((208, 209), (4, 5, 6, 0xFFFFFFFF), (False, True))]
    else:
        inputs = [batch_case(size, 0, enabled, first, last)
                  for size, enabled, first, last in itertools.product((208, 209), (0, 1), (0, 4), (0, 8))]
    CASES.append({"symbol": f"?{name}Callback@@YAHPEAD@Z", "ret": "int", "observe": CALLS, "inputs": inputs})


THREAD = "KERNEL32.dll!GetCurrentThreadId"
DRAW = {"Dvar_GetBool": "q", "FX_GenerateVerts": "q", "FX_DrawSpriteElems": "qi", "sub_1425DBFC0": "ii",
        "sub_1425C8F20": "q", "sub_1415D0D90": "q", "R_UpdateSceneEntBounds": "qi", "sub_141E179D0": "qq",
        "FX_ProcessCmd_SpawnEffect": "q", "jqFreeBatchData": "qq", THREAD: ""}


def sprite_args(mu):
    # The third parameter is unused. Check the byte in R9 and the remaining five arguments on the stack.
    stack = mu.reg_read(UC_X86_REG_RSP)
    args = struct.unpack("<H6xI4xI4xI4xI", mu.mem_read(stack + 40, 36))
    _MACHINES[id(mu)].observed.append((mu.reg_read(UC_X86_REG_R9) & 255, *args))


def effect_case(size, mode, thread=300):
    def setup(w):
        batch_case(size, 0, 0, 10, 20)["setup"](w)
        w.u64(TLS_BLOCK + 0x2B0, thread)
        w.u64(syms.va("s_mainThreadId"), 100)
        w.u64(syms.va("unk_159804838"), 200)
        for i, address in enumerate(("147D47998", "147D47928", "147D47940")):
            w.u64(syms.va("unk_" + address), 0x10002000 + i)
        cmd = SCRATCH + (0x24 if size <= 208 else 0x400)
        system = SCRATCH + (0x1000 if size <= 208 else 0x2000)
        w.u32(system + 0x8FC, 0xFFFFFFFF if mode == 0 else mode)
        w.u32(cmd + 0x4C, 133)
        w.write(cmd + 0x54, struct.pack("<BBH4i", 77, 1, 65530, 92, 71, 512, -3))
        w.u64(SCRATCH + 8, SCRATCH + 0x600)
        w.u32(SCRATCH + 0x614, mode % 4)
        w.u32(syms.va("unk_147C8D6FC"), 2)
        w.u64(syms.va("g_fx_systemPool"), COUNTER + 0x100)
        client = mode % 2
        w.write(cmd + 0x73, bytes([client]))
        w.u32(COUNTER + 0x100 + 0x2D90 * client + 0xB24, int(mode > 2))
        w.u32(cmd + 0x30, 0x7FF if mode != 3 else 0)
        w.u32(cmd + 0x38, 0x1FF if mode != 4 else 0)
        w.u32(cmd + 0x6C, 0x3FF if mode != 5 else 0)
        w.u32(cmd + 0x14, mode + 11)
        w.u64(syms.va("unk_14946D4E0"), SCRATCH + 0x5000 if mode else 0)
        for i, level in enumerate((0.1, 0.5, -2.0, 1.0)):
            at = SCRATCH + 0x5000 + 0x200 * i
            w.u64(at + 0x50, at + 0x200 if i < 3 else 0)
            w.u64(at + 0x80, at + 0x100)
            w.u32(at + 0x98, i + 32)
            w.write(at + 0x1BC, struct.pack("<f", level))

    def enabled(mu):
        return mode != mu.reg_read(UC_X86_REG_RCX) - 0x10002000 + 1

    fakes = {name: lambda mu: None for name in DRAW}
    fakes.update({THREAD: lambda mu: 300, "Dvar_GetBool": enabled, "FX_DrawSpriteElems": sprite_args,
                  "sub_1425DBFC0": lambda mu: mode & 1, "sub_141E179D0": lambda mu: mode % 3})
    return {"args": [SCRATCH], "setup": setup, "fakes": fakes}


for name in ("fx_draw", "fx_draw_shadowing", "fx_draw_nonsprite", "fx_spawn", "fx_marks_draw", "dobj_bound"):
    threads = (0, 100, 200, 300) if name in ("fx_draw", "fx_draw_shadowing") else (300,)
    CASES.append({"symbol": f"?{name}Callback@@YAHPEAD@Z", "ret": "int", "observe": DRAW,
                  "inputs": [effect_case(*params) for params in itertools.product((208, 209), range(9), threads)]})


def shadow_range(mu):
    data = mu.reg_read(UC_X86_REG_RCX)
    listing, part, client = struct.unpack("<3Q", mu.mem_read(data, 24))
    current, end = struct.unpack("<2Q", mu.mem_read(listing, 16))
    index = struct.unpack("<I", mu.mem_read(part, 4))[0]
    _MACHINES[id(mu)].observed.append((current, end, index, bytes(mu.mem_read(client, 4))))
    mu.mem_write(listing, struct.pack("<Q", current + 8 * (index + 2)))


def bsp_case(size, partition, enabled, pending):
    def setup(w):
        batch_case(size, 0, 0, 10, partition)["setup"](w)
        view = COUNTER + 0x1000
        cmd = SCRATCH + (0x24 if size <= 208 else 0x400)
        w.u64(cmd, view)
        w.write(view + 0xB2674, bytes([partition + 3]))
        w.u32(view + 0x398, 17)
        w.u64(syms.va("unk_1486EFDA0"), SCRATCH + 0x1800)
        w.write(SCRATCH + 0x1B04, struct.pack("<6i", 1, 5, 22, 70, 92, 6))
        w.u64(syms.va("r_sortDrawSurfsBsp"), 0x101010101)
        w.u64(syms.va("unk_143141BA0"), pending << 32)
        for i in (0, 7, 26, 28, 10, 12, 47, 48, 49):
            w.u32(syms.va("unk_14B148154") + 4 * i, i + 1)
            w.u64(syms.va("unk_14B148428") + 8 * i, COUNTER + 0x10000 * (i + 1))

    return {"args": [SCRATCH], "setup": setup, "fakes": {"R_AddAllBspDrawSurfacesCamera": lambda mu: None,
            "Dvar_GetBool": lambda mu: enabled, "sub_141D8D9B0": lambda mu: None, "sub_141D709F0": shadow_range,
            "jqFreeBatchData": lambda mu: None}}


for name in ("r_add_bspCallback", "r_add_bsp_sunCallback"):
    CASES.append({"symbol": f"?{name}@@YAHPEAD@Z", "ret": "int",
                  "observe": {"R_AddAllBspDrawSurfacesCamera": "qib", "Dvar_GetBool": "q",
                              "sub_141D8D9B0": "qq", "jqFreeBatchData": "qq"},
                  "inputs": [bsp_case(*args) for args in itertools.product((208, 209), (0, 1, 2), (0, 1), (0, 1))]})


def lod_case(size, mode, first, count):
    def setup(w):
        batch_case(size, 0, 0, 10, 20)["setup"](w)
        cmd = SCRATCH + (0x24 if size <= 208 else 0x400)
        w.write(cmd, struct.pack("<QB3x3f4xII", SCRATCH + 0x800, mode, 1.0, -2.5, 3.25, first, count))
        w.u32(SCRATCH + 0xB98, size & 1)
        for i in range(5):
            at = syms.va("unk_14B19C200") + 0xA0 * i
            obj = SCRATCH + 0x1000 + i * 0x200
            w.write(at, struct.pack("<4f", i + 0.5, 3.7 * i, -8, i + 1.25))
            w.u32(at + 0x5C, int(i == 2))
            w.u64(at + 0x70, obj)
            w.u64(obj + 0x18, obj + 0x40)
            w.write(obj + 0x122, bytes([i]))
            for j in range(4):
                model = SCRATCH + 0x4000 + 0x200 * j
                w.u64(obj + 0x40 + j * 8, model if j != 1 else 0)
                w.write(model + 0xF0, struct.pack("<f", 8.33 * j + 1.23))
    return {"args": [SCRATCH], "setup": setup}


CASES.append({"symbol": "?r_request_scenemodel_lodsCallback@@YAHPEAD@Z", "ret": "int",
              "fakes": {"R_RequestAllSceneModelLods": lambda mu: None, "XModelGetLodForDist": lambda mu: 0,
                        "jqFreeBatchData": lambda mu: None},
              "observe": {"R_RequestAllSceneModelLods": "iqii", "XModelGetLodForDist": "qqfffi", "jqFreeBatchData": "qq"},
              "inputs": [lod_case(size, mode, *span) for size, mode, span in
                         itertools.product((208, 209), (0, 1), ((0, 0), (0, 5), (1, 3), (4, 1), (0xFFFFFFFE, 2)))]})
