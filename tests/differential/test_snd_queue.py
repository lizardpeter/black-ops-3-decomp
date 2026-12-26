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
CALLBACK = 0x142348F10  # use SND_ProcessCLQueue as a stand-in notification target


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

FREE = POOL + 0x100418
SPAM = 0x15A122D04
ERROR = 0x148DEE2F0


def add(used, available, size, depth=0, invalid=False, delay=None, error=False):
    def setup(w):
        init_queue(w, used, CALLBACK, depth)
        w.u64(POOL + 16, POOL)
        w.u64(FREE, THIRD if available else 0)
        w.u64(THIRD + 16, SECOND + 2 * 0x8020)
        w.write(0x1433BFD80, struct.pack("<II", 0x23459870 if invalid else 0x23459876, 1))
        w.write(SPAM, bytes([int(available)]))
        w.u32(ERROR, int(error))

    def sleep(mu):
        calls = _MACHINES[id(mu)].observed
        calls.append(("sleep", mu.reg_read(UC_X86_REG_RCX), bytes(mu.mem_read(SPAM, 1))))
        if sum(call[0] == "sleep" for call in calls) == delay:
            _MACHINES[id(mu)]._emulated_write(FREE, struct.pack("<Q", THIRD))

    return {"args": [QUEUE, 0x12345678, size, bytes(range(1, size + 1)) if size else 0],
            "setup": setup, "fakes": {"KERNEL32.dll!Sleep": sleep}}


ATTEMPTS = [add(used, available, size, depth) for used in (None, 0, 9, 0x7FF0, 0x8000)
            for available in (False, True) for size in (0, 8, 9) for depth in (0, 2)]
ATTEMPTS.append(add(8, True, 3, invalid=True))
ADD = {"observe": {"Com_Error_": "siisi"}, "fakes": {**LOCK, CALLBACK: notify, "Com_Error_": lambda mu: None}}
CASES.extend([
    {"symbol": "?sub_14234BA90@@YA_NPEAUSndCommandQueue@@IIPEBX@Z", "ret": "char", **ADD,
     "inputs": ATTEMPTS},
    {"symbol": "?SND_QueueAdd@@YAXPEAUSndCommandQueue@@IIPEBX@Z", "ret": "void", **ADD,
     "inputs": ATTEMPTS + [add(None, False, 8, delay=delay, error=error)
                           for delay in (1, 3, 99, 100) for error in (True, False)]},
])
