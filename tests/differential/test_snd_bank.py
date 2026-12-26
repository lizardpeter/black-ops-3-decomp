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
        "SND_FindAliasId": lambda mu: SCRATCH if present else 0,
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
              "observe": {"SND_FindAliasId": "i", "SND_AssetBankFindEntry": "i", "SND_AssetBankFindLoaded": "i"}})
