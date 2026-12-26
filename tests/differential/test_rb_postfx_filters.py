"""Post-effect table callbacks. Include non-canonical flag bytes to distinguish a load from a comparison."""
import itertools
import struct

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


def frontend_inputs():
    out = []
    for enabled, locked, token, camera in itertools.product((0, 0x80), repeat=4):
        for mode in (0, 1, 0x100, 0x101, 0xFFFFFFFF):
            flags = [(0x60A8, enabled), (0x60C8, locked), (0x60E8, token)]
            out.append(view(flags, [(0xB24C8, camera)], lambda w, mode=mode: w.u32(SETTINGS + 0x60AC, mode)))
    return out


def scan_inputs():
    out = []
    for ev, disabled, tmode, blocked in itertools.product((0, 2), repeat=4):
        for level in (-1, 0, 5, 6, 7, 0x80000000):
            flags = [(0x1E3C, ev), (0x6230, disabled), (0x207C, tmode), (0x2084, blocked),
                     (0x2070, level & 0xFF), (0x1DDC, (level + 1) & 0xFF)]
            out.append(view(flags, extra=lambda w, level=level: w.u32(SETTINGS + 0x1E60, level)))
    return out


def hit_zone_inputs():
    out = []
    for ev, disabled in itertools.product((0, 1), repeat=2):
        for i in range(8):
            for value in (1e-20, -0.0, float("nan"), float("inf")):
                levels = [-1.0] * 8
                levels[i] = value
                data = b"".join(struct.pack("<4f", v, 1, 1, 1) for v in levels)
                out.append(view([(0x1E3C, ev), (0x6230, disabled)], extra=lambda w, data=data: w.write(SETTINGS + 0x1FF4, data)))
    return out


def generic_inputs():
    out = []
    for i, j, early in itertools.product(range(8), range(4), (0, 1)):
        for missing in ("none", "global", "enabled", "phase", "view", "pass", "material"):
            filters = bytearray(8 * 0x2A8)
            at = 0x2A8 * i
            struct.pack_into("<BBB", filters, at, missing != "enabled", i & 1, early ^ (missing == "phase"))
            struct.pack_into("<B7xQ", filters, at + 8 + j * 0xA8, missing != "pass", 0 if missing == "material" else 1 << 40)
            out.append(view([(0x6231, missing == "global")], [(0xD5F44, missing != "view")],
                            lambda w, filters=filters: w.write(SETTINGS + 0x180, filters), [early]))
    return out


CASES += [
    predicate("RB_UsingKeylineFrontEndFx", frontend_inputs()),
    predicate("RB_UsingKeylineFrontEndExtracamFx", frontend_inputs()),
    predicate("RB_UsingEVFX", scan_inputs()),
    predicate("RB_UsingTacScanFX", scan_inputs()),
    predicate("RB_UsingHotZoneFX", scan_inputs()),
    predicate("RB_UsingWeakPointFX", scan_inputs(), "E"),
    predicate("RB_UsingMotionPulseFX", scan_inputs(), "E"),
    predicate("RB_UsingHitZoneFX", hit_zone_inputs()),
    {"symbol": "?RB_UsingGenericFilter@@YA_NPEBD_N@Z", "ret": "char", "inputs": generic_inputs()},
    {"symbol": "?PFX_SortByPriority@@YAHPEBX0@Z", "ret": "int",
     "inputs": [[struct.pack("<i", i), struct.pack("<i", j)] for i in range(37) for j in range(37)]},
]
