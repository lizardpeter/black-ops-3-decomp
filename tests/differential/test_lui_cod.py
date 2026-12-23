"""Hand-written cases for lui/lui_cod.cpp: sub_14202B490, the scoreboard's models.

The calls it makes are faked identically for both copies and observed with their arguments:

- UI_Model_GetModelFromPath answers the first call ("scoreboard", not to be created) with none, so the models are made,
  or with a model, so nothing is; every later call gets the next of a list of model numbers, some of them 0 (the pool is
  full), all different otherwise, the highest the pool's last;
- the nodes the counts and flags go to start with random types and values, among them the value to set already there
  (no notification then) and a bool whose other bytes are set;
- va formats in Python into one buffer, as the game's does into its own.

The models stored in sharedUiInfo_scoreboardTeam, the nodes and every other write are compared.
"""
import random
import struct

from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX

import syms
from harness import program_write

SYM = "?sub_14202B490@@YAXXZ"
GET = "UI_Model_GetModelFromPath"
NOTIFY = "UI_Model_NotifySubscriptions"
VA = "va"
VA_AT = 0x0058_0000  # inside the harness's scratch region
NODE = 0x28
MODELS = 1 + 3 * (1 + 3 + 18 * 8)


def fake_get(first, models):
    state = {"n": -1}

    def fn(mu):
        state["n"] += 1
        return first if state["n"] == 0 else models[state["n"] - 1]
    return state, fn


def fake_va(mu):
    fmt = bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RCX), 16)).split(b"\0")[0]
    program_write(mu, VA_AT, fmt.replace(b"%d", b"%d" % struct.unpack("<i", struct.pack(
        "<I", mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF))) + b"\0")
    return VA_AT


def one(r, first=0, zeros=0.05, settled=0.3):
    models = r.sample(range(1, 0x8FFF), MODELS)
    models[-1] = 0x8FFF
    models = [0 if r.random() < zeros else m for m in models]
    state, get = fake_get(first, models)
    scoreboard = r.randrange(1, 0x10000)

    def setup(w):
        state["n"] = -1
        w.write(syms.va("s_globalModel"), struct.pack("<H", scoreboard))
        w.write(syms.va("sharedUiInfo_scoreboardTeam"), r2.randbytes(3 * 0x128))
        for m in models:
            if m:
                kind = r2.choice([1, 3]) if r2.random() < settled else r2.randrange(0, 7)
                value = r2.choice([b"\0" * 8, b"\0" + b"\x55" * 7, b"\x01" + b"\0" * 7, b"\0\0\x01" + b"\0" * 5,
                                   r2.randbytes(8)])
                w.write(syms.va("s_modelNodePool") + m * NODE + 8, struct.pack("<II", kind, 0xA5A5A5A5) + value)
    seed = r.random()
    r2 = random.Random(seed)

    def seeded(w):
        r2.seed(seed)
        setup(w)
    return {"args": [], "setup": seeded, "fakes": {GET: get, NOTIFY: lambda mu: None, VA: fake_va}}


def inputs():
    r = random.Random(20)
    out = [one(r) for _ in range(12)]
    out += [one(r, zeros=0.0), one(r, zeros=1.0), one(r, zeros=0.5), one(r, settled=1.0), one(r, settled=1.0)]
    out += [one(r, first=1), one(r, first=0xFFFF), one(r, first=0x100)]
    return out


CASES = [{"symbol": SYM, "ret": "void", "inputs": inputs(), "observe": {GET: "hsbb", NOTIFY: "h", VA: "si"}}]
