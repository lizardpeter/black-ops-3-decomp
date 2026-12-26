"""Store split-screen controller mappings and primary-client selection."""
import struct

import syms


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
