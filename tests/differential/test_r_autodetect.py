"""Hand-written cases for gfx_d3d/r_autodetect.cpp: sub_141DA9620 on made mode lists, with the card's memory and classes around
each of its limits. What it hands to the dvar setters is observed."""
import random
import struct

import syms
from harness import SCRATCH, _MACHINES
from unicorn.x86_const import (UC_X86_REG_R8, UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_XMM1)

SYM = "?sub_141DA9620@@YAXHHH_NH@Z"
SIZES = [(1280, 720), (1366, 768), (1600, 900), (1920, 1080), (1920, 1200), (2560, 1080), (2560, 1440), (2560, 1600), (3440, 1440),
         (3840, 2160), (5120, 1440), (5120, 2880), (7680, 4320), (800, 600), (1080, 1920)]
RATES = [(60, 1), (59940, 1000), (144, 1), (143998, 1000), (165, 1), (240, 1), (359979, 1000), (0, 0)]
MEMORY = [0, 0x800, 0x9FF, 0xA00, 0x11FF, 0x1200, 6144, 24576]
DVARS = ["r_refreshRate", "r_monitor", "com_maxfps", "r_sceneResolutionMultiplier", "r_fullscreen"]


def observe(name, kind):
    def fn(mu):
        value = mu.reg_read(UC_X86_REG_XMM1) if kind == "f" else mu.reg_read(UC_X86_REG_RDX)
        _MACHINES[id(mu)].observed.append((name, mu.reg_read(UC_X86_REG_RCX), value & 0xFFFFFFFF,
                                           mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF))
    return fn


FAKES = {"sub_141DA93E0": observe("r_mode", "i"), "Dvar_SetFloat": observe("float", "f"), "Dvar_SetInt": observe("int", "i")}


def modes_setup(modes, gpus):
    """`modes`: (width, height, (numerator, denominator)), as the first monitor's list."""
    data = b"".join(struct.pack("<7I", w, h, n, d, 28, 0, 0) for w, h, (n, d) in modes)

    def setup(w):
        w.m.mu.mem_write(SCRATCH + 0x40000, data)
        w.u64(syms.va("dx_modes"), SCRATCH + 0x40000)
        w.u32(syms.va("dx_modeCount"), len(modes))
        w.u32(syms.va("dx_gpuCount"), gpus)
        for i, name in enumerate(DVARS):
            w.u64(syms.va(name), 0x70000 + i)
    return setup


def inputs():
    rng = random.Random(9620)
    out = []
    for _ in range(600):
        modes = [(*rng.choice(SIZES), rng.choice(RATES[:-1])) for _ in range(rng.randrange(1, 6))]
        args = [rng.choice(MEMORY), rng.randrange(3), rng.randrange(4), rng.randrange(2), rng.randrange(3)]
        out.append({"args": args, "setup": modes_setup(modes, rng.choice([1, 1, 2]))})
    return out


CASES = [{"symbol": SYM, "ret": "void", "fakes": FAKES, "inputs": inputs()}]
