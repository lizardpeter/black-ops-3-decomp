"""Sound bank rates and playback times (src/sound/snd_bank.cpp)."""
import struct


def entry(rate, frames=0):
    return struct.pack("<8xI12xB11x", frames, rate)


CASES = [{"symbol": "?SND_AssetBankGetFrameRate@@YAIPEBUSndAssetBankEntry@@@Z", "ret": "int",
          "inputs": [[entry(rate)] for rate in range(256)]}]
