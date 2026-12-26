"""Stopping the sound system on the way out (src/sound/snd_quit.cpp): the three calls, in order, with their arguments."""
from harness import _MACHINES
from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RCX, UC_X86_REG_RDX


def record(name, count=0):
    def fn(mu):
        values = [mu.reg_read(r) for r in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9)][:count]
        _MACHINES[id(mu)].observed.append((name, *[v & 0xFFFFFFFF if i in (1, 2) else v for i, v in enumerate(values)]))
    return fn


CASES = [{"symbol": "?SND_Shutdown@@YAXXZ", "ret": "void", "inputs": [
    {"args": [], "fakes": {"SND_ProcessCLQueue": record("SND_ProcessCLQueue"), "SND_QueueAdd": record("SND_QueueAdd", 4), "SND_UpdateWait": record("SND_UpdateWait")}}]}]
