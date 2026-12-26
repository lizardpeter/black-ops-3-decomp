"""Renderer name keys and timed clear colours."""
import itertools
import struct

import syms
from harness import SCRATCH
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX

LOWER = "api-ms-win-crt-string-l1-1-0.dll!tolower"
TIME = "WINMM.dll!timeGetTime"


def lower(mu):
    x = mu.reg_read(UC_X86_REG_RCX) & 0xFF
    return x + 32 if 65 <= x <= 90 else x


def parse(mu):
    mu.mem_write(mu.reg_read(UC_X86_REG_RDX), b"\x10\xFF\x80\x22")


def clear_case(elapsed, initialized, session, string):
    def setup(w):
        w.u32(syms.va("sys_timeBase"), 0xFFFFF000)
        w.u32(syms.va("sys_timeInitialized"), initialized)
        w.u32(syms.va("com_sessionModeState"), 0x12345ABC)
        for i, name in enumerate(("r_clearColor", "r_clearColor2")):
            w.u64(syms.va(name), SCRATCH + i * 256)
        for i in range(3):
            at = SCRATCH + i * 256
            w.u32(at + 0x1C, 15 if session and i < 2 else 8 if string else 9)
            if string:
                w.u64(at + 0x28, SCRATCH + 0x1000 + i * 32)
                w.write(SCRATCH + 0x1000 + i * 32, f"0 1 0.{i} 1\0".encode())
            else:
                w.write(at + 0x28, struct.pack("<4B", i + 1, 0, 128 + i, 255))
    return {"args": [bytes(16)], "setup": setup, "fakes": {TIME: lambda mu: 0xFFFFF000 + elapsed,
            "Dvar_GetSessionModeSpecificDvarInternal": lambda mu: SCRATCH + 512, "sub_142398800": parse}}


CASES = [
    {"symbol": "?R_HashStringToLower@@YAIPEBD@Z", "ret": "int", "observe": {LOWER: "i"}, "fakes": {LOWER: lower},
     "inputs": [[bytes([c, 0])] for c in range(256)] + [[s] for s in (b"material/Example_90\0", b"A\0X", b"!" * 128 + b"\0")]},
    {"symbol": "?R_GetClearColor@@YA_NPEAM@Z", "ret": "char",
     "observe": {TIME: "", "Dvar_GetSessionModeSpecificDvarInternal": "qi", "sub_142398800": "s"},
     "inputs": [clear_case(*args) for args in itertools.product((0, 511, 512, 513, 1023, 1024, 0x1100, -1), (0, 1), (0, 1), (0, 1))]},
]
