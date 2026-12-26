"""Audio driver queues and decoder wakeups."""
import struct

from harness import _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX

G_SD = 0x14C764280
POOL = 0x14D522400
INTERFACES = 0x14C7676A0
ACTIVE = 0x14D509780


def swap(index, pending, head):
    def setup(w):
        w.u64(G_SD + 0xDCFB00 + index * 8, pending)
        w.u64(G_SD + 0xDCFF80 + index * 8, POOL + 0x30)
        w.u64(G_SD + 0xDA5518, head)
        w.u32(G_SD + 0x1096600, 8)
        w.write(POOL + 0x30, b"\xCD" * 16)

    return {"args": [POOL + index * 0x1F0], "setup": setup}


def update(slot):
    def callback(mu):
        _MACHINES[id(mu)].observed.append(("update", slot))
    return callback


def decoder_thread(rounds, slots):
    # Distinct notification targets, all faked.
    callbacks = [0x14234AD90, 0x14234ADC0, 0x14234AEE0]

    def setup(w):
        w.u32(ACTIVE, int(rounds != 0))
        w.u64(ACTIVE + 16, 12345)
        w.write(ACTIVE + 8, struct.pack("<ff", 1.125, 0.375))
        for i in range(11):
            w.u64(INTERFACES + 0x70 * i + 0x60, callbacks[i % 3] if i in slots else 0)

    def wait(mu):
        machine = _MACHINES[id(mu)]
        machine.observed.append(("wait", mu.reg_read(UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF))
        if sum(call[0] == "wait" for call in machine.observed) == rounds:
            machine._emulated_write(ACTIVE, bytes(4))
        return 0

    return {"args": [3], "setup": setup,
            "fakes": {"KERNEL32.dll!WaitForSingleObject": wait, **{a: update(i) for i, a in enumerate(callbacks)}}}


def readiness(index, param, prior, which, count, frames):
    address = POOL + index * 0x1F0

    def setup(w):
        decoder = G_SD + 0x3900
        w.u64(G_SD + 0xDCFF80 + 8 * index, param)
        w.u64(address + 0x20, prior)
        w.u64(address + 0xA8, decoder if which == 1 else 0)
        w.u64(address + 0xB0, decoder if which == 2 else 0)
        w.u32(decoder + 0x8084, count)
        w.u32(decoder + 0x18, frames)

    return {"args": [address], "setup": setup}


CASES = [
    {"symbol": "?sub_142342580@@YA_NPEAUsd_voice@@@Z", "ret": "char",
     "inputs": [readiness(i, param, prior, which, n, total) for i in (0, 143)
                for param, prior in ((0, 1), (POOL, 1), (POOL, 0)) for which in range(3)
                for n, total in ((0, 1), (127, 127), (255, 4096), (256, 4096))]},
    {"symbol": "?sub_14265BE10@@YAXPEAUsd_voice@@@Z", "ret": "void",
     "inputs": [swap(i, pending, head) for i in (0, 49, 143) for pending in (0, POOL + 0x60)
                for head in (0, POOL + 0x90)]},
    {"symbol": "?SD_DecoderThreadMain@@YAXI@Z", "ret": "void",
     "inputs": [decoder_thread(n, slots) for n in (0, 1, 2, 5) for slots in ((), (0, 8, 10), range(11))]},
]
