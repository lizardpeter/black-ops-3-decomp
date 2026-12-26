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
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_XMM0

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


def _bits(value):
    return struct.unpack("<I", struct.pack("<f", value))[0]


def motion_cases(kind):
    r = random.Random(0x1423BB420)
    tests = []
    for i in range(200):
        port = i % 4
        raw = bytearray(r.randbytes(0x70))
        struct.pack_into("<4f", raw, 32, *(r.uniform(-1, 1) for _ in range(4)))
        raw[64:72] = bytes(r.randrange(2) for _ in range(8))
        values = {0x100: r.choice([0.0, 0.13, 0.5, 0.9]), 0x200: r.choice([0.0, 0.01, 0.25]),
                  0x300: r.choice([0.2, 0.4, 0.75]), 0x400: r.choice([0.0, 0.1, 0.2])}

        def setup(w, port=port, raw=bytes(raw)):
            w.write(syms.va("s_gamePads") + 0x70 * port, raw)
            for j, name in enumerate(("gpad_button_deadzone", "gpad_stick_deadzone_max",
                                      "gpad_stick_pressed", "gpad_stick_pressed_hysteresis"), 1):
                w.u64(syms.va(name), j * 0x100)

        def dvar(mu, values=values):
            key = mu.reg_read(UC_X86_REG_RCX)
            _MACHINES[id(mu)].observed.append(("Dvar_GetFloat", key))
            mu.reg_write(UC_X86_REG_XMM0, _bits(values[key]))

        def settings(mu):
            key, port = mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF, mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF
            _MACHINES[id(mu)].observed.append(("Settings_GetInt", key, port))
            return _bits({16: 0.35, 17: 0.75}[key])

        axes = [(0, 0), (32767, 0), (0, -32768), (32767, 32767), (-1, 1)]
        x, y = axes[i] if i < len(axes) else (r.randint(-32768, 32767), r.randint(-32768, 32767))
        state = struct.pack("<HBBhhhh", r.randrange(65536), i if i < 128 else 255, r.randrange(256),
                            x, y, r.randint(-32768, 32767), r.randint(-32768, 32767))
        left, right = ("f", r.choice([0, 32, 51, 64])), ("f", r.choice([0, 20.5, 48]))
        if i % 19 == 0:
            left = ("f", float("nan"))
        args = [port, state]
        if kind == "sticks":
            args += [left, right]
        elif kind == "convert":
            args = [x, y, b"\xCC" * 8, left]
        tests.append({"args": args, "setup": setup, "fakes": {
            "Dvar_GetFloat": dvar, "Settings_GetInt": settings, "Storage_IsFileReady": lambda mu, i=i: i % 3 == 0}})
    return tests


def last_input(client, mode):
    def setup(w):
        w.u32(syms.va("clientGameStates") + client * 36 + 24, mode)
    return setup


CASES.extend([
    {"symbol": "?GPad_UpdateDigitals@@YAXHPEBUXINPUT_GAMEPAD@@@Z", "ret": "void", "inputs": motion_cases("digitals")},
    {"symbol": "?GPad_UpdateAnalogs@@YAXHPEBUXINPUT_GAMEPAD@@@Z", "ret": "void", "inputs": motion_cases("analogs")},
    {"symbol": "?GPad_ConvertStickToVec2@@YAXFFPEAMM@Z", "ret": "void", "inputs": motion_cases("convert")},
    {"symbol": "?GPad_UpdateSticks@@YAXHPEBUXINPUT_GAMEPAD@@MM@Z", "ret": "void", "inputs": motion_cases("sticks")},
    {"symbol": "?GPad_InUse@@YA_NH@Z", "ret": "char",
     "inputs": [{"args": [i], "setup": last_input(i, mode)} for i in (0, 1) for mode in range(4)]},
])
