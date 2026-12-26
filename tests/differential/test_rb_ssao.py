"""Ambient occlusion mode and texture choices: ordinary, disabled and off-screen views and no view."""
import itertools

import syms
from harness import SCRATCH

STATE = SCRATCH
VIEW = SCRATCH + 0x10000
TARGETS = syms.va("unk_144F55D60")


def selection(mode, disabled, frame, gpus, surface, sized):
    def setup(w):
        w.u64(syms.va("gfx_renderTargetState"), TARGETS)
        w.write(TARGETS + 26 * 0xAE0 + 0xA8A, bytes([sized]))
        w.u32(STATE + 0x1D40, surface)
        w.u64(STATE + 0x80F0, SCRATCH)
        w.u32(SCRATCH + 0x8A364, frame)
        w.u64(syms.va("unk_1486BF5A0"), 0x100000003)
        w.u32(syms.va("dx_gpuCount"), gpus)
        if disabled:
            w.write(VIEW + disabled, b"\x80")
    return {"args": [STATE, VIEW if disabled is not None else 0], "setup": setup,
            "fakes": {"Dvar_GetInt": lambda mu: mode}}


def selection_inputs(predicate):
    out = []
    for mode, disabled in itertools.product((-1, 0, 1, 2, 3, 4, 5, 6, 0x80000000), (None, 0, 0x3A0, 0xB24C8)):
        if predicate:
            for gpus in (-1, 1, 2):
                case = selection(mode, disabled, 0, gpus, 0, 0)
                case["args"] = case["args"][1:]
                out.append(case)
        else:
            for frame, sized in itertools.product((0, 1, 2, 3, 0xFFFFFFFE, 0xFFFFFFFF), (0, 1)):
                out.append(selection(mode, disabled, frame, 1, frame % 8, sized))
    return out


CASES = [{"symbol": symbol, "ret": ret, "inputs": selection_inputs(ret == "char"), "observe": {"Dvar_GetInt": "q"}}
         for symbol, ret in (("?sub_141D6DCC0@@YA_NPEBD@Z", "char"), ("?sub_141D6DD20@@YAGPEADPEBD@Z", "short"),
                             ("?sub_141D6DDB0@@YAPEBQEAXPEADPEBD@Z", "int64"))]
