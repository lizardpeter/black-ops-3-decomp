"""Store animation definitions. Observe asset, string, error and allocator calls."""
from struct import pack, pack_into

from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8

from harness import HEAP, SCRATCH


ALLOC = SCRATCH + 0x200
GET_NAME = 0x14137DF20
GET_PARTS = 0x1414DC380
ERROR = 0x142210B90
ALLOC_INDEX = 0x14136C8F0
FREE_INDEX = 0x14136CB10
FREE_INFO = 0x1423FE440
STRNCMP = "api-ms-win-crt-string-l1-1-0.dll!strncmp"


def entries(i):
    buf = bytearray(b"\xcc" * 0x400)
    pack_into("<Q", buf, 0x18, HEAP + 0x300 if i % 3 else 0)
    pack_into("<H", buf, 0x30 + 24, 0)
    pack_into("<H", buf, 0x30 + 48, 1)
    pack_into("<H", buf, 0x38 + 24, 0x10 if i % 2 else 0)
    return bytes(buf)


def alloc(mu):
    return HEAP + (0xE00 if mu.reg_read(UC_X86_REG_RCX) == 17 else 0x100)


def allocations():
    def setup(i):
        def init(w):
            w.write(ALLOC, b"\xc3")
            w.u64(0x1599B6F88, HEAP if i % 2 else HEAP + 0x200)
            w.u32(0x1599B6F84, 0x1000 if i % 5 else 0x100)
            w.u64(0x1599B7098, 0x12345678)
        return init

    for i in range(64):
        yield {"args": [b"Tree\0" + b"\xcc" * 0xF00, i % 21 + 1, i % 6, int(i % 3 != 0), ALLOC],
               "setup": setup(i)}


def tree_pool(w):
    w.u64(0x143B1F380, HEAP)


def value_lookup():
    for i in range(25):
        buf = bytearray(0x300)
        pack_into("<I4xQ", buf, 8, 5 if i % 6 else 0, HEAP + 0x200)
        for j in range(1, 4):
            pack_into("<HHH", buf, 0x2C + 24 * j, 1 + j, 2, j - 1)
        for j, name in enumerate((b"root", b"rate", b"goaltime", b"goalweight", b"abcdefghijklmnop")):
            pack_into("<16sf", buf, 0x200 + 20 * j, name, j + 0.5)
        for name in (b"rate", b"goalweight", b"goaltime", b"missing", b"RATE", b"abcdefghijklmnopQ"):
            yield [bytes(buf), i % 4, name + b"\0", b"\xcc" * 8]


def compare_names(mu):
    n = mu.reg_read(UC_X86_REG_R8)
    a, b = (bytes(mu.mem_read(mu.reg_read(reg), n)).split(b"\0")[0] for reg in (UC_X86_REG_RCX, UC_X86_REG_RDX))
    return (a > b) - (a < b)


CASES = [
    {"symbol": "?XAnimCreate@@YAXPEAUXAnim@@HPEBD@Z", "ret": "void",
     "observe": {GET_NAME: "siii", GET_PARTS: "isbi"},
     "fakes": {GET_NAME: lambda mu: 37, GET_PARTS: lambda mu: 0x142345670},
     "inputs": [[entries(i), i % 12, b"Walk" + b"x" * i + b"\0"] for i in range(60)]},
    {"symbol": "?XAnimBlend@@YAXPEAUXAnim@@HPEBDIII@Z", "ret": "void",
     "observe": {GET_NAME: "siii", ERROR: "siis"}, "fakes": {GET_NAME: lambda mu: 113, ERROR: lambda mu: 0},
     "inputs": [[entries(i), 2, b"Turn\0", 3, i % 8, flag] for i in range(24) for flag in (0, 4, 0x10, 0x1012)]},
    {"symbol": "?XAnimCreateAnimsWithValues@@YAPEAUXAnim@@PEBDHH_NP6APEAX_K@Z@Z", "ret": "int64",
     "observe": {ALLOC: "q", GET_NAME: "siii"}, "fakes": {ALLOC: alloc, GET_NAME: lambda mu: 527},
     "inputs": list(allocations())},
    {"symbol": "?XAnimCreateTree@@YAPEAUXAnimTree@@PEAUXAnim@@H@Z", "ret": "int64",
     "observe": {ALLOC_INDEX: "i"}, "fakes": {ALLOC_INDEX: lambda mu: 3},
     "inputs": [{"args": [b"\xcc" * 256, i], "setup": tree_pool} for i in range(-8, 32)]},
    {"symbol": "?XAnimFreeTree@@YAXPEAUXAnimTree@@H@Z", "ret": "void",
     "observe": {FREE_INFO: "qii", FREE_INDEX: "ii"}, "fakes": {FREE_INFO: lambda mu: 0, FREE_INDEX: lambda mu: 0},
     "inputs": [{"args": [pack("<QIi", HEAP, i % 3, -1), i - 8],
                 "setup": lambda w, i=i: w.u64(0x143B1F380, HEAP - 28 * i)} for i in range(40)]},
    {"symbol": "?XAnimGetParamValue@@YA_NPEBUXAnim@@HPEBDPEAM@Z", "ret": "char",
     "observe": {STRNCMP: "qqi"}, "fakes": {STRNCMP: compare_names}, "inputs": list(value_lookup())},
]
