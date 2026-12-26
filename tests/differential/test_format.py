"""Store format wrappers. Exercise the Windows argument list and cursor rules."""
import struct

from harness import _MACHINES, program_write
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9


def formatter(mu):
    m = _MACHINES[id(mu)]
    dest, size, fmt, args = (mu.reg_read(reg) for reg in
                             (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9))
    spec = m.read_cstr(fmt)
    if spec == b"%s%s":
        a, b = struct.unpack("<QQ", bytes(mu.mem_read(args, 16)))
        text = m.read_cstr(a) + m.read_cstr(b)
    elif spec == b"%d.%d":
        a, b = struct.unpack("<i4xi4x", bytes(mu.mem_read(args, 16)))
        text = spec % (a, b)
    else:
        text = spec
    m.observed.append((dest, size, spec, text))
    program_write(mu, dest, (text + b"\0")[:size])
    return -1 if len(text) > size else len(text)


DEST = b"\xCC" * 96
FAKES = {"vsnprintf": formatter}
NUMBERS = [(-71, 21), (12345, -9876), (0, 0), (2147483647, -1)]
FORMATS = [[DEST, size, b"%d.%d\0", a, b] for a, b in NUMBERS for size in (1, 3, 4, 5, 6, 7, 9, 16, 96)]
PATHS = [[(name + b"\0").ljust(96, b"\xCC"), size] for name in
         (b"a", b"bind", b"x.cfg", b".hidden", b"sub/.file", b"a./b", b"a.\\b", b"x" * 75)
         for size in (1, 4, 8, 32, 64, 96)]


def cursor_inputs(variadic):
    return [[DEST, size, struct.pack("<i", pos), b"%d.%d\0",
             *([a, b] if variadic else [struct.pack("<qq", a, b)])]
            for a, b in NUMBERS for size in (1, 4, 8, 12, 24, 96) for pos in (0, 1, 4, size - 1, size)]


CASES = [
    {"symbol": "?sub_1423B4570@@YAXPEADH@Z", "ret": "void", "inputs": PATHS, "fakes": FAKES},
    {"symbol": "?Com_sprintf@@YAHPEAD_KPEBDZZ", "ret": "int", "inputs": FORMATS, "fakes": FAKES},
    {"symbol": "?Com_sprintfPos@@YAHPEADHPEAHPEBDZZ", "ret": "int", "inputs": cursor_inputs(True), "fakes": FAKES},
    {"symbol": "?Com_vsprintfPos@@YAHPEADHPEAHPEBD0@Z", "ret": "int", "inputs": cursor_inputs(False), "fakes": FAKES},
    {"symbol": "?sub_1423B4DC0@@YAPEADPEAD_KPEBDZZ", "ret": "int64", "inputs": FORMATS, "fakes": FAKES},
]
