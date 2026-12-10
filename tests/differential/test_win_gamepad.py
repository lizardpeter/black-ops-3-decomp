"""Hand-written cases for win32/win_gamepad.cpp.

GPad_StopRumbles: a port (0..3) whose entry has random enabled flag, device (-2..9, so XInput, libScePad and
neither) and motor words; s_gamePadDevices holds random handles. XInputSetState and scePadSetVibration are
imports: they are faked by import name and observed with the handle and the bytes passed (the vibration words, or
the two-byte pad parameter), so the device chosen, the handle and the data sent are compared, as are the
cleared motor words.

GPad_UpdateRumbles: also random Settings_GetInt answers (faked, observed with its arguments), the two local
clients' controllerIndex / localClientNum / lastInput (and the entry before the array, which the original reads
when no client owns the port), and lowRumble / highRumble (0..1, and some outside it); the motor words written and
what reaches each device are compared.

Mutation check: see the commits adding these cases.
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


UPDATE = "?GPad_UpdateRumbles@@YAXH@Z"


def _settings(value):
    def fn(mu):
        _MACHINES[id(mu)].observed.append(("Settings_GetInt", mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,
                                           mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF))
        return value
    return fn


def update_inputs():
    r = random.Random(0x1423BB860)
    out = []
    for _ in range(240):
        port = r.randrange(0, 4)
        enabled = r.choice([0, 1, 1])
        device = r.choice([-1, 0, 1, 3, 4, 5, 7, 8])
        rumble = r.choice([0, 1, 1, 1, 2])
        levels = [r.choice([0.0, 1.0, r.random(), r.random(), r.uniform(-0.5, 1.5)]) for _ in range(2)]
        states = [(r.choice([port, port, r.randrange(-1, 4)]), r.randrange(-1, 2), r.choice([0, 0, 1, 3]))
                  for _ in range(3)]  # entries -1, 0, 1
        handles = [r.randrange(0, 1 << 32) for _ in range(16)]

        def setup(w, port=port, enabled=enabled, device=device, levels=levels, states=states, handles=handles):
            pad = syms.va("s_gamePads") + port * 0x70
            w.write(pad, bytes([enabled]))
            w.write(pad + 4, struct.pack("<i", device))
            w.write(pad + 0x50, struct.pack("<2f", *levels))
            w.write(pad + 0x58, struct.pack("<2H", 0x1111, 0x2222))
            w.write(syms.va("s_gamePadDevices"), struct.pack("<16I", *handles))
            base = syms.va("clientGameStates")
            for i, (ctrl, lc, last) in zip((-1, 0, 1), states):
                entry = base + 0x24 * i
                w.write(entry + 4, struct.pack("<2i", lc, ctrl))
                w.write(entry + 0x18, struct.pack("<i", last))

        out.append({"args": [port], "setup": setup, "fakes": {"Settings_GetInt": _settings(rumble)}})
    return out


CASES = [{"symbol": SYM, "ret": "void", "inputs": inputs(),
          "fakes": {"XINPUT9_1_0.dll!XInputSetState": _send("XInputSetState", 4), "libScePad.dll!scePadSetVibration": _send("scePadSetVibration", 2)}},
         {"symbol": UPDATE, "ret": "void", "inputs": update_inputs(),
          "fakes": {"XINPUT9_1_0.dll!XInputSetState": _send("XInputSetState", 4),
                    "libScePad.dll!scePadSetVibration": _send("scePadSetVibration", 2)}}]
