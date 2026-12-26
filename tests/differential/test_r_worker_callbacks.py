"""Worker batch ordering, inline/external commands and effect update ranges."""
import itertools
import struct

import syms
from harness import SCRATCH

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
