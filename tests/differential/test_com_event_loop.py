"""Hand-written cases for Com_EventLoop (qcommon/common.cpp) and CL_KeyState (client/cl_input.cpp).

Com_EventLoop: Sys_GetEvent is faked to hand out 0 to 6 random events and then the empty one; keys and characters from each
controller and from none, console text, and unknown types (Com_Error_ is noted and returns). Which windows take the characters, the
console's completion, the connection's state, the client's context and what the callee answers are random. With the dvar set and
commands allowed the queue isn't asked.
CL_KeyState: buttons down since every kind of time (none, before the last frame, this one, later), with time counted already,
negative too, for frames of 0 to 100 ms; the button is compared as it is left.
"""
import random
import struct

import syms
from harness import SCRATCH, _MACHINES
from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RCX, UC_X86_REG_RDX

LOOP = "?Com_EventLoop@@YAX_N@Z"
TEXT = SCRATCH + 0x2000
STEP = {}


def _note(name, *regs):
    def fn(mu):
        _MACHINES[id(mu)].observed.append((name, *(mu.reg_read(r) & mask for r, mask in regs)))
        return 0
    return fn


INT, PTR = 0xFFFFFFFF, 0xFFFFFFFFFFFFFFFF
RCX, RDX, R8, R9 = UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9


def loop_inputs():
    r = random.Random(0x142212190)
    out = []
    for i in range(400):
        controllers = r.sample([0, 1, 5, 7], 2)
        events = []
        for _ in range(r.choice([0, 1, 1, 2, 3, 6])):
            kind = r.choice([1, 2, 2, 2, 3, r.choice([4, 9, -1])])
            events.append((r.choice([*controllers, *controllers, 3]) if kind != 2 else r.choice(controllers), r.randrange(1, 1 << 31), kind,
                           r.choice([8, 8, 0x60, 0x7E, 0x41, r.randrange(1 << 16)]), r.randrange(2), 0, TEXT if kind == 3 else 0))
        catchers = [r.choice([0, 0, 1, 1, 8, 0x10, 0x18, 0x20, 0x21, r.randrange(64)]) for _ in range(2)]
        states = [r.choice([0, 0, 0, 11]) for _ in range(2)]
        clients = r.choice([(0, 1), (0, 1), (0, -1), (1, 0)])
        contexts = [r.randrange(3) for _ in range(2)]
        choice, index = r.choice([0, 0x61]), r.choice([-1, 0, 3])
        typed, menus, ui = r.choice([0, 1, 1]), r.randrange(2), r.randrange(2)
        journal, allowed = r.choice([0, 0, 1, 2]), r.randrange(2)
        if any(e[2] == 2 for e in events) and -1 in clients:
            clients = (0, 1)

        def setup(w, controllers=controllers, catchers=catchers, states=states, clients=clients, contexts=contexts, choice=choice,
                  index=index, menus=menus):
            STEP[id(w.m.mu)] = 0
            for k in range(2):
                state = syms.va("clientGameStates") + 0x24 * k
                w.write(state + 4, struct.pack("<iii", clients[k], controllers[k], contexts[k]))
                w.write(syms.va("clientUIActives") + 0x1078 * k + 4, struct.pack("<ii", catchers[k], states[k]))
            w.write(syms.va("conDrawInputGlob"), bytes([choice]))
            w.write(syms.va("conDrawInputGlob") + 0x40, struct.pack("<i", index))
            w.write(syms.va("byte_1490E7A30"), bytes([menus]))
            w.write(syms.va("byte_14F2E0E25"), b"\0")
            w.write(syms.va("primaryLocalClient"), struct.pack("<i", 1))
            w.u64(syms.va("dvar_DC3DB9C4"), 0xD100)
            w.u64(syms.va("ui_enabled"), 0xD200)

        def get(mu, events=events):
            n = STEP[id(mu)]
            STEP[id(mu)] = n + 1
            at = mu.reg_read(RCX)
            mu.mem_write(at, struct.pack("<iiiiiiQ", *(events[n] if n < len(events) else (0, 99, 0, 0, 0, 0, 0))))
            return at

        def typed_into(mu, typed=typed):
            _note("char", (RCX, INT), (RDX, PTR), (R8, PTR), (R9, INT))(mu)
            return typed

        fakes = {"Sys_GetEvent": get, "Field_CharEvent": typed_into, "CL_KeyEvent": _note("key", (RCX, INT), (RDX, INT), (R8, INT), (R9, INT)),
                 "sub_142211E70": _note("packets"), "sub_14203C9A0": _note("menu", (RCX, INT), (RDX, INT)),
                 "?sub_1413E6580@@YAXHPEBD@Z": _note("console", (RCX, INT), (RDX, PTR)), "api-ms-win-crt-heap-l1-1-0.dll!free": _note("free", (RCX, PTR)),
                 "Com_Error_": _note("error", (RDX, INT), (R8, INT)), "WINMM.dll!timeGetTime": lambda mu: 5000,
                 "Dvar_GetInt": lambda mu, journal=journal: journal, "Dvar_GetBool": lambda mu, ui=ui: ui}
        out.append({"args": [allowed], "setup": setup, "fakes": fakes})
    return out


def key_inputs():
    r = random.Random(0x141397820)
    out = []
    for _ in range(300):
        now, frame = r.randrange(1000, 1 << 30), r.choice([0, 1, 4, 16, 17, 100])
        downtime = r.choice([0, now, now - frame, now - r.randrange(200), now + r.randrange(20)])
        msec = r.choice([0, 0, 1, frame, r.randrange(200), -r.randrange(200)])
        key = struct.pack("<iiIi???xf", r.choice([0, 0x57]), 0, downtime, msec, r.random() < 0.6, r.random() < 0.5, False, 0.5)

        def setup(w, now=now, frame=frame):
            w.u32(syms.va("com_frameTime"), now)
            w.u32(syms.va("cls_frametime"), frame)

        out.append({"args": [key], "setup": setup})
    return out


CASES = [{"symbol": LOOP, "ret": "void", "inputs": loop_inputs()},
         {"symbol": "?CL_KeyState@@YAMPEAUkbutton_t@@@Z", "ret": "float", "inputs": key_inputs()}]
