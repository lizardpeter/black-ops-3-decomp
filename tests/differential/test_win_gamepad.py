"""Hand-written cases for win32/win_gamepad.cpp.

GPad_StopRumbles: a port (0..3) whose entry has random enabled flag, device (-2..9, so XInput, libScePad and
neither) and motor words; s_gamePadDevices holds random handles. XInputSetState and scePadSetVibration are
imports: they are faked by import name and observed with the handle and the bytes passed (the vibration words, or
the two-byte pad parameter), so the device chosen, the handle and the data sent are compared, as are the
cleared motor words.

Mutation check: see the commit adding this file.
"""
import random
import struct

import syms
from harness import _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX

SYM = "?GPad_StopRumbles@@YAXH@Z"


def _send(name, size):
    def fn(mu):
        _MACHINES[id(mu)].observed.append(
            (name, mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF, bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RDX), size))))
        return 0
    return fn


def inputs():
    r = random.Random(0x1423BB7E0)
    out = []
    for _ in range(160):
        port = r.randrange(0, 4)
        enabled = r.choice([0, 1, 1])
        device = r.choice([-2, -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9])
        motors = (r.randrange(0, 0x10000), r.randrange(0, 0x10000))
        handles = [r.randrange(0, 1 << 32) for _ in range(16)]

        def setup(w, port=port, enabled=enabled, device=device, motors=motors, handles=handles):
            pad = syms.va("s_gamePads") + port * 0x70
            w.write(pad, bytes([enabled]))
            w.write(pad + 4, struct.pack("<i", device))
            w.write(pad + 0x58, struct.pack("<2H", *motors))
            w.write(syms.va("s_gamePadDevices"), struct.pack("<16I", *handles))

        out.append({"args": [port], "setup": setup})
    return out


CASES = [{"symbol": SYM, "ret": "void", "inputs": inputs(),
          "fakes": {"XINPUT9_1_0.dll!XInputSetState": _send("XInputSetState", 4), "libScePad.dll!scePadSetVibration": _send("scePadSetVibration", 2)}}]
