"""Store split-screen controller mappings and primary-client selection."""
import random
import struct

import syms
from test_win_input import PS, i32, record, regs


def clients(flags, local, pads, ids, primary):
    def apply(w):
        for i in range(2):
            state = struct.pack("<5i16s", flags[i], local[i], pads[i], 17 + i, ids[i], b"\xAA" * 16)
            w.write(syms.va("clientGameStates") + i * 36, state)
        w.u32(syms.va("primaryLocalClient"), primary & 0xFFFFFFFF)
    return apply


def cases(args, primaries=(0, 1)):
    # Both pads can map to one controller during initialization. A matching
    # slot wins even if its being-used bit is clear.
    return [{"args": a, "setup": clients(flags, local, pads, ids, primary)}
            for flags in ((0, 0), (2, 3), (1, 4), (3, -1))
            for local, pads, ids in (((0, 1), (0, 1), (0, 1)), ((0, 1), (2, 2), (3, 2)),
                                     ((-1, 1), (1, 0), (1, 0)), ((1, -1), (3, -1), (2, 2)))
            for primary in primaries for a in args]


INDICES = [[i] for i in range(-1, 6)]
CASES = [
    {"symbol": "?Com_InitClientGameStates@@YAXXZ", "ret": "void", "inputs": cases([[]])},
    {"symbol": "?CL_ControllerIndexFromClientNum@@YAHH@Z", "ret": "int", "inputs": cases([[0], [1]])},
    {"symbol": "?Com_LocalClient_IsPrimary@@YA_NH@Z", "ret": "char", "inputs": cases(INDICES, (-1, 0, 1))},
    {"symbol": "?Com_LocalClients_NoneBeingUsed@@YA_NXZ", "ret": "char", "inputs": cases([[]])},
    {"symbol": "?Com_LocalClients_GetUsedControllerCount@@YAHXZ", "ret": "int", "inputs": cases([[]])},
    {"symbol": "?Com_ControllerIndex_GetLocalClientNum@@YAHH@Z", "ret": "int", "inputs": cases(INDICES)},
    {"symbol": "?Com_ControllerIndex_GetNetworkID@@YAHH@Z", "ret": "int", "inputs": cases(INDICES)},
    {"symbol": "?Com_ControllerIndexes_GetPrimary@@YAHXZ", "ret": "int", "inputs": cases([[]])},
    {"symbol": "?Com_NetworkID_GetLocalClientNum@@YAHH@Z", "ret": "int", "inputs": cases(INDICES)},
]


def input_cases(initializing):
    r = random.Random(0x208480)
    out = []
    for i in range(48 if initializing else 480):
        previous = r.randrange(4)
        delta = r.choice([0, 1, 100, 199, 200, 201, 900])
        mode = r.choice([0, 1, 2, 2, 2, 3, 18])
        player = r.choice([0, PS])
        flags = r.choice([0, 1, 0x20000000000000])
        check = r.choice([0, 1, 1])
        playing = r.choice([0, 0, 0, 2])
        entry = r.choice([0, 1, 1])
        initialized = r.choice([0, 1, 1, 1])
        slots = clients((1, 1), (0, 1), (i % 4, (i + 1) % 4), (0, 1), i % 2)

        def setup(w, slots=slots, previous=previous, mode=mode, flags=flags, playing=playing,
                  entry=entry, initialized=initialized):
            slots(w)
            for slot in range(2):
                w.write(syms.va("clientGameStates") + slot * 36 + 24, struct.pack("<ii", previous, 1000))
            w.write(syms.va("s_controllerModels"), struct.pack("<4H", 0x11, 0x2A, 0x344, 0xFBCD))
            w.u32(syms.va("com_sessionModeState"), mode)
            w.u32(syms.va("com_sessionModeInfo") + 48, entry)
            w.u32(syms.va("demo") + 0x98, playing)
            w.u32(syms.va("sys_timeInitialized"), initialized)
            w.u32(syms.va("sys_timeBase"), 100)
            w.write(PS, bytes(16) + struct.pack("<Q", flags))

        def model(mu):
            parent, path, persistent, create = regs(mu)
            key = bytes(mu.mem_read(path, 16)).split(b"\0")[0]
            record(mu, "model", parent & 0xFFFF, key, persistent & 255, create & 255)
            return ((parent & 0xFFFF) + len(key)) & 0xFFFF

        fakes = {
            "WINMM.dll!timeGetTime": lambda mu, t=1100 + delta: (record(mu, "clock"), t)[1],
            "sub_1422081C0": lambda mu: record(mu, "switch", i32(regs(mu)[0]), regs(mu)[1] & 255),
            "sub_141F01050": lambda mu, v=check: (record(mu, "check", i32(regs(mu)[0])), v)[1],
            "sub_141720810": lambda mu: record(mu, "notify", i32(regs(mu)[0]), i32(regs(mu)[1])),
            "CG_GetPredictedPlayerState": lambda mu, p=player: (record(mu, "state", i32(regs(mu)[0])), p)[1],
            "UI_Model_GetModelFromPath": model,
        }
        args = [] if initializing else [i % 2, r.randrange(4), int(i % 4 == 0)]
        out.append({"args": args, "setup": setup, "fakes": fakes})
    return out


CASES.extend([
    {"symbol": "?Com_LocalClient_LastInput_Set@@YAXHW4LastInput_t@@_N@Z", "ret": "void", "inputs": input_cases(False)},
    {"symbol": "?Com_LocalClient_LastInput_Init@@YAXXZ", "ret": "void", "inputs": input_cases(True)},
])
