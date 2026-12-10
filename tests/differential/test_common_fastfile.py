"""Hand-written cases for qcommon/common.cpp's sub_142218A60 (the pending common fastfile load).

Each case draws: whether a load is pending; its flags (8, 0x10, others); whether a mod is loaded (byte_158A58664);
what the zone table lookup (sub_1414E1AB0) gives; whether the mod has the file (sub_1421EFF50); the session mode
(3 or not); sub_142218510 and sub_142218640's answers. Every callee is faked and recorded with its arguments: the
zone info DB_LoadXAssets gets is compared byte for byte, Com_PrintWarning's text by content and
Com_LoadCommonFastFile's fatal by its low byte. The pending byte and the flags are compared after.

Mutation check: 13 mutations are all caught: the pending test, flag 8, sub_1422188C0, the mod test, freeFlags, the
trackLoadProgress and sync arguments, clearing flag 8, the session mode mask (0xB), returning while busy, the fatal
bit, clearing 0x10 and Com_PrintWarning's first two arguments.
"""
import random

import syms
from harness import _MACHINES
from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_RCX, UC_X86_REG_RDX

SYM = "?sub_142218A60@@YAXXZ"


def regs(mu):
    return [mu.reg_read(r) for r in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8)]


def record(mu, *values):
    _MACHINES[id(mu)].observed.append(values)


def fakes(c):
    def lookup(mu):
        flags, out, count = regs(mu)
        record(mu, "sub_1414E1AB0", flags & 0xFFFFFFFF, count)
        entry = c["zone"].to_bytes(8, "little") + bytes(range(1, 0x21))
        mu.mem_write(out, entry)
        return 1

    def load(mu):
        info, count, sync = regs(mu)
        record(mu, "DB_LoadXAssets", bytes(mu.mem_read(info, 0x28)), count & 0xFFFFFFFF, sync & 0xFF)

    def answer(name, key):
        def fn(mu):
            record(mu, name)
            return c[key]
        return fn

    return {
        "sub_1422188C0": lambda mu: record(mu, "sub_1422188C0"),
        "sub_1414E1AB0": lookup,
        "sub_1421EFF50": answer("sub_1421EFF50", "has_file"),
        "DB_ResetZoneSize": lambda mu: record(mu, "DB_ResetZoneSize", regs(mu)[0] & 0xFFFFFFFF),
        "sub_1414E0120": lambda mu: record(mu, "sub_1414E0120"),
        "DB_LoadXAssets": load,
        "sub_142218510": answer("sub_142218510", "skip"),
        "sub_142218640": answer("sub_142218640", "busy"),
        "Com_PrintWarning": lambda mu: record(mu, "Com_PrintWarning", regs(mu)[0] & 0xFFFFFFFF, regs(mu)[1] & 0xFFFFFFFF,
                                              _MACHINES[id(mu)].read_cstr(regs(mu)[2])),
        "Com_LoadCommonFastFile": lambda mu: record(mu, "Com_LoadCommonFastFile", regs(mu)[1] & 0xFF),
    }


def setup(c):
    def apply(w):
        w.write(syms.va("byte_1548FE74F"), bytes([c["pending"]]))
        w.u32(syms.va("dword_158FAB2CC"), c["flags"])
        w.write(syms.va("byte_158A58664"), b"mymod\0" if c["mod"] else b"\0")
        w.u32(syms.va("com_sessionModeState"), c["mode"])
    return apply


def inputs():
    r = random.Random(0x142218A60)
    out = []
    for _ in range(300):
        c = {
            "pending": r.choice([0, 1, 1, 1]),
            "flags": r.choice([0, 2, 8, 8 | 2, 8 | 4 | 2, 0x10, 0x18, 0xFFFFFFFF, 10, 0x12]),
            "mod": r.choice([0, 1, 1]), "zone": r.choice([0x7700_1000, 0, 0x1_2345_6789]),
            "has_file": r.choice([0, 1, 1]), "mode": r.choice([0, 1, 2, 3, 3 | 0x40, 0x13, 0xB]),
            "skip": r.choice([0, 0, 1]), "busy": r.choice([0, 0, 1]),
        }
        out.append({"args": [], "setup": setup(c), "fakes": fakes(c), "case": c})
    return out


CASES = [{"symbol": SYM, "ret": "void", "inputs": inputs()}]
