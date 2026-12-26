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
