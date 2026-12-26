"""Temporal AA and material time constants, including negative time and frame and version counter wrap."""
import itertools
import struct

import syms
from harness import SCRATCH


def view_inputs(time):
    states = []
    for fill in (0, 255):
        state = bytearray([fill]) * 0x8100
        struct.pack_into("<Q", state, 0x80F0, SCRATCH)
        states.append(bytes(state))

    out = []
    times = (0.0, -0.0, -1.625, 1.125, 42.375, 32767.999, 2.0 ** 24)
    for i, (mode, enabled, frame, tweak) in enumerate(itertools.product((-1, 0, 3, 4, 5, 6), (0, 1, 128), (0, 1, 0xFFFFFFFE, 0xFFFFFFFF), (0, 1))):
        def setup(w, frame=frame):
            w.u32(SCRATCH + 0x8A364, frame)
            w.u64(syms.va("r_smaaQuincunx"), 0x123456789)
        args = [states[(i // 2) % 2], enabled]
        if time:
            args.append(("f", times[i % len(times)]))
        out.append({"args": args, "setup": setup, "fakes": {"sub_141D634D0": lambda mu, mode=mode: mode,
                                                            "Dvar_GetBool": lambda mu, tweak=tweak: tweak}})
    return out


CASES = [
    {"symbol": "?R_SetGameTime@@YAXPEADEM@Z", "ret": "void", "inputs": view_inputs(True),
     "observe": {"sub_141D634D0": ""}},
    {"symbol": "?R_SetSubpixelOffset@@YAXPEADE@Z", "ret": "void", "inputs": view_inputs(False),
     "observe": {"sub_141D634D0": "", "Dvar_GetBool": "q"}},
]
