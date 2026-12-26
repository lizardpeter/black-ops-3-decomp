"""Type changes and equality suppression for UI model updates."""
import struct

from harness import SCRATCH, _MACHINES
import syms
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9


HUNK, OLD, COPY, ALLOC, FREE = (SCRATCH + i * 0x1000 for i in range(1, 6))


def setup(index, kind, bits):
    def apply(w):
        w.write(syms.va("s_modelNodePool") + 40 * index + 8, struct.pack("<i4xQ", kind, bits))
        w.u64(syms.va("s_modelStringHunk"), HUNK)
        w.u32(HUNK, index % 2)
        w.write(syms.va("s_modelAllocators") + (index % 2) * 40, struct.pack("<QQ", ALLOC, FREE))
        w.write(OLD, b"old\0")
    return apply


def notify(mu):
    index = mu.reg_read(UC_X86_REG_RCX) & 65535
    value = bytes(mu.mem_read(syms.va("s_modelNodePool") + 40 * index + 8, 16))
    text = _MACHINES[id(mu)].read_cstr(COPY) if value[0] == 5 else None
    _MACHINES[id(mu)].observed.append(("notify", index, value, text))


def allocate(mu):
    hunk, size, alignment, label = (mu.reg_read(r) for r in
                                    (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9))
    _MACHINES[id(mu)].observed.append(("alloc", hunk, size, alignment & 0xFFFFFFFF, _MACHINES[id(mu)].read_cstr(label)))
    return COPY


def release(mu):
    _MACHINES[id(mu)].observed.append(("free", mu.reg_read(UC_X86_REG_RCX), mu.reg_read(UC_X86_REG_RDX)))


def cases(args):
    return [{"args": [i, *a], "setup": setup(i, kind, value)} for i in (0, 1, 32, 401)
            for kind, value in ((0, 0), (1, 0), (1, 1), (3, 42), (3, 0xFFFFFFFF), (4, 0), (4, 0x3F800000),
                                (4, 0x7FC00000), (5, OLD), (5, 0)) for a in args]


FAKES = {"UI_Model_NotifySubscriptions": notify, ALLOC: allocate, FREE: release}
CASES = [
    {"symbol": "?UI_Model_GetInt@@YAHG@Z", "ret": "int", "inputs": cases([[]])},
    {"symbol": "?UI_Model_SetInt@@YA_NGH@Z", "ret": "char", "inputs": cases([[0], [-1], [42], [-2**31]]), "fakes": FAKES},
    {"symbol": "?UI_Model_SetReal@@YA_NGM@Z", "ret": "char", "fakes": FAKES,
     "inputs": cases([[("f", v)] for v in (0.0, -0.0, 1.0, 1.5, float("nan"))])},
    {"symbol": "?UI_Model_SetString@@YA_NGPEBD@Z", "ret": "char", "fakes": FAKES,
     "inputs": cases([[0], [b"\0"], [b"old\0"], [b"OLD\0"], [b"new value\0"]])},
    {"symbol": "?UI_Model_SetBool@@YA_NG_N@Z", "ret": "char", "inputs": cases([[0], [1]]), "fakes": FAKES},
]
