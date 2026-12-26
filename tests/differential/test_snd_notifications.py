"""WASAPI endpoint and session notifications. Check the result pointer even at the call to AddRef."""
import struct

from harness import HEAP, SCRATCH, _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX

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


def notify(args, flag=0):
    def setup(w):
        w.u32(0x14D7FA920, flag)
        w.u64(0x14D7FA940, 0x12345678)

    def wake(mu):
        _MACHINES[id(mu)].observed.append(("SetEvent", mu.reg_read(UC_X86_REG_RCX), bytes(mu.mem_read(0x14D7FA920, 4))))
        return 1

    return {"args": [b"\xAB" * 24, *args], "setup": setup, "fakes": {"kernel32.dll!SetEvent": wake}}


PATH = "device\0".encode("utf-16-le")
CASES.extend([
    {"symbol": f"?OnDefaultDeviceChanged@{DEVICE}@@QEAAJHHPEB_W@Z", "ret": "int",
     "inputs": [notify([flow, role, path], flag) for flow in (0, 1, 2, -1) for role in (0, 1, 2, -1)
                for path, flag in ((PATH, 0), (0, 1))]},
    {"symbol": f"?OnSessionDisconnected@{SESSION}@@QEAAJH@Z", "ret": "int",
     "inputs": [notify([reason], flag) for reason in range(-1, 7) for flag in (0, 1)]},
])
for symbol, args in (
    (f"?OnDeviceStateChanged@{DEVICE}@@QEAAJPEB_WK@Z", [PATH, 8]),
    (f"?OnDeviceAdded@{DEVICE}@@QEAAJPEB_W@Z", [PATH]),
    (f"?OnDeviceRemoved@{DEVICE}@@QEAAJPEB_W@Z", [PATH]),
    (f"?OnPropertyValueChanged@{DEVICE}@@QEAAJPEB_WUSndPropertyKey@@@Z", [PATH, DEVICE_ID + bytes(4)]),
    (f"?OnDisplayNameChanged@{SESSION}@@QEAAJPEB_WPEBU_GUID@@@Z", [PATH, SESSION_ID]),
    (f"?OnIconPathChanged@{SESSION}@@QEAAJPEB_WPEBU_GUID@@@Z", [PATH, SESSION_ID]),
    (f"?OnSimpleVolumeChanged@{SESSION}@@QEAAJMHPEBU_GUID@@@Z", [("f", 0.5), 1, SESSION_ID]),
    (f"?OnChannelVolumeChanged@{SESSION}@@QEAAJIPEAMIPEBU_GUID@@@Z", [2, struct.pack("<ff", 0.1, 0.5), 1, SESSION_ID]),
    (f"?OnGroupingParamChanged@{SESSION}@@QEAAJPEBU_GUID@@0@Z", [DEVICE_ID, SESSION_ID]),
    (f"?OnStateChanged@{SESSION}@@QEAAJH@Z", [2]),
):
    CASES.append({"symbol": symbol, "ret": "int", "inputs": [notify(args), notify(args, flag=1)]})


def destroy(enumerator, flags):
    unregister, release = SCRATCH + 0x100, SCRATCH + 0x200

    def setup(w):
        w.u64(SCRATCH, SCRATCH + 0x10)
        w.u64(SCRATCH + 0x10 + 7 * 8, unregister)
        w.u64(SCRATCH + 0x10 + 2 * 8, release)

    def record(op):
        def call(mu):
            args = (mu.reg_read(UC_X86_REG_RCX),) if op == "release" else (mu.reg_read(UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_RDX))
            _MACHINES[id(mu)].observed.append((op, *args, bytes(mu.mem_read(HEAP, 24))))
            return 0x80004005
        return call

    return {"args": [struct.pack("<QQQ", 0, 1, enumerator), flags], "setup": setup,
            "fakes": {unregister: record("unregister"), release: record("release"), "sub_142CFDB50": record("delete")}}


CASES.append({"symbol": "?Destroy@CWinAudioDeviceNotifier@@QEAAPEAU1@I@Z", "ret": "int64",
              "inputs": [destroy(obj, flags) for obj in (0, SCRATCH) for flags in (0, 1, 2, 3, 0xFFFFFFFF)]})
