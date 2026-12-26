"""Table lookups in the sound system (src/sound/snd_globals.cpp)."""
from harness import SCRATCH

G_SND = 0x1433BFD80


def alias(init, key, found):
    return {"args": [key], "setup": lambda w: w.u32(G_SND + 4, init),
            "fakes": {"SND_BankAliasLookup": lambda mu: SCRATCH if found else 0}}


CASES = [{"symbol": "?SND_FindRowAlias@@YAPEBXI@Z", "ret": "int64", "observe": {"SND_BankAliasLookup": "i"},
          "inputs": [alias(init, key, found) for init in (0, 1, 256) for key in (0, 123, 0xFFFFFFFF) for found in (False, True)]}]
