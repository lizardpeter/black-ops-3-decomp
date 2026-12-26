"""WASAPI endpoint and session notifications. Check the result pointer even at the call to AddRef."""
import struct

from harness import HEAP, SCRATCH, _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX

DEVICE = "CWinAudioDeviceNotifier"
SESSION = "CAudioSessionNotifier"
UNKNOWN_ID = bytes.fromhex("0000000000000000c000000000000046")
DEVICE_ID = bytes.fromhex("c9ee9179897e854d83906c703cec60c0")
SESSION_ID = bytes.fromhex("cc8a9124b364c1378ca974a66e9957a8")


def query(iid):
    def setup(w):
        w.u64(SCRATCH + 8, SCRATCH + 0x100)

    def add_ref(mu):
        # The third argument is the third pointer buffer. Only the session has stored its result yet.
        _MACHINES[id(mu)].observed.append((mu.reg_read(UC_X86_REG_RCX), bytes(mu.mem_read(HEAP + 0x2000, 8))))
        return 2

    return {"args": [struct.pack("<QI4x", SCRATCH, 1), iid, b"\xAA" * 8],
            "setup": setup, "fakes": {SCRATCH + 0x100: add_ref}}


CASES = []
for cls, supported in ((DEVICE, DEVICE_ID), (SESSION, SESSION_ID)):
    ids = [UNKNOWN_ID, DEVICE_ID, SESSION_ID, bytes(16)]
    for iid in (UNKNOWN_ID, supported):
        ids.extend(iid[:i] + bytes([value ^ 1]) + iid[i + 1:] for i, value in enumerate(iid))
    CASES.append({"symbol": f"?QueryInterface@{cls}@@QEAAJAEBU_GUID@@PEAPEAX@Z", "ret": "int",
                  "inputs": [query(iid) for iid in ids] + ([[0, 0, 0]] if cls == SESSION else [])})
    for op in ("AddRef", "Release"):
        CASES.append({"symbol": f"?{op}@{cls}@@QEAAKXZ", "ret": "int",
                      "inputs": [[struct.pack("<QIIQ", SCRATCH, n, 0xAAAAAAAA, SCRATCH + 16)]
                                 for n in (0, 1, 2, 100, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFE, 0xFFFFFFFF)]})
