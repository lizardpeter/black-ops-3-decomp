"""Sound bank rates and playback times (src/sound/snd_bank.cpp)."""
import struct

from harness import SCRATCH
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX


def entry(rate, frames=0):
    return struct.pack("<8xI12xB11x", frames, rate)


CASES = [{"symbol": "?SND_AssetBankGetFrameRate@@YAIPEBUSndAssetBankEntry@@@Z", "ret": "int",
          "inputs": [[entry(rate)] for rate in range(256)]}]


def playback(assets, name=b"sound\0", present=True, head=True):
    # A list of (storage, rate code, frame count). None denotes an alias without an asset id.
    aliases, bank = SCRATCH + 0x100, SCRATCH + 0x5000

    def setup(w):
        w.u64(SCRATCH + 0x10, aliases if head else 0)
        w.u32(SCRATCH + 0x18, len(assets))
        for i, asset in enumerate(assets):
            if asset:
                w.u32(aliases + 0xD8 * i + 0x38, i + 1)
                w.write(bank + 0x24 * i, entry(*asset[1:]))

    def lookup(storage):
        def find(mu):
            index = (mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF) - 1
            if assets[index][0] != storage:
                return 0
            mu.mem_write(mu.reg_read(UC_X86_REG_RDX), struct.pack("<Q", bank + 0x24 * index))
            return 1
        return find

    return {"args": [name], "setup": setup, "fakes": {
        "SND_BankAliasLookup": lambda mu: SCRATCH if present else 0,
        "SND_AssetBankFindEntry": lookup("streamed"), "SND_AssetBankFindLoaded": lookup("loaded")}}


def playback_inputs():
    missing = ("missing", 0, 0)
    stream = ("streamed", 6, 48001)
    loaded = ("loaded", 5, 88201)
    return [
        playback([], name=0), playback([], name=b"\0"), playback([], present=False), playback([]),
        playback([stream], head=False), playback([missing]), playback([None]), playback([stream, None, loaded]),
        playback([missing, stream, loaded]), playback([loaded, stream, missing]),
        playback([missing] * 63 + [stream, loaded]), playback([stream] * 64 + [None]),
        *[playback([(storage, rate, frames)]) for storage in ("streamed", "loaded")
          for rate in (*range(9), 255) for frames in (0, 47999, 0xFFFFFFFF)],
    ]


CASES.append({"symbol": "?SND_GetPlaybackTime@@YAHPEBD@Z", "ret": "int", "inputs": playback_inputs(),
              "observe": {"SND_BankAliasLookup": "i", "SND_AssetBankFindEntry": "i", "SND_AssetBankFindLoaded": "i"}})


def find_alias(name, init, count, stop_during_hash=False):
    def setup(w):
        w.u32(0x1433BFD84, init)
        if count is not None:
            w.u32(SCRATCH + 0x18, count)

    fakes = {"SND_BankAliasLookup": lambda mu: SCRATCH if count is not None else 0}
    if stop_during_hash:
        def stop(mu):
            mu.mem_write(0x1433BFD84, bytes(4))
            return 1

        fakes["SND_HashName"] = stop
    return {"args": [name], "setup": setup, "fakes": fakes}


def loading(init, status):
    def setup(w):
        w.u32(0x1433BFD84, init)
        w.u32(0x14347F57C, status)
    return {"args": [], "setup": setup}


CASES.extend([
    {"symbol": "?SND_FindAlias@@YAPEBUSndAliasList@@PEBD@Z", "ret": "int64",
     "observe": {"SND_HashName": "s", "SND_BankAliasLookup": "i"},
     "inputs": [find_alias(name, init, count) for name in (0, b"\0", b"Sound_A\0") for init in (0, 1)
                for count in (None, 0, 1, 0x80000000)] + [find_alias(b"Sound_B\0", 1, 1, True)]},
    {"symbol": "?SND_HasLoadingBanks@@YA_NXZ", "ret": "char",
     "inputs": [loading(init, status) for init in (0, 1, 256, -1) for status in (0, 1, 0x100, 0xFF)]},
])


G_SB = 0x149474E80


def cached_alias(key, cached, missing, found):
    def setup(w):
        slot = key & 0xFFF
        w.write(G_SB + 0x50, struct.pack("<III", 0xFFFFFFFF, 4, 7))
        w.write(G_SB + 0x60 + 16 * slot, struct.pack("<I4xQ", cached, SCRATCH + 0x100))
        w.u32(G_SB + 0x10060 + 4 * slot, missing)

    return {"args": [key], "setup": setup, "fakes": {"SND_BankAliasLookup": lambda mu: SCRATCH if found else 0}}


CASES.append({"symbol": "?SND_BankAliasLookupCache@@YAPEBUSndAliasList@@I@Z", "ret": "int64",
              "observe": {"SND_BankAliasLookup": "i"}, "inputs": [
                  cached_alias(key, cached, missing, found) for key in (0, 1, 0x1000, 0xFFFFFFFF)
                  for cached in (0, key, key ^ 0x2000) for missing in (0, key, key ^ 0x3000) for found in (True, False)]})
