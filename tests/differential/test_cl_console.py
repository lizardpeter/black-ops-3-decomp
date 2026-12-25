"""Hand-written cases for client/cl_console.cpp and Dvar_ForEachName (universal/dvar.cpp).

Con_ToggleConsole: the field, the completion, the output flag and both clients' key catchers hold other values, with and
without a mod loaded; everything written is compared by the harness. sub_1413E6580: the real line splitter
(sub_1413E63A0) runs on texts with several lines, quotes and semicolons, and what reaches the command buffer is
observed. Dvar_ForEachName: a pool of made dvars with every flag, type and name combination that matters.
"""
import random
import struct

import syms
from harness import SCRATCH, _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX

rng = random.Random(1413)
TOGGLE, RUN, EACH = ("?Con_ToggleConsole@@YAXXZ", "?sub_1413E6580@@YAXHPEBD@Z",
                     "?Dvar_ForEachName@@YAXHP6AXHPEBD@Z@Z")
CALLBACK = syms.va("Con_ToggleConsole")  # an address of the exe that nothing else calls here: faked


def observe(name):
    def fn(mu):
        m = _MACHINES[id(mu)]
        m.observed.append((name, mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF, m.read_cstr(mu.reg_read(UC_X86_REG_RDX))))
    return fn


def toggle_state(mod):
    field, catchers = rng.randbytes(0x128), [rng.getrandbits(32) for _ in range(2)]
    match, choice, width = rng.choice([-1, 0, 5]), rng.choice([b"\0", b"com_maxfps\0"]), rng.randrange(1, 2000)
    visible = bytes([rng.randrange(2)])

    def setup(w):
        w.write(syms.va("g_consoleField"), field)
        w.write(syms.va("conDrawInputGlob"), choice)
        w.u32(syms.va("conDrawInputGlob") + 0x40, match)
        w.u32(syms.va("g_console_field_width"), width)
        w.write(syms.va("con_outputVisible"), visible)
        w.write(syms.va("byte_158A58664"), mod)
        for i, value in enumerate(catchers):
            w.u32(syms.va("clientUIActives") + 0x1078 * i + 4, value)
    return setup


def dvar_pool(count=None):
    """(setup, the dvars as (hash, name, flags, type)) of a made pool."""
    dvars = []
    for i in range(rng.randrange(1, 24) if count is None else count):
        flags = rng.choice([0, 1, 1, 1, 0x8000, 0x8001, 0x20001, rng.getrandbits(18)])
        dvars.append((rng.getrandbits(32), rng.choice([None, b"name_%d" % i, b"x"]), flags, rng.choice([0, 1, 6, 15])))
    mode = rng.choice([0, 1, 3, 0xF3, 0x12])

    def setup(w):
        for i, (hashed, name, flags, kind) in enumerate(dvars):
            at = SCRATCH + 0x50000 + 0x40 * i
            if name is not None:
                w.m.mu.mem_write(at, name + b"\0")
            w.write(syms.va("s_dvarPool") + 0xA0 * i,
                    struct.pack("<IIQQII", hashed, 0, at if name is not None else 0, 0, flags, kind))
        w.u32(syms.va("s_dvarCount"), len(dvars))
        w.u32(syms.va("com_sessionModeState"), mode)
    return setup, dvars, mode


TEXTS = [b"", b"quit", b"map mp_nuketown", b"set a 1; set b 2", b'say "a;b"; quit', b"one\ntwo\r\nthree", b"\n", b";;", b"a\n",
         b"x" * 5000, b"y;" * 1200]

CASES = [
    {"symbol": TOGGLE, "ret": "void", "fakes": {"sub_1413E6130": lambda mu: None},
     "inputs": [{"args": [], "setup": toggle_state(mod)} for mod in (b"\0", b"usermaps\0") for _ in range(30)]},
    {"symbol": RUN, "ret": "void", "fakes": {"sub_1413E6130": lambda mu: None, "Cbuf_AddText": observe("Cbuf_AddText")},
     "inputs": [{"args": [client, text + b"\0"]} for text in TEXTS for client in (0, 1)]},
    {"symbol": EACH, "ret": "void", "fakes": {"Con_ToggleConsole": observe("callback")},
     "inputs": [{"args": [rng.randrange(2), CALLBACK], "setup": dvar_pool()[0]} for _ in range(80)]},
]
