"""Post-effect table callbacks. Include non-canonical flag bytes to distinguish a load from a comparison."""
import itertools
import random
import struct

import syms
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_XMM0, UC_X86_REG_XMM1, UC_X86_REG_XMM2
from harness import SCRATCH, TLS_BLOCK, _MACHINES, program_write
from unicorn.x86_const import UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9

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


# Supply separate dvar pointers. Observing each call also checks that settings short-circuit the queries.
def dvars(values, extra=None):
    def setup(w):
        for name, value in values.items():
            w.u64(syms.va(name), w.alloc(struct.pack("<f", value) if isinstance(value, float) else struct.pack("<I", value & 0xFFFFFFFF)))
        if extra:
            extra(w)
    return setup


def dvar_value(mu):
    return struct.unpack("<I", mu.mem_read(mu.reg_read(UC_X86_REG_RCX), 4))[0]


def get_float(mu):
    mu.reg_write(UC_X86_REG_XMM0, dvar_value(mu))


def switched(name, inputs, result="_N"):
    return {**predicate(name, inputs, result), "fakes": {"Dvar_GetBool": dvar_value, "Dvar_GetFloat": get_float},
            "observe": {"Dvar_GetBool": "q", "Dvar_GetFloat": "q"}}


def switch_inputs(name, field=None):
    return [view([(field, flag)] if field else [], extra=dvars({name: enabled}))
            for enabled in (0, 1) for flag in ((0, 1, 255) if field else (0,))]


def keyline_inputs():
    # Test the common path and each early exit, with both modes of keyline and every depth cutoff.
    out = []
    for veto in (None, 0x6210, 0x6230, 0xB2625, 0x1E3C, 0x207C, 0x2070, "dvar"):
        for mode, main, other, blocked in itertools.product((-1, 1, 2, 3), (0, 1), (0, 2), (0, 1)):
            flags = [(0x1D64, main), (0x1D84, other), (0x6232, blocked), (0x6108, 0x81 if main else 0)]
            flags += [(k, int(veto == k)) for k in (0x6210, 0x6230, 0x1E3C, 0x207C, 0x2070)]
            flags.append((0x2084, blocked))
            write_mode = lambda w, mode=mode: w.u32(SETTINGS + 0x1D68, mode)  # noqa: E731
            out.append(view(flags, [(0xB2625, veto == 0xB2625)], dvars({"r_eacPathFX_enable": veto == "dvar"}, write_mode)))
    return out


LEVELS = (-float("inf"), -1.0, -0.0, 0.0, 1e-20, 1.0, float("inf"), float("nan"))


def water_inputs():
    out = []
    for enabled, force, flag, level in itertools.product((0, 1), (0, 1), (0, 255), LEVELS):
        def water(w, level=level):
            w.write(SETTINGS + 0x140, struct.pack("<f", level))
        out.append(view([(0x160, flag)], extra=dvars({"r_waterSheetingFX_allowed": enabled, "r_waterSheetingFX_enable": force}, water)))
    return out


def darkening_inputs():
    out = []
    for present, same, flag in itertools.product((0, 1), (0, 1), (0, 1, 255)):
        def materials(w, present=present, same=same):
            w.u64(syms.va("unk_1486EFCE0"), SCRATCH if present else 0)
            w.u64(syms.va("unk_1486EFB30"), SCRATCH + 0x400)
            w.u64(SCRATCH + 0x280, 0xA00000001)
            w.u64(SCRATCH + 0x680, 0xA00000001 if same else 1)
        out.append(view([(0x6234, flag)], extra=materials))
    return out


CASES += [
    switched("RB_UsingWaterSheetingFX", water_inputs()),
    predicate("RB_UsingScreenDarkeningFX", darkening_inputs(), "E"),
    switched("RB_UsingScreenDarkeningFX2", switch_inputs("r_makeDark_enable")),
    switched("RB_UsingAberrationFX", switch_inputs("r_aberrationFX_enable")),
    switched("RB_UsingEdgeFX", switch_inputs("r_ev_testenable")),
    switched("RB_UsingHeatPulseFX", switch_inputs("r_heatPulseFX_enable")),
    switched("RB_UsingWobbleFx", switch_inputs("r_postFxWobble")),
    switched("RB_UsingChaserFX", switch_inputs("r_chaserFX_enable")),
    switched("RB_UsingUiHudFX", switch_inputs("r_uiHudFX_enable")),
    switched("RB_UsingFsblurFX", switch_inputs("r_graphicContentBlur")),
    switched("RB_UsingRadioactiveFX", switch_inputs("r_radioactiveFX_enable", 0x6128)),
    switched("RB_UsingBlurAndTint", switch_inputs("r_blurAndTintEnable", 0x6138)),
    switched("RB_UsingKeylineFx", keyline_inputs()),
    switched("sub_141D66AA0", keyline_inputs(), "E"),
    switched("sub_141D66CC0", [view(extra=dvars({"unk_1486BF380": f})) for f in LEVELS]),
]


# Compare the whole constants block and each version, including the wrap from 0xFFFF.
def setup_case(name, inputs):
    return {"symbol": f"?{name}@@YA_NPEADPEBD@Z", "ret": "char", "inputs": inputs,
            "fakes": {"Dvar_GetBool": dvar_value, "Dvar_GetFloat": get_float, "Dvar_GetInt": dvar_value},
            "observe": {"Dvar_GetBool": "q", "Dvar_GetFloat": "q", "Dvar_GetInt": "q"}}


def state(r, i):
    return bytes(0x2200) if i == 0 else b"\xFF" * 0x2200 if i == 1 else r.randbytes(0x2200)


def constant_inputs():
    r = random.Random(0x141D68450)
    out = []
    for i in range(24):
        def setup(w, seed=i):
            w.u64(VIEW + 0x400, SETTINGS)
            w.write(SETTINGS, random.Random(seed).randbytes(0x6240))

        value = LEVELS[i // 2 % len(LEVELS)]
        install = dvars({"r_blurAndTintEnable": i & 1, "r_blurAndTintLevel": value, "unk_1486BF380": value}, setup)
        out.append({"args": [state(r, i), VIEW], "setup": install})
    return out


CONSTANTS = constant_inputs()
CASES += [setup_case(name, CONSTANTS) for name in (
    "RB_SetupAberrationFX", "RB_SetupUiHudFX", "RB_SetupKeylineFrontEndFx", "RB_SetupKeylineFrontEndExtracamFx",
    "sub_141D68650", "sub_141D68670", "RB_SetupFsblurFX", "RB_SetupBlurAndTint", "sub_141D68CF0",
    "RB_SetupRandomFadeFX", "RB_SetupSpeedBlurFX", "RB_SetupCleanseFX", "RB_SetupCleansePulseFX",
    "RB_SetupScreenDarkeningFX", "RB_SetupScreenDarkeningFX2")]


def shader_inputs():
    # Distinct dvars and view data. EV substitutes defaults only for its two zero controls.
    r = random.Random(0x141D67A70)
    out = []
    for i in range(32):
        def setup(w, seed=i):
            p = random.Random(seed)
            w.u64(VIEW + 0x400, SETTINGS)
            w.write(SETTINGS, p.randbytes(0x6240))
            w.u32(SETTINGS + 0x20A0, (0, 1, 1023, 1024)[seed % 4])
            for n in range(4):
                w.write(SETTINGS + 0x6140 + n * 0x34, bytes([(seed >> n) & 1]))
            matrix = [p.uniform(-5, 5) for _ in range(16)] if seed else [0.0] * 16
            w.write(VIEW, struct.pack("<16f", *matrix))
            w.write(VIEW + 0x280, struct.pack("<ff", p.uniform(-10, 10), p.uniform(-10, 10)))

        controls = {name: r.uniform(-10, 10) for name in
                    ("r_tacScan_Eps", "r_hotZone_angle2", "r_eacPath_Radius", "r_hotZone_radius1",
                     "r_hotZone_radius2", "r_hotZone_heightlim", "r_hotZone_zgradiant", "r_hotZone_angle1",
                     "r_tacScan_Scale", "r_radioactiveBlur", "r_radioactiveSpeed", "r_radioactiveIntensity",
                     "r_ev_rate", "r_ev_distance", "r_ev_width", "r_ev_edgewidth",
                     "r_ev_targetwidth", "r_ev_edgethickness", "r_ev_screen_scale", "r_ev_screen_threshold",
                     "r_ev_random_ground", "r_ev_random_edge")}
        controls["r_eacPath_Step"] = (0, 1, 5, 32, 1023, 1024, -1, -2147483648)[i // 4]
        controls.update({"r_radioactiveFX_enable": i & 1, "r_ev_geometryrange": LEVELS[i % 8], "r_ev_targetrange": LEVELS[(i // 2) % 8]})
        out.append({"args": [state(r, i), VIEW], "setup": dvars(controls, setup)})
    return out


SHADERS = shader_inputs()
CASES += [setup_case(name, SHADERS) for name in (
    "RB_SetupEVFX", "RB_SetupEdgeFX", "RB_SetupEVScanlinesFX", "RB_SetupKeylineFx", "RB_SetupWobbleFx",
    "RB_SetupHotZoneFX", "RB_SetupWeakPointFX", "RB_SetupHitZoneFX", "RB_SetupEACPathFX", "sub_141D69040",
    "RB_SetupTacScanFX", "sub_141D692A0", "RB_SetupMotionPulseFX", "RB_SetupRadioactiveFX", "RB_SetupRadialPulseFX")]


def composite_inputs(offset):
    r = random.Random(0x141D67E90)
    out = []
    timings = [(0, 0, 0), (4, 3, 8), (4, 4, 8), (4, 8, 8), (4, 12, 8), (4, 15, 8),
               (100, 101, 100000000), (0xFFFFFFF0, 20, 100), (0, 4, -1), (2, 0x80000000, -2147483648)]
    for i, ((start, now, duration), y) in enumerate(itertools.product(timings, (*LEVELS, 0.5, 2.0))):
        fx = struct.pack("<4f12xIIi", 2.0, y, 0.75, 3.0, start, now, duration)

        def setup(w, fx=fx):
            w.u64(VIEW + 0x400, SETTINGS)
            w.write(SETTINGS + offset, fx)

        for cached in (False, True):
            s = bytearray(state(r, i)) + bytearray(0x100)
            struct.pack_into("<f", s, 0x22C8, r.choice((-2.5, -0.0, 0.25, 0.999, 1.0, 4321.125)))
            if cached:
                struct.pack_into("<8f", s, 0x730, 2.0, y, 1.0 / y if y > 0 else 0.0, 3.0, 1.0, -0.0, 0.0, 0.0)
            out.append({"args": [bytes(s), VIEW], "setup": setup})
    return out


CASES += [setup_case("RB_SetupElectrifiedFX", composite_inputs(0x16C8)),
          setup_case("RB_SetupTransportedFX", composite_inputs(0x16F4)),
          setup_case("RB_SetupWaterSheetingFX", composite_inputs(0x138))]


# CatsEye reads scalar dvars through calls and vectors directly. Let the stand-ins change the values so
# that the order of the reset and the reads matters. A session mode selects the separate copy at +0x100.
def cats_eye_inputs():
    r = random.Random(0x141D681B0)
    out = []
    for reset, distortion, tint, mode in itertools.product((0, 1), (0, 3, 15), (0, 4, 15), (2, 15)):
        def setup(w, reset=reset, distortion=distortion, tint=tint, mode=mode):
            w.u32(syms.va("com_sessionModeState"), 0x3210 | mode)
            for i, name in enumerate(("r_catsEyeReset", "r_catsEyeBlur", "r_catsEyeNoise", "r_catsEyeTexture",
                                      "r_catsEyeAberation", "r_catsEyeDecolor", "r_FilmIsoNoiseEnable",
                                      "r_FilmIsoMax", "r_FilmIsoMin", "r_FilmIsoNoise")):
                w.u64(syms.va(name), w.alloc(struct.pack("<f", i + 0.25) if i else struct.pack("<I", reset)))
            for name, kind, scale in (("r_catsEyeDistortion", distortion, 1.0), ("r_catsEyeBlurTint", tint, 3.0)):
                at = w.alloc(bytes(0x200))
                w.u64(syms.va(name), at if kind else 0)
                w.u32(at + 0x1C, kind)
                w.write(at + 0x28, struct.pack("<3f", scale, 5.0, 6.0))
                w.write(at + 0x128, struct.pack("<3f", -scale, -5.0, -6.0))
        out.append({"args": [r.randbytes(0x2200), VIEW], "setup": setup})
    return out


def set_float(mu):
    mu.mem_write(mu.reg_read(UC_X86_REG_RCX), struct.pack("<I", mu.reg_read(UC_X86_REG_XMM1) & 0xFFFFFFFF))


def set_distortion(mu):
    at = mu.reg_read(UC_X86_REG_RCX)
    if at:
        data = struct.pack("<II", mu.reg_read(UC_X86_REG_XMM1) & 0xFFFFFFFF, mu.reg_read(UC_X86_REG_XMM2) & 0xFFFFFFFF)
        mu.mem_write(at + (0x128 if mu.mem_read(at + 0x1C, 1)[0] == 15 else 0x28), data)


CASES.append({"symbol": "?RB_SetupCatsEyeFX@@YA_NPEADPEBD@Z", "ret": "char", "inputs": cats_eye_inputs(),
              "fakes": {"Dvar_GetBool": dvar_value, "Dvar_GetFloat": get_float, "Dvar_SetBool": lambda mu: None,
                        "Dvar_SetFloat": set_float, "Dvar_SetVec2": set_distortion,
                        "Dvar_GetSessionModeSpecificDvarInternal": lambda mu: mu.reg_read(UC_X86_REG_RCX) + 0x100},
              "observe": {"Dvar_GetBool": "q", "Dvar_GetFloat": "q", "Dvar_SetBool": "qbi", "Dvar_SetFloat": "qfi",
                          "Dvar_SetVec2": "qff", "Dvar_GetSessionModeSpecificDvarInternal": "qi"}})


# RB_PostFxFromTable. Keep the original predicates. The drawing stand-in changes the two targets after
# every effect, so we check both their initial values and which groups save or restore them afterwards.
def sort_fx(mu):
    at, count, width, comparator = [mu.reg_read(reg) for reg in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9)]
    indices = struct.unpack(f"<{count}i", mu.mem_read(at, count * width))
    _MACHINES[id(mu)].observed.append(("qsort", count, width, comparator, indices))
    table = syms.va("unk_142ECB860")
    ordered = sorted(indices, key=lambda i: struct.unpack("<i", mu.mem_read(table + 80 * i + 8, 4))[0])
    mu.mem_write(at, struct.pack(f"<{count}i", *ordered))


def apply_fx(mu):
    at = mu.reg_read(UC_X86_REG_RDX) + 0xB0E52
    src, dest = struct.unpack("<HH", mu.mem_read(at, 4))
    _MACHINES[id(mu)].observed.append(("targets", src, dest))
    program_write(mu, at, struct.pack("<HH", dest + 1, src + 2))


def table_inputs():
    state = random.Random(0x141D69720).randbytes(0x2400)
    at = syms.va("unk_144F55D60")  # image memory so changes to the view are compared
    out = []

    def case(when, index, on, depth, disabled=False):
        def setup(w):
            w.write(TLS_BLOCK + 0x10, b"\1")
            w.u64(TLS_BLOCK + 0x20, 0x12345678)
            w.write(syms.va("unk_14FEB3B48"), bytes(range(1, 38)))
            w.write(at + 0x2C0, bytes(range(20)))
            w.write(at + 0x290, struct.pack("<4i", 10, 14, 256, 512))
            w.write(at + 0x28C, bytes([depth]))
            w.u64(at + 0x400, SETTINGS)
            w.u64(at + 0x1428, VIEW)
            w.u32(VIEW + 0x1C8, depth << 16)
            w.write(at + 0xB24C8, bytes([on]))
            for offset, value in ((0xB0DAC, 100), (0xB0DDC, 200), (0xB0DFE, 300 + depth), (0xB0E48, 300),
                                  (0xB0E4A, 301), (0xB0E52, 400), (0xB0E54, 401)):
                w.write(at + offset, struct.pack("<H", value))
            w.u32(SETTINGS + 0x6231, disabled)
            if on:
                for flag in (0x1E3C, 0x1DA4, 0x1DDC, 0x1DD8, 0x1E24, 0x1E34, 0x1E38, 0x16F0, 0x171C, 0x60A8, 0x6210):
                    w.write(SETTINGS + flag, b"\x80")
                w.u32(SETTINGS + 0x60AC, 1)
                w.write(SETTINGS + 0x180, struct.pack("<B7xB7xQ", 1, 1, 123))

        values = {name: on for name in ("r_waterSheetingFX_allowed", "r_waterSheetingFX_enable", "r_radioactiveFX_enable",
                  "r_heatPulseFX_enable", "r_ev_testenable", "r_uiHudFX_enable", "r_blurAndTintEnable", "r_chaserFX_enable",
                  "r_aberrationFX_enable", "r_postFxWobble", "r_graphicContentBlur", "r_eacPathFX_enable", "r_makeDark_enable")}
        values.update({"r_postFxIndex": index, "r_postFxUseTweaks": on, "unk_1486BF380": float(on)})
        out.append({"args": [state, at, when], "setup": dvars(values, setup)})

    for when in (0, 1, 2, 3, 4, -1):
        for on, depth in itertools.product((0, 1), repeat=2):
            case(when, -1, on, depth)
            case(when, -1, on, depth, True)
        for index in (0, 1, 10, 29, 36):
            for on in (0, 1):
                case(when, index, on, 1)
    return out


TABLE_CALLS = {"R_Set3D": "q", "R_SetGameTime": "qbf", "R_SetSubpixelOffset": "qb", "sub_141D457F0": "qhbhb",
               "Sys_EnterCriticalSection": "i", "Sys_LeaveCriticalSection": "i"}
CASES.append({"symbol": "?RB_PostFxFromTable@@YAXPEADPEBDH@Z", "ret": "void", "inputs": table_inputs(),
              "observe": {**TABLE_CALLS, "RB_PostFx": "qqib", "RB_GenericFilterFX": "qqb", "Dvar_GetInt": "q",
                          "Dvar_GetBool": "q", "Dvar_GetFloat": "q"},
              "fakes": {**dict.fromkeys(TABLE_CALLS, lambda mu: None), "RB_PostFx": apply_fx, "RB_GenericFilterFX": apply_fx,
                        "Dvar_GetInt": dvar_value, "Dvar_GetBool": dvar_value, "Dvar_GetFloat": get_float,
                        "api-ms-win-crt-utility-l1-1-0.dll!qsort": sort_fx}})
