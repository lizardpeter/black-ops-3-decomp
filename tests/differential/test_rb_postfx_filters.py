"""Post-effect table callbacks. Include non-canonical flag bytes to distinguish a load from a comparison."""
import itertools

from harness import SCRATCH

SETTINGS = SCRATCH + 0x1000
VIEW = SCRATCH + 0x10000


def view(flags=(), fields=(), extra=None, args=()):
    def setup(w):
        w.u64(VIEW + 0x400, SETTINGS)
        for offset, value in flags:
            w.write(SETTINGS + offset, bytes([value]))
        for offset, value in fields:
            w.write(VIEW + offset, bytes([value]))
        if extra:
            extra(w)
    return {"args": [VIEW, *args], "setup": setup}


def predicate(name, inputs, result="_N"):
    return {"symbol": f"?{name}@@YA{result}PEBD@Z", "ret": "char", "inputs": inputs}


def one_flag(offset):
    return [view([(offset - 1, 0xC5), (offset, value), (offset + 1, 0x5C)]) for value in range(256)]


CASES = [
    predicate("RB_UsingElectrifiedFX", one_flag(0x16F0)),
    predicate("RB_UsingTransportedFX", one_flag(0x171C)),
    predicate("RB_UsingCatsEyeFX", one_flag(0x1DA4), "E"),
    predicate("RB_UsingRadialPulseFX", one_flag(0x1DD8), "E"),
    predicate("RB_UsingSpeedBlurFX", one_flag(0x1E24), "E"),
    predicate("RB_UsingCleanseFX", one_flag(0x1E34), "E"),
    predicate("RB_UsingCleansePulseFX", one_flag(0x1E38), "E"),
    predicate("RB_UsingRandomFadeFX", one_flag(0x2068), "E"),
    predicate("sub_141D66A00", one_flag(0x6210), "E"),
    predicate("sub_141D66A80", one_flag(0x60C8), "E"),
    predicate("sub_141D66A90", one_flag(0x60E8), "E"),
    predicate("RB_UsingEVScanlinesFX", [[0], view([(0x1E3C, 1)])]),
    predicate("RB_UsingEACPathFX", [[0], view([(0x207C, 1)])]),
    predicate("sub_141D669C0", [view([(0x6140 + i * 0x34, flag) for i, flag in enumerate(flags)])
                                for flags in itertools.product((0, 0x80), repeat=4)]),
]
