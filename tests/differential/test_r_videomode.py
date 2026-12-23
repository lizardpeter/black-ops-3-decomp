"""Hand-written cases for gfx_d3d/r_videomode.cpp (the video mode's changes, the renderer's end) and win32/win_wndproc.cpp (the
window procedure).

Dvars are real ones in scratch memory, current and latched values the same or not, some kept per session mode; Dvar_SetVariant and
Dvar_SetInt are stand-ins that note the call and store the value, so what follows a change is followed too. Every other callee is
noted with its arguments. COM objects are com.py's.

- sub_141DAC790: 400 combinations of which settings wait, windowed, fullscreen and borderless before and after, the focus coming
  back or not, each of the three requests set or not, no swap chain where the original allows it, a callback or none, AMD or not.
- sub_141DA8620, sub_141DAD310: objects there or not, one by one at random; no video, several; an empty queue of views to
  release, one that wraps; threads that end at once or after some waits; no device.
- sub_1423F3CE0: every message it knows and others around them, 40 to 300 each: keys the game has or not, sizes that differ
  or not, focus lost and got in every mode, cursors loaded or not, the renderer's own messages failing or not.
"""
import random
import struct

import syms
from com import ComModel
from harness import _MACHINES, SCRATCH, program_write
from test_r_cmdbuf import big, note, reg
from test_r_device_layer import lock_fakes
from test_r_startup import noted, returns, mem, text, stack
from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RCX, UC_X86_REG_RDX

RCX, RDX, R8, R9 = UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9
SWC, UNK, DEV, CTX, FAC = "IDXGISwapChain", "IUnknown", "ID3D11Device", "ID3D11DeviceContext", "IDXGIFactory"
SIGS = {(SWC, 0x70): "p", (SWC, 0x50): "ip", (SWC, 0x40): "ii", (SWC, 0x10): "", (UNK, 0x10): "", (UNK, 0x08): "", (DEV, 0x10): "",
        (CTX, 0x10): "", (CTX, 0x370): "", (CTX, 0x378): "", (FAC, 0x50): "ppp"}
DUMPS = {(SWC, 0x70): {0: 28}}
CALLBACK = SCRATCH + 0x7F000
SETTINGS = ["r_sceneResolutionMultiplier", "r_backBufferCount", "r_monitor", "r_fullscreen", "r_refreshRate", "r_mode"]
OTHERS = ["unk_1486BF0E0", "unk_1486BF1D0", "unk_1486BF2E0", "unk_1486BEF80", "in_mouse", "cl_paused"]


def dvars(w, r, values):
    """{name: (current, latched)}: a dvar each; some are per session mode, whose own fields are elsewhere."""
    w.m.modes = {}
    w.m.names = {}
    for name, (current, latched) in values.items():
        def make(kind):
            return w.alloc(struct.pack("<IIQQIIB7x", 1, 0, 0, 0, 0, kind, 1) + struct.pack("<i28x", current) + struct.pack("<i28x", latched) + bytes(0x40))
        at = own = make(6)
        if r.random() < 0.2:
            at = make(15)
            w.m.modes[at] = own
        w.u64(syms.va(name), at)
        w.m.names[at] = w.m.names[own] = name
    w.u32(syms.va("com_sessionModeState"), r.randrange(1 << 32))


def own(mu, at):
    return _MACHINES[id(mu)].modes.get(at, at)


def value(mu, at, offset=0x28):
    return struct.unpack("<i", mem(mu, own(mu, at) + offset, 4))[0]


def session_dvar(mu):
    note(mu, "session mode's", reg(mu, RCX), reg(mu, RDX) & 0xFFFFFFFF)
    return own(mu, reg(mu, RCX))


def values_equal(mu):
    a, b = mem(mu, reg(mu, RDX), 32), mem(mu, reg(mu, R8), 32)
    note(mu, "Dvar_ValuesEqual", reg(mu, RCX) & 0xFFFFFFFF, a, b)
    return int(a == b)


def set_variant(mu):
    note(mu, "Dvar_SetVariant", reg(mu, RCX), mem(mu, reg(mu, RDX), 32), reg(mu, R8) & 0xFFFFFFFF)
    mu.mem_write(own(mu, reg(mu, RCX)) + 0x28, mem(mu, reg(mu, RDX), 32))


def get_int(mu):
    note(mu, "Dvar_Get", _MACHINES[id(mu)].names.get(reg(mu, RCX)))
    return value(mu, reg(mu, RCX)) & 0xFFFFFFFF


def set_int(mu):
    note(mu, "Dvar_SetInt", _MACHINES[id(mu)].names.get(reg(mu, RCX)), reg(mu, RDX) & 0xFFFFFFFF, reg(mu, R8) & 0xFFFFFFFF)
    mu.mem_write(own(mu, reg(mu, RCX)) + 0x28, struct.pack("<I", reg(mu, RDX) & 0xFFFFFFFF))


DVAR_FAKES = {"Dvar_GetSessionModeSpecificDvarInternal": session_dvar, "Dvar_ValuesEqual": values_equal, "Dvar_SetVariant": set_variant,
              "Dvar_GetInt": get_int, "Dvar_GetBool": lambda mu: int(get_int(mu) != 0), "Dvar_SetInt": set_int}


def flags(r, w, **chances):
    for name, chance in chances.items():
        w.write(syms.va(name), bytes([r.random() < chance]))


def send_message(mu):
    note(mu, "SendMessageA", reg(mu, RCX), reg(mu, RDX) & 0xFFFFFFFF, reg(mu, R8), reg(mu, R9))
    return 0


def wait_for_render_thread(mu):
    at = reg(mu, RCX)
    note(mu, "sub_141DAD010", mem(mu, at, 1))
    mu.mem_write(at, b"\0")


def window_parms(mu):
    n = _MACHINES[id(mu)].parms = getattr(_MACHINES[id(mu)], "parms", 0) + 1
    note(mu, "sub_141DABB90")
    mu.mem_write(reg(mu, RCX), struct.pack("<QfB3x8i", 0x10042, 144.0, n & 1, 1, n, 2, 1280, 720, 1920, 1080, 7))


def swap_chain_desc(mu):
    note(mu, "sub_141DA7A00", mem(mu, reg(mu, RDX), 0x30))
    mu.mem_write(reg(mu, RCX), bytes(range(1, 0x49)))


def mode_inputs():
    r = random.Random(0x141DAC790)
    out = []
    for i in range(400):
        waiting = [r.random() < (0.35 if i > 20 else 0.05) for _ in SETTINGS]
        full, wanted = r.choice([0, 1, 1, 2]), r.choice([0, 1, 1, 2])
        seed = r.randrange(1 << 30)
        c = dict(change=r.random() < 0.85, back=r.random() < 0.3, vendor=r.choice([1, 2, 2]), callback=r.random() < 0.7, front=r.random() < 0.7)

        def setup(w, waiting=waiting, full=full, wanted=wanted, seed=seed, c=c):
            s = random.Random(seed)
            w.m.parms = 0
            m = ComModel(SIGS, {}, DUMPS)
            m.install(w.m)
            w.u64(syms.va("dx_swapChain"), m.new(SWC))
            values = {n: (5, 6 if waits else 5) for n, waits in zip(SETTINGS, waiting)}
            values["r_fullscreen"] = (full, wanted if waiting[3] else full)
            values.update({n: (s.randrange(2), 0) for n in OTHERS})
            dvars(w, s, values)
            w.write(syms.va("dx_needVideoChange"), bytes([c["change"]]))
            w.write(syms.va("dx_needFullscreen"), bytes([c["back"]]))
            flags(s, w, dx_needResize=0.3, dx_movingWindow=0.3, dx_changingVideoMode=0.3)
            w.u64(syms.va("win_hWnd"), 0x10042)
            w.u32(syms.va("dx_vendor"), c["vendor"])
            w.u32(syms.va("dx_gpuCount"), 3)
            w.u32(syms.va("dx_gpuCountDetected"), 2)
            w.u64(syms.va("dx_videoChangeCallback"), CALLBACK if c["callback"] else 0)

        out.append({"args": [], "setup": setup, "fakes": {"USER32.dll!GetForegroundWindow": returns(0x10042 if c["front"] else 5, "GetForegroundWindow")}})
    return out


# ---- the end --------------------------------------------------------------------------------------------------
RELEASED = ["unk_14A5086B8", "unk_14A860618", "unk_14A8604D8", "unk_14A860578", "g_fxaaWorkQueueHBuffer", "g_fxaaWorkQueueVBuffer", "g_fxaaIndirectBuffer", "g_smaaFilmicWorkQueueBuffer",
            "g_smaaMorphologicalWorkQueueHBuffer", "g_smaaMorphologicalWorkQueueVBuffer", "g_smaaIndirectBuffer", "unk_14A32C240", "unk_14A32C210"]
FORGOTTEN = ["unk_15467D0A8", "unk_15467D0A0", "unk_1546790C0", "unk_1546790B0", "unk_14FEB3A20", "unk_14FEB3B40", "unk_14FEB3A18", "unk_14FEB3A28",
             "unk_14FEB3B38", "unk_14FEB3A10", "unk_150042D58"]


def objects(w, m, r, chance, places, kind=UNK):
    for at in places:
        w.u64(at, m.new(kind) if r.random() < chance else 0)


def at(name, *offsets):
    return [syms.va(name) + o for o in offsets]


def release_inputs():
    r = random.Random(0x141DA8620)
    out = []
    for i in range(24):
        seed, chance = r.randrange(1 << 30), r.choice([0, 0.5, 0.5, 1])

        def setup(w, seed=seed, chance=chance, i=i):
            s = random.Random(seed)
            m = ComModel(SIGS, {}, {})
            m.install(w.m)
            objects(w, m, s, chance, at("dx_backBuffer", 0) + at("unk_1486F0F18", *range(0, 64, 8)) + at("unk_14FE33198", 0) + at("gfxBuf_dynamicVertexBuffer", 16)
                    + at("unk_14A32C1E0", 8) + at("unk_14A32C238", 0) + at("unk_150446E80", 0) + at("unk_14FEB3A30", 0xA8)
                    + at("occlusionQueryArray", *[c * 0x38 + 0x28 + q * 8 for c in range(40) for q in range(2)]))
            groups = i % 4
            w.u32(syms.va("unk_1486C3938"), groups)
            objects(w, m, s, 0.3, at("unk_14FD313D0", *[g * 0xF08 + k * 0x780 + row * 0x78 + v * 8 for g in range(groups + 1) for k in range(2) for row in range(16) for v in range(10)][:max(1, groups) * 320]))
            w.u64(syms.va("dx_swapChain"), m.new(SWC) if s.random() < 0.8 else 0)
            w.write(syms.va("unk_143B1F343"), bytes([s.random() < 0.3]))
            table = big()
            w.write(table, s.randbytes(110 * 0xAE0))
            views = w.alloc(struct.pack("<Q", 0xDE9))
            w.u64(table + 3 * 0xAE0 + 0x48, views)
            w.u64(syms.va("gfx_renderTargetState"), table)
            for n in FORGOTTEN:
                w.u64(syms.va(n), 0x99)
            w.u64(syms.va("unk_1486EFAE8"), 0xF0E)
            w.u64(syms.va("unk_150446E68"), 0xF11)

        def leave(mu, gone=i % 3 == 0):  # the window's thread can have let go of the swap chain itself
            send_message(mu)
            if gone:
                program_write(mu, syms.va("dx_swapChain"), bytes(8))

        out.append({"args": [], "setup": setup, "fakes": {"USER32.dll!SendMessageA": leave}})
    return out


def shutdown_inputs():
    r = random.Random(0x141DAD310)
    out = []
    for i in range(20):
        seed, chance = r.randrange(1 << 30), r.choice([0, 0.5, 1])

        def setup(w, seed=seed, chance=chance, i=i):
            s = random.Random(seed)
            m = ComModel(SIGS, {}, {})
            m.install(w.m)
            videos = s.randrange(5)
            w.u32(syms.va("unk_143B13244"), videos)
            for v in range(videos):
                w.u64(syms.va("unk_143B131F0") + 8 * v, 0x71DE0 + v)
            samplers = [0, 1, 0x3FFF, *[s.randrange(0x4000) for _ in range(40)]]
            objects(w, m, s, chance, at("unk_1486C3958", 0) + at("dx_samplerStates", *[8 * k for k in samplers]) + at("dx_constantBuffers", *range(0, 96, 8))
                    + [syms.va(n) for n in ("unk_1486F0E78", "unk_1486F0E70", "unk_1486F0E68", "unk_1486F0E60")])
            for count, table, offset in (("unk_1546836B8", "unk_154895110", 0x38), ("unk_1546836BC", "unk_154893510", 0x40), ("unk_1546836B4", "unk_154891910", 0x58)):
                n = s.randrange(4)
                w.u32(syms.va(count), n)
                objects(w, m, s, 1, at(table, *[k * 0x70 + offset for k in range(n)]))
            images = [k * 0x178 for k in [0, 1, 0x1FF, 0x200, *[s.randrange(0x200) for _ in range(10)]]]
            for image in images:
                w.write(syms.va("unk_150013CC0") + image + 0x100, s.randbytes(0x78))
            objects(w, m, s, chance, at("unk_150013CC0", *[k + 0xA8 for k in images], *[k + 0x168 for k in images]))
            # the queue: empty, or some entries, over the ring's end too
            waiting, first, room = s.choice([0, 1, 5, 5]), s.choice([0, 7, 0x1FF6 - 2]), 0x1FF6
            ring = syms.va("unk_1431422D0")
            for k in range(waiting):
                entry = ring + 16 * ((first + k) % room)
                w.write(entry, struct.pack("<IB3xQ", k, s.randrange(2), m.new(UNK) if s.random() < 0.8 else 0))
            w.u64(syms.va("unk_1431422C0"), ring + 16 * first if waiting else 0)
            w.u64(syms.va("unk_1431422C8"), ring + 16 * ((first + waiting) % room))
            w.u64(syms.va("dx_device"), m.new(DEV) if i % 5 else 0)
            w.u64(syms.va("dx_context"), m.new(CTX))
            w.u64(syms.va("dx_stereoHandle"), 0x57E)
            for n in ("dx_windowHwnd", "win_hWnd", "win_hRawInputWnd"):
                w.u64(syms.va(n), 0x10042)
            w.write(syms.va("unk_14FEB3B6F"), b"\1")
            w.m.sleeps = i % 3

        def sleep(mu):  # the threads end, one after the other
            machine = _MACHINES[id(mu)]
            note(mu, "Sleep", reg(mu, RCX) & 0xFFFFFFFF, mem(mu, syms.va("sys_windowThreadQuit"), 2))
            if machine.sleeps:
                machine.sleeps -= 1
                return
            name = "sys_windowThreadQuit" if mem(mu, syms.va("sys_windowThreadQuit"), 1)[0] else "sys_rawInputThreadQuit"
            program_write(mu, syms.va(name), b"\0")

        out.append({"args": [], "setup": setup, "fakes": {"KERNEL32.dll!Sleep": sleep, "USER32.dll!IsWindow": returns(i % 2, "IsWindow", "q")}})
    return out


# ---- the window procedure -------------------------------------------------------------------------------------
KNOWN = {1: 8, 2: 4, 3: 200, 5: 150, 6: 250, 7: 4, 8: 4, 0x10: 3, 0x11: 6, 0x16: 6, 0x1C: 250, 0x20: 80, 0x24: 20, 0x7E: 40, 0x100: 40, 0x101: 40, 0x102: 20, 0x104: 120,
         0x105: 40, 0x112: 10, 0x120: 3, 0x20A: 20, 0x218: 10, 0x219: 10, 0x231: 3, 0x232: 150, 0x2B1: 60, 0x8042: 10, 0x8043: 10, 0x8044: 10, 0xC123: 20}
KNOWN.update({m: 20 for m in (0x200, 0x201, 0x202, 0x204, 0x205, 0x207, 0x208, 0x20B, 0x20C)})
KNOWN.update({m: 2 for m in (0, 4, 9, 0xF, 0x12, 0x15, 0x17, 0x1B, 0x1D, 0x1F, 0x21, 0x23, 0x25, 0x7D, 0x7F, 0xFF, 0x103, 0x106, 0x111, 0x113, 0x11F, 0x121, 0x1FF, 0x203,
                              0x206, 0x209, 0x20D, 0x217, 0x21A, 0x230, 0x233, 0x2B0, 0x2B2, 0x8041, 0x8045)})
SIZES = [(0, 0), (1920, 1080), (1920, 1080), (1280, 720), (1920, 720), (0, 1080), (800, 0)]


def message_arguments(r, message):
    word = lambda: r.choice([0, 1, 2, 7, 0x7FFF, 0x8000, 0xFFFF])  # noqa: E731
    pair = lambda: word() | word() << 16  # noqa: E731
    if message == 5:
        width, height = r.choice(SIZES)
        return r.choice([0, 1, 2]), width | height << 16
    if message in (6, 0x1C):
        return r.choice([0, 0, 1, 1, 2]) | r.choice([0, 0, 1]) << 16, 0
    if message in (0x11, 0x16):
        return 0, r.choice([0, 1, 2])
    if message == 0x20:
        return 0, r.choice([1, 1, 1, 2]) | 0x200 << 16
    if message in (0x100, 0x101, 0x104, 0x105):
        return r.choice([0xD, 0xD, 0x73, 0x41, 0x10041]), r.randrange(1 << 32)
    if message == 0x112:
        return r.choice([0xF140, 0xF141]), 0
    if message in (0x218, 0x219, 0x2B1):
        return r.choice([0, 1, 2, 7, 7, 8, 8, 9]), 0
    if message == 0xC123:
        return r.choice([0, 1, 120, 0xFFFFFF88, 1 << 32]), 0
    if message in (0x8043, 0x8044):
        return r.choice([0, 1, 1 << 32 | 1]), 0x0B7
    return r.randrange(256) | pair() << 16 if message >= 0x200 else pair(), pair()


def window_inputs():
    r = random.Random(0x1423F3CE0)
    out = []
    for message, count in KNOWN.items():
        for _ in range(count):
            wparam, lparam = message_arguments(r, message)
            seed = r.randrange(1 << 30)
            c = dict(client=r.choice(SIZES), other=r.choice(SIZES), adjust=r.random() < 0.8, front=r.random() < 0.7, hr=r.choice([0, 0x887A0001]),
                     window=r.choice([(0, 0, 1920, 1080), (5, 6, 1925, 1086), (0, 0, 1920, 1000), (0, 0, 800, 1080)]), key=r.choice([0, 0x41, 0xC8]))
            info = bytes(range(40)) if message == 0x24 else None
            factory = message == 0x8042

            def setup(w, seed=seed, c=c, factory=factory):
                s = random.Random(seed)
                m = ComModel(SIGS, {(SWC, 0x50): lambda call: c["hr"], (SWC, 0x40): lambda call: c["hr"], (FAC, 0x50): lambda call: c["hr"]}, {})
                m.install(w.m)
                w.m.client_calls = 0
                made = m.new(FAC)  # the first object: the argument below is its address
                assert not factory or made == 0x8A0000
                dvars(w, s, {"r_fullscreen": (s.choice([0, 1, 1, 2]), 0), **{n: (s.choice([0, 1, 1, 2]), 0) for n in OTHERS}})
                if s.random() < 0.1:
                    w.u64(syms.va("r_fullscreen"), 0) if factory else None
                w.u64(syms.va("dx_swapChain"), m.new(SWC))
                w.u64(syms.va("dx_device"), 0xDE71CE)
                w.u64(syms.va("win_hWnd"), 0x10042)
                w.u32(syms.va("unk_159B818F8"), 0xC123)
                w.u32(syms.va("win_lastMessageTime"), 0x7173)
                width, height = s.choice(SIZES)
                w.u32(syms.va("vidConfig_displayWidth"), width)
                w.u32(syms.va("vidConfig_displayHeight"), height)
                width, height = s.choice(SIZES)
                w.u32(syms.va("unk_149BBCB98"), width)
                w.u32(syms.va("unk_149BBCB9C"), height)
                flags(s, w, dx_changingVideoMode=0.2, dx_needFullscreen=0.5, dx_movingWindow=0.2, dx_needResize=0.5, dx_needVideoChange=0.3, unk_1548A646F=0.2, unk_15A3F81F0=0.1,
                      s_mouseInitialized=0.8, s_mouseActive=0.5)
                w.u32(syms.va("win_inSizeMove"), s.random() < 0.2)
                w.u32(syms.va("win_active"), s.randrange(2))
                w.u32(syms.va("win_minimized"), s.randrange(3))
                w.u32(syms.va("win_showCursor"), s.randrange(2))
                w.u32(syms.va("unk_1490E7E44"), s.randrange(2))
                w.u32(syms.va("unk_149059E0C"), s.randrange(2))
                w.u32(syms.va("sys_timeInitialized"), s.randrange(2))
                w.u32(syms.va("unk_1440E38F8"), s.choice([8, 9]))
                for k in range(2):
                    w.u64(syms.va("unk_15A3F81F8") + 8 * k, s.choice([0, 0xC0 + k]))
                w.u64(syms.va("unk_15A3F7DE0"), 0xA440)
                w.u32(syms.va("unk_15A3F7DE8"), s.choice([0, 0, 0x80000000 | 5]))

            def client(mu, c=c):
                n = _MACHINES[id(mu)].client_calls = _MACHINES[id(mu)].client_calls + 1
                note(mu, "GetClientRect", reg(mu, RCX))
                width, height = c["client"] if n == 1 else c["other"]
                mu.mem_write(reg(mu, RDX), struct.pack("<4i", 0, 0, width, height))
                return 1

            def adjust(mu, c=c):
                note(mu, "AdjustWindowRect", mem(mu, reg(mu, RCX), 16), reg(mu, RDX) & 0xFFFFFFFF, reg(mu, R8) & 0xFFFFFFFF)
                left, top, right, bottom = struct.unpack("<4i", mem(mu, reg(mu, RCX), 16))
                mu.mem_write(reg(mu, RCX), struct.pack("<4i", left - 8, top - 31, right + 8, bottom + 8))
                return int(c["adjust"])

            def monitor(mu):
                note(mu, "GetMonitorInfoA", reg(mu, RCX), mem(mu, reg(mu, RDX), 4))
                mu.mem_write(reg(mu, RDX) + 4, struct.pack("<4i", 1920, 0, 3840, 1080))
                return 1

            def window_rect(mu, c=c):
                note(mu, "GetWindowRect", reg(mu, RCX))
                mu.mem_write(reg(mu, RDX), struct.pack("<4i", *c["window"]))
                return 1

            out.append({"args": [0x10042, message, 0x8A0000 if factory else wparam, info if info else lparam], "setup": setup, "fakes": {
                "USER32.dll!GetClientRect": client, "USER32.dll!AdjustWindowRect": adjust, "USER32.dll!GetMonitorInfoA": monitor, "USER32.dll!GetWindowRect": window_rect,
                "USER32.dll!GetForegroundWindow": returns(0x10042 if c["front"] else 5, "GetForegroundWindow"), "sub_1423F3C00": returns(c["key"], "sub_1423F3C00", "q", "q")}})
    return out


def default_procedure(mu):  # also what is left in the position's dvars, which scratch memory hides from the comparison
    changed = [mem(mu, own(mu, struct.unpack("<Q", mem(mu, syms.va(n), 8))[0]) + 0x20, 1) for n in ("unk_1486BF2E0", "unk_1486BEF80")]
    note(mu, "DefWindowProcA", reg(mu, RCX), reg(mu, RDX) & 0xFFFFFFFF, reg(mu, R8), reg(mu, R9), *changed)
    return 0xDEF


def quits(mu):
    note(mu, "sub_142219A10")
    return 0


CASES = [
    {"symbol": "?sub_141DAC790@@YAXXZ", "ret": "void", "inputs": mode_inputs(),
     "fakes": {**lock_fakes(), **DVAR_FAKES, "USER32.dll!SendMessageA": send_message, "sub_141DAC3E0": noted("sub_141DAC3E0"), "sub_141DAD010": wait_for_render_thread,
               "sub_141DABB90": window_parms, "sub_141DA7A00": swap_chain_desc, "sub_141DAB810": noted("sub_141DAB810", 0x30), "R_StoreWindowSettings": noted("R_StoreWindowSettings", 0x30),
               "sub_141DA94D0": noted("sub_141DA94D0"), "sub_141DAC020": noted("sub_141DAC020"), "KERNEL32.dll!Sleep": noted("Sleep", "i"), "sub_141D86C50": noted("sub_141D86C50"),
               "sub_141DB5010": noted("sub_141DB5010"), CALLBACK: noted("callback", "b")}},
    {"symbol": "?sub_141DA8620@@YAXXZ", "ret": "void", "inputs": release_inputs(),
     "fakes": {**lock_fakes(), "USER32.dll!SendMessageA": send_message, "sub_141DD3730": noted("sub_141DD3730", "q", "i"),
               "R_ShutDownSingleRenderTargetPart": noted("R_ShutDownSingleRenderTargetPart", "q", "i"), "R_ReleaseGfxBuffer": noted("R_ReleaseGfxBuffer", "q"),
               "sub_141DCA6D0": noted("sub_141DCA6D0"), "Image_Release": noted("Image_Release", "q"), "FT_Done_Library": noted("FT_Done_Library", "q")}},
    {"symbol": "?sub_141DAD310@@YAXXZ", "ret": "void", "inputs": shutdown_inputs(),
     "fakes": {**lock_fakes(), "sub_141DD3730": noted("sub_141DD3730", "q", "i"), "sub_141DA8620": noted("sub_141DA8620"), "MFPlat.DLL!MFShutdown": noted("MFShutdown"),
               "USER32.dll!DestroyWindow": noted("DestroyWindow", "q"), "NvAPI_Stereo_DestroyHandle": noted("NvAPI_Stereo_DestroyHandle", "q"), "sub_14156BF50": noted("sub_14156BF50", "b"),
               **{n: noted(n) for n in ("sub_1414E0180", "sub_141DC86D0", "sub_141DB3C80", "sub_141DB2310")}, "sub_141364230": noted("sub_141364230", "q")}},
    {"symbol": "?sub_1423F3CE0@@YA_JPEAUHWND__@@I_K_J@Z", "ret": "int64", "inputs": window_inputs(),
     "fakes": {**DVAR_FAKES, "KERNEL32.dll!SetThreadExecutionState": noted("SetThreadExecutionState", "i"), "USER32.dll!DefWindowProcA": default_procedure,
               "USER32.dll!RegisterWindowMessageA": returns(0xC124, "RegisterWindowMessageA", "s"), "WTSAPI32.dll!WTSRegisterSessionNotification": noted("WTSRegister", "q", "i"),
               "WTSAPI32.dll!WTSUnRegisterSessionNotification": noted("WTSUnRegister", "q"), "USER32.dll!GetWindowLongA": returns(0x10CC0000, "GetWindowLongA", "q", "i"),
               "sub_1423BDAE0": noted("sub_1423BDAE0", "i"), "sub_1423BD2E0": noted("sub_1423BD2E0", "i"), "sub_141DA93E0": noted("sub_141DA93E0", "i", "i", "i"),
               "sub_141DAC3E0": noted("sub_141DAC3E0"), "Cbuf_AddText": noted("Cbuf_AddText", "i", "s"), "Cbuf_InsertText": noted("Cbuf_InsertText", "i", "s"),
               "Sys_QueEvent": noted("Sys_QueEvent", "i", "i", "i", "i", "i", "i", "q"), "WINMM.dll!timeGetTime": returns(5000, "timeGetTime"), "sub_142219A10": quits,
               "KERNEL32.dll!GetCurrentProcess": returns(0xFFFF, "GetCurrentProcess"), "KERNEL32.dll!SetPriorityClass": noted("SetPriorityClass", "q", "i"),
               "USER32.dll!LoadCursorA": returns(0xC5, "LoadCursorA", "q", "q"), "USER32.dll!SetCursor": noted("SetCursor", "q"), "KERNEL32.dll!GetModuleHandleA": returns(0x140000000, "GetModuleHandleA", "q"),
               "USER32.dll!MonitorFromWindow": returns(0x303, "MonitorFromWindow", "q", "i"), "USER32.dll!MoveWindow": noted("MoveWindow", "q", "i", "i", "i", "i", "i"),
               "IN_RecenterMouse": noted("IN_RecenterMouse"), "_Init_thread_header": lambda mu: (note(mu, "init header", reg(mu, RCX)), program_write(mu, reg(mu, RCX), b"\xFF" * 4))[0],
               "_Init_thread_footer": noted("init footer", "q")}},
]
