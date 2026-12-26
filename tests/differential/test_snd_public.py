"""Commands sent to the sound thread. Compare payload fields, skipping trailing struct padding."""
import struct

from harness import _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9


def queue_add(mu):
    queue, command, size, data = (mu.reg_read(r) for r in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9))
    length = {3: 12, 0x15: 68}.get(command, size)
    _MACHINES[id(mu)].observed.append(("queue", queue, command, size, bytes(mu.mem_read(data, length))))


def orientation(mu):
    _MACHINES[id(mu)].observed.append(("orientation", mu.reg_read(UC_X86_REG_RCX)))
    for start, count, register in ((0, 3, UC_X86_REG_RDX), (3, 9, UC_X86_REG_R8), (12, 3, UC_X86_REG_R9)):
        mu.mem_write(mu.reg_read(register), struct.pack(f"<{count}f", *range(start, start + count)))


def state(client, ent, active=True, valid=True, count=27, skip=False):
    handle = (client << 34) | (27 << 29) | ent
    return {"args": [handle], "setup": lambda w: w.u32(0x1440E38F0 + 0x1078 * client, 0x21 if active else 1),
            "fakes": {"sub_1410D8C60": lambda mu: int(valid), "sub_1410D5B40": lambda mu: count,
                      "sub_1410C4230": lambda mu: 0x100002003 | (skip << 37)}}


HANDLES = [0, 1, 0xFFF, 0x123456789ABC, 0xFFFFFFFFFFFFFFFF]
ADD = {"SND_QueueAdd": queue_add}
CASES = [
    {"symbol": "?SND_StopSoundAliasOnEnt@@YAX_KI@Z", "ret": "void", "fakes": ADD,
     "inputs": [[handle, alias] for handle in HANDLES for alias in (0, 7, 0xFFFFFE89)]},
    {"symbol": "?SND_StopSoundsOnEnt@@YAX_K@Z", "ret": "void", "fakes": ADD, "inputs": [[h] for h in HANDLES]},
    {"symbol": "?SND_SetGlobalFutz@@YAXPEBDH@Z", "ret": "void", "fakes": ADD,
     "inputs": [[name, location] for name in (0, b"\0", b"Radio\0", b"mobile\0") for location in (0, 1, -1)]},
    {"symbol": "?SND_SetEntState@@YAX_K@Z", "ret": "void",
     "fakes": {**ADD, "CG_GetSoundEntityOrientation": orientation},
     "observe": {"sub_1410D8C60": "q", "sub_1410D5B40": "q", "sub_1410C4230": "ii"},
     "inputs": [state(client, ent, **variant) for client in (0, 1) for ent in (1, 0x812, 0xFFF)
                for variant in ({}, {"active": False}, {"valid": False}, {"count": 3}, {"count": 59}, {"skip": True})]},
]
