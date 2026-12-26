"""The sound buffer pool, submission and recursive queue locking."""
import struct

from harness import _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX

POOL = 0x14348C9E0
QUEUE = 0x14358CE38
FIRST = POOL + 0x18
SECOND = FIRST + 0x8020
THIRD = SECOND + 0x8020
THREAD = 111
CALLBACK = 0x142348F10  # use SND_CommandCG as a stand-in notification target


def notify(mu):
    queue = mu.reg_read(UC_X86_REG_RCX)
    _MACHINES[id(mu)].observed.append(("notify", queue, bytes(mu.mem_read(queue, 0x38))))


def init_queue(w, used, callback, depth):
    w.write(QUEUE, struct.pack("<QIIQQQQQ", THREAD if depth else 0, depth, 0, QUEUE,
                               FIRST if used is not None else 0, SECOND, POOL, callback))
    w.write(FIRST, struct.pack("<II", 0x1234FFFF, used or 0))


def flush(used, callback, depth):
    return {"args": [QUEUE], "setup": lambda w: init_queue(w, used, callback, depth)}


LOCK = {"KERNEL32.dll!GetCurrentThreadId": lambda mu: THREAD}
CASES = [
    {"symbol": "?SND_QueueBuffersInit@@YAXPEAUSndQueueBuffers@@@Z", "ret": "void",
     "fakes": LOCK, "inputs": [{"args": [POOL], "setup": lambda w: w.write(POOL, b"\xAB" * 0x100420)}]},
    {"symbol": "?SND_QueueFlush@@YAXPEAUSndCommandQueue@@@Z", "ret": "void",
     "fakes": {**LOCK, CALLBACK: notify},
     "inputs": [flush(used, callback, depth) for used in (None, 0, 8, 0x8000)
                for callback in (0, CALLBACK) for depth in (0, 1, 3)]},
]
