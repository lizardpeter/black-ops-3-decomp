"""The cached transform for a sound entity, its perspective and requests on misses."""
import struct

from harness import SCRATCH, _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9

G_SND = 0x1433BFD80
PERSPECTIVE = 0x14BEFF378
NPC = 0x14B228FE4


def request(mu):
    args = [mu.reg_read(r) for r in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8)]
    payload = bytes(mu.mem_read(mu.reg_read(UC_X86_REG_R9), 8))
    _MACHINES[id(mu)].observed.append(("request", *args, payload))


def entity(handle, create=None, present=True, position=True, now=17, context=2, direct=False):
    def setup(w):
        w.u32(G_SND + 0x20, now)
        w.u32(PERSPECTIVE, 0x112233 if context is not None else 0)
        w.u32(NPC, 0x445566)
        w.u32(0x149331808, int(direct))
        if context is not None and context != -1:
            w.u64(G_SND + 0x28, SCRATCH)
            w.u32(SCRATCH + 0x48, 3)
            if context != -2:
                rows = SCRATCH + 0x1000
                w.u64(SCRATCH + 0x50, rows)
                w.u32(rows + 0x498 * context + 64, 0x112233)

        index = handle & 0xFFF
        if index <= 0x700:
            state = G_SND + 0x10880 + index * 0x160
            w.write(state, b"\xAA" * 0x160)
            w.u64(state + 0x100, handle if present else handle ^ (1 << 29))
            w.write(state + 0x11C, struct.pack("<15fII", *range(15), 17, int(position)))

    args = [handle]
    if create is not None:
        args.append(int(create))
    else:
        args.extend([struct.pack("<3f", 22, 23, 24), struct.pack("<3f", -1, 0, 1), bytes(range(36))])
    return {"args": args, "setup": setup}


HANDLES = [0, 25, 0x6FF, 0x700, 0xFFE, 0xFFF, (1 << 37) | 12, (1 << 28) | 5, (5 << 29) | 15]
CASES = [
    {"symbol": "?SND_FindEntState@@YAPEAUSndEntState@@_K_N@Z", "ret": "int64",
     "inputs": [entity(handle, create, present) for handle in HANDLES for create in (True, False)
                for present in (True, False)] +
               [entity(55, True, False, context=index, direct=direct)
                for index in (None, -1, -2, 0, 1, 2, 3) for direct in (False, True)]},
    {"symbol": "?SND_GetEntPosition@@YA_N_KPEAM11@Z", "ret": "char", "fakes": {"SND_QueueAdd": request},
     "inputs": [entity(handle, present=present, position=position) for handle in HANDLES
                for present in (True, False) for position in (True, False)]},
    {"symbol": "?SNDL_SetEntState@@YAX_KPEBM11@Z", "ret": "void",
     "inputs": [entity(handle, present=present, now=frame) for handle in HANDLES
                for present in (True, False) for frame in (0, 17, 18)]},
]
