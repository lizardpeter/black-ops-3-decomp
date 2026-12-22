"""Hand-written cases for the render states' set-up and the workers' command lists (gfx_d3d/r_cmdbuf.cpp), the monitor and
fullscreen functions of gfx_d3d/r_init.cpp, and sub_141DA60E0 (gfx_d3d/r_image.cpp).

The state is passed as bytes, so everything stored in it is compared, pointers into it included. Device contexts, views and
command lists are model COM objects (com.py); every other callee is replaced by a recorder.

- sub_141DF0CF0: garbage or zeroed memory before; the render thread's own input or another; a frontend or none, with a view
  or none; no device cannot be tried (the original faults). The viewport's stand-in swaps the state's device in some cases,
  and the last sampler reset's swaps it back, so which device each later call uses is compared, and the dvar's records that it is read last.
- sub_141DF1770: callees run for real as far as the device (sub_141DF0CF0 included), the two unbinds recorded with the
  state's first bytes, which shows they come before it is zeroed.
- sub_141DF13F0: each dvar's value is picked from its table (three entries), the plain numbers random; the state's memory is
  garbage before.
- sub_141D4AA40: the state marked already or not; the command list's pointer must be cleared after the release.
- sub_141D457F0: every part number that has a source, targets with one size and several, the state's surface index, on the
  immediate context and another.
- sub_141DA9270 / DA94D0: no device; monitor numbers from negative up; the output there or not; GetMonitorInfo's rectangle.
- sub_141DAC020: no device, no swap chain; r_monitor 0 with the window's output first, later or not in the list; a named one
  there or not.
- sub_141D46220: no output, no capabilities, 0 to 1,025 points (compared bit for bit).
- sub_141DA60E0: each texture there or not on both sides, the old one inside, at the ends of and outside the range that is
  never released.
"""
import random
import struct

import syms
from com import ComModel
from harness import _MACHINES
from test_r_device_layer import lock_fakes
from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_XMM0, UC_X86_REG_XMM2, UC_X86_REG_XMM3

CTX, VIEW, RES, LIST = "ID3D11DeviceContext", "ID3D11View", "ID3D11Resource", "ID3D11CommandList"
DEV, SWC, OUT, ADP, UNK = "ID3D11Device", "IDXGISwapChain", "IDXGIOutput", "IDXGIAdapter", "IUnknown"
STATE_SIZE = 0x8110
SIGS = {(CTX, 0x168): "ip", (CTX, 0x118): "ppi", (CTX, 0x120): "pi", (CTX, 0x158): "p", (CTX, 0xB8): "ppi", (CTX, 0x1E0): "ppi",
        (CTX, 0x200): "ppi", (CTX, 0x108): "ipp", (CTX, 0xC0): "i", (CTX, 0x178): "pp", (CTX, 0x1D0): "pi", (LIST, 0x10): "",
        (VIEW, 0x38): "p", (VIEW, 0x08): "", (VIEW, 0x10): "", (RES, 0x10): "",
        (DEV, 0x00): "pp", (UNK, 0x30): "pp", (UNK, 0x10): "", (ADP, 0x38): "ip", (ADP, 0x10): "", (OUT, 0x38): "p", (OUT, 0x10): "",
        (OUT, 0x68): "p", (OUT, 0x70): "p", (SWC, 0x78): "p"}
DUMPS = {(CTX, 0x168): {1: 16}, (DEV, 0x00): {0: 16}, (UNK, 0x30): {0: 16}}


def reg(mu, r):
    return mu.reg_read(r)


def low(mu, r):
    return mu.reg_read(r) & 0xFFFFFFFF


def note(mu, *what):
    _MACHINES[id(mu)].observed.append(what)


def recorder(name, *regs):
    return lambda mu: note(mu, name, *[reg(mu, r) for r in regs])


def big():  # writable image memory, 0xC60000 bytes: the frontend data and the views
    return syms.va("unk_144F55D60")


class Later:
    def __init__(self, fn):
        self.fn = fn

    def __and__(self, mask):
        return self.fn() & mask


def garbage(r, n=STATE_SIZE):
    return bytearray(r.randbytes(n))


def model(w, results=None):
    m = ComModel(SIGS, results, DUMPS)
    m.install(w.m)
    return m


# ---- the render state -----------------------------------------------------------------------------------------
SAMPLERS = ("sub_141DF0B10", "sub_141DF0BB0", "sub_141DF0C50", "sub_141DF1F00")
FRONT_FIELDS = (0xF9548, 0xF9530, 0xF9568, 0xF9580, 0x96380, 0xF9558, 0xF9618)


def state_fakes(swap=0):
    def viewport(mu):
        state = reg(mu, UC_X86_REG_RDX) - 0x8098
        seen[id(mu)] = state
        note(mu, "viewport", reg(mu, UC_X86_REG_RCX), reg(mu, UC_X86_REG_RDX), reg(mu, UC_X86_REG_XMM2) & 0xFFFFFFFF,
             reg(mu, UC_X86_REG_XMM3) & 0xFFFFFFFF)
        if swap:
            mu.mem_write(state + 0x40B8, struct.pack("<Q", swap))

    seen = {}

    def sampler(name):  # how far the state has got, and once the state's device changed back
        def run(mu):
            state = seen.get(id(mu))
            note(mu, name, reg(mu, UC_X86_REG_RCX), bytes(mu.mem_read(state + 0x2310, 7 * 0x20)) if state else None)
            if swap and state and name == "sub_141DF1F00":
                mu.mem_write(state + 0x40B8, struct.pack("<Q", 0x8A0000))
        return run

    out = {f"?{n}@@YAXPEAX@Z": sampler(n) for n in SAMPLERS}
    out["?sub_141D4A790@@YAXPEAXPEBHMM@Z"] = viewport
    return out


def write_front(w, r, view):
    for f in FRONT_FIELDS:
        w.u64(big() + f, r.randrange(1, 1 << 40))
    w.u64(big() + 0xF6570, big() + 0x100000 if view else 0)
    w.write(big() + 0x100000 + 0x2D4, bytes([r.randrange(256)]))


def int_dvars(values):  # by dvar pointer variable's name
    def get(mu):
        p = reg(mu, UC_X86_REG_RCX)
        note(mu, "dvar", p)
        return values.get(p - 0x6200_0000_0000, 0) & 0xFFFFFFFF
    return get


def set_dvars(w, names):
    for i, n in enumerate(names):
        w.u64(syms.va(n), 0x6200_0000_0000 + i)


def init_inputs():
    r = random.Random(0x141DF0CF0)
    out = []
    for i in range(120):
        state = garbage(r) if r.random() < 0.7 else bytearray(STATE_SIZE)
        front, view, own, swap = r.random() < 0.8, r.random() < 0.6, r.random() < 0.4, r.random() < 0.4
        seed = r.randrange(1 << 30)
        first, second = 0x8A0000, 0x8A0040  # com.OBJECTS and the one after
        struct.pack_into("<Q", state, 0x40B8, first)

        def setup(w, seed=seed, view=view):
            m = model(w)
            assert (m.new(CTX), m.new(CTX)) == (first, second)
            write_front(w, random.Random(seed), view)
            set_dvars(w, ["unk_1486BEF30"])

        out.append({"args": [bytes(state), Later(big) if front else 0, Later(lambda: syms.va("unk_1484B11A0")) if own else 0x5000],
                    "setup": setup, "fakes": {**state_fakes(second if swap else 0), "Dvar_GetInt": int_dvars({})}})
    return out


def restart_inputs():
    r = random.Random(0x141DF1770)
    out = []
    for _ in range(40):
        state = garbage(r)
        struct.pack_into("<Q", state, 0x40B8, 0x8A0000)
        block, seed = r.randbytes(0x1960), r.randrange(1 << 30)

        def setup(w, seed=seed):
            m = model(w)
            m.new(CTX), m.new(CTX)
            write_front(w, random.Random(seed), True)
            set_dvars(w, ["unk_1486BEF30"])

        out.append({"args": [bytes(state), Later(big) if r.random() < 0.8 else 0, block], "setup": setup})
    return out


def unbinds():
    def fake(name):
        def run(mu):
            p = reg(mu, UC_X86_REG_RCX)
            note(mu, name, p, bytes(mu.mem_read(p, 16)))
        return run
    return {f"?{n}@@YAXPEAD@Z": fake(n) for n in ("sub_141DEE880", "sub_141DEE310")}


WORKER_DVARS = ["unk_1486BEF30", "r_colorMap", "r_alphaMap", "r_normalMap", "r_specularMap", "r_glossMap", "r_occlusionMap", "unk_1486BF030"]


def worker_inputs():
    r = random.Random(0x141DF13F0)
    out = []
    for _ in range(60):
        values = {i: r.randrange(3) for i in range(1, 7)}
        values[7] = r.choice([0, 1, 7, -3, 1 << 24])
        normal, seed = r.uniform(-2, 2), r.randrange(1 << 30)

        def setup(w, seed=seed):
            pick = random.Random(seed)
            m = model(w)
            m.new(CTX), m.new(CTX)
            write_front(w, pick, True)
            set_dvars(w, WORKER_DVARS)
            view, block = big() + 0x110000, big() + 0x120000
            w.write(block, pick.randbytes(0x1958))
            w.u64(block + 0x1958, big() if pick.random() < 0.8 else 0)
            w.u64(view + 0x1430, block)
            w.write(view + 0x2D4, bytes([pick.randrange(256)]))
            w.write(syms.va("gfxCmdBufSourceState"), pick.randbytes(16))

        def get_float(mu, normal=normal):
            note(mu, "float dvar", reg(mu, UC_X86_REG_RCX))
            mu.reg_write(UC_X86_REG_XMM0, struct.unpack("<I", struct.pack("<f", normal))[0])

        out.append({"args": [bytes(garbage(r)), Later(lambda: big() + 0x110000), struct.pack("<Q", 0x8A0000)], "setup": setup,
                    "fakes": {"Dvar_GetInt": int_dvars(values), "Dvar_GetFloat": get_float}})
    return out


def run_list_inputs():
    r = random.Random(0x141D4AA40)
    out = []
    for _ in range(12):
        state = garbage(r)
        state[0x8104] = r.choice([0, 1, 5])

        def setup(w):
            m = model(w)
            w.u64(syms.va("dx_context"), m.new(CTX))
            w.u64(big(), 0x1234)
            w.u64(big() + 8, big() + 0x40)
            w.u64(big() + 0x40, m.new(LIST))

        out.append({"args": [0x99, Later(big), bytes(state)], "setup": setup})
    return out


def copy_inputs():
    r = random.Random(0x141D457F0)
    out = []
    for _ in range(80):
        a, b, surface = r.randrange(110), r.randrange(110), r.randrange(8)
        state = garbage(r)
        struct.pack_into("<I", state, 0x1D40, surface)
        struct.pack_into("<Q", state, 0x40B8, r.choice([0x8A0000, 0x8A0040]))
        sized = (r.choice([0, 1, 0x80]), r.choice([0, 1]))
        if a == b:
            sized = (sized[0],) * 2

        def setup(w, a=a, b=b, sized=sized):
            def resource(call):
                call.out_object(0, RES)

            m = model(w, {(VIEW, 0x38): resource})
            w.u64(syms.va("dx_context"), m.new(CTX))
            m.new(CTX)
            w.u64(syms.va("gfx_renderTargetState"), big())
            for t, s in ((a, sized[0]), (b, sized[1])):
                base = big() + t * 0xAE0
                w.write(base + 0xA8A, bytes([s]))
                for size in range(8):
                    parts = base + size * 0x150
                    depth = big() + 0x100000 + (t * 8 + size) * 8
                    w.u64(parts + 0x48, depth)
                    w.u64(depth, m.new(VIEW))
                    for at in (*range(8, 0x48, 8), *range(0x60, 0xB0, 8)):
                        w.u64(parts + at, m.new(VIEW))

        out.append({"args": [bytes(state), a, r.choice([0, *range(2, 10)]), b, r.randrange(10)], "setup": setup})
    return out


# ---- monitors -------------------------------------------------------------------------------------------------
def monitor_world(outputs, monitor, device=True, swap=True, current=0, no_output=False, points=None):
    """`outputs` monitors on the adapter; the swap chain's is number `current` (from 0), or one of its own when past them."""
    def setup(w):
        made = {}

        def parent(call):
            call.out_object(1, ADP)
            return 0

        def query(call):
            call.out_object(1, UNK)
            return 0

        def enum(call):
            i = call.arg(0)
            found = i < outputs
            call.write(call.arg(1), struct.pack("<Q", made[i] if found else 0))
            return 0 if found else 0x887A0002

        def desc(call):
            number = next(i for i, va in made.items() if va == call.obj)
            call.write(call.arg(0), bytes(0x58) + struct.pack("<Q", 0x100 + number))
            return 0

        def containing(call):
            call.write(call.arg(0), struct.pack("<Q", 0 if no_output else made[current]))
            return 0x887A0002 if no_output else 0

        def caps(call):
            if points is None:
                return 0x887A0001
            call.write(call.arg(0), struct.pack("<IffI", 1, 1.0, 0.0, points))
            return 0

        def set_gamma(call):
            data = bytes(call.mu.mem_read(call.arg(0), 24 + 12 * points))
            note(call.mu, "gamma", data)
            return 0

        m = model(w, {(DEV, 0): query, (UNK, 0x30): parent, (ADP, 0x38): enum, (OUT, 0x38): desc, (SWC, 0x78): containing,
                      (OUT, 0x68): caps, (OUT, 0x70): set_gamma})
        w.u64(syms.va("dx_device"), m.new(DEV) if device else 0)
        w.u64(syms.va("dx_swapChain"), m.new(SWC) if swap else 0)
        for i in range(max(outputs, current + 1)):
            made[i] = m.new(OUT)
        w.u32(syms.va("dx_desktopWidth"), 1111)
        w.u32(syms.va("dx_desktopHeight"), 777)
        w.u64(syms.va("win_hWnd"), 0x10042)
        set_dvars(w, ["r_monitor", "r_currentMonitor"])
    return setup


def monitor_fakes(monitor):
    def info(mu):
        at = reg(mu, UC_X86_REG_RDX)
        handle = reg(mu, UC_X86_REG_RCX)
        note(mu, "GetMonitorInfoA", handle, bytes(mu.mem_read(at, 4)))
        n = handle & 0xFF
        mu.mem_write(at + 4, struct.pack("<iiii", -1920 * n, 5 * n, -1920 * n + 1920 + n, 5 * n + 1080))
        return 1

    def metrics(mu):
        note(mu, "GetSystemMetrics", low(mu, UC_X86_REG_RCX))
        return 1920 if low(mu, UC_X86_REG_RCX) == 0 else 1080

    return {"Dvar_GetInt": int_dvars({0: monitor}), "USER32.dll!GetMonitorInfoA": info, "USER32.dll!GetSystemMetrics": metrics,
            "sub_141DA93E0": lambda mu: note(mu, "mode", low(mu, UC_X86_REG_RCX), low(mu, UC_X86_REG_RDX), low(mu, UC_X86_REG_R8)),
            "USER32.dll!SendMessageA": lambda mu: (note(mu, "SendMessageA", *[reg(mu, x) for x in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9)]), 0)[1],
            "Dvar_SetInt": lambda mu: note(mu, "Dvar_SetInt", reg(mu, UC_X86_REG_RCX), low(mu, UC_X86_REG_RDX), low(mu, UC_X86_REG_R8))}


def rectangle_inputs(args):
    return [{"args": list(args), "setup": monitor_world(outputs, monitor, device), "fakes": monitor_fakes(monitor)}
            for outputs in (0, 1, 3) for monitor in (-2, 0, 1, 2, 3, 4) for device in (True, True, False)]


def fullscreen_inputs():
    out = [{"args": [], "setup": monitor_world(2, 0, d, s), "fakes": monitor_fakes(0)} for d, s in ((False, True), (True, False), (False, False))]
    for outputs in (0, 1, 2, 4):
        for monitor in range(0, 6):
            for current in range(0, 5):
                out.append({"args": [], "setup": monitor_world(outputs, monitor, current=current), "fakes": monitor_fakes(monitor)})
    return out


def gamma_inputs():
    out = [{"args": [], "setup": monitor_world(1, 0, points=p)} for p in (None, 0, 1, 2, 7, 8, 9, 17, 255, 256, 1000, 1024, 1025)]
    return out + [{"args": [], "setup": monitor_world(1, 0, no_output=True)}] * 8


# ---- sharing textures -----------------------------------------------------------------------------------------
def share_inputs():
    r = random.Random(0x141DA60E0)
    out = []
    for i in range(80):
        mine, other = garbage(r, 0x108), garbage(r, 0x108)
        where = r.choice(["none", "model", "model", "inside", "first", "last"])
        fallback, has, has_fallback = r.random() < 0.5, r.random() < 0.85, r.random() < 0.5
        inside = {"inside": 0x5000, "first": 0, "last": 0xC5FFF8}
        for image, at, value in ((mine, 0xA8, 0), (mine, 0xB0, 0x8A0040 if fallback else 0), (other, 0xA8, 0x8A0080 if has else 0),
                                 (other, 0xB0, 0x8A00C0 if has_fallback else 0)):
            struct.pack_into("<Q", image, at, value)
        if where == "model":
            struct.pack_into("<Q", mine, 0xA8, 0x8A0000)
        args = [bytes(mine), bytes(other) if r.random() < 0.95 else 0]
        if where in inside:
            struct.pack_into("<Q", mine, 0xA8, 0x144F55D60 + inside[where])
            args[0] = bytes(mine)

        def setup(w):
            m = model(w)
            for _ in range(4):
                m.new(VIEW)

        out.append({"args": args, "setup": setup})
    return out


STATS = {"sub_141DD3730": recorder("sub_141DD3730", UC_X86_REG_RCX, UC_X86_REG_RDX),
         "sub_141DD35D0": recorder("sub_141DD35D0", UC_X86_REG_RCX, UC_X86_REG_RDX)}
CASES = [
    {"symbol": "?sub_141DF0CF0@@YAXPEAD0PEBX@Z", "ret": "void", "inputs": init_inputs()},
    {"symbol": "?sub_141DF1770@@YAXPEAD0PEAX@Z", "ret": "void", "inputs": restart_inputs(),
     "fakes": {**lock_fakes(), **unbinds(), **state_fakes(), "Dvar_GetInt": int_dvars({})}},
    {"symbol": "?sub_141DF13F0@@YAPEADPEAD0PEBQEAX@Z", "ret": "int64", "inputs": worker_inputs(),
     "fakes": {**lock_fakes(), **unbinds(), **state_fakes(), "?sub_141DAB1C0@@YAXPEAX@Z": recorder("sub_141DAB1C0", UC_X86_REG_RCX)}},
    {"symbol": "?sub_141D4AA40@@YAXPEAXPEBUGfxWorkerJob@@PEAD@Z", "ret": "void", "inputs": run_list_inputs(), "fakes": lock_fakes()},
    {"symbol": "?sub_141D457F0@@YAXPEADGEGE@Z", "ret": "void", "inputs": copy_inputs(), "fakes": lock_fakes()},
    {"symbol": "?sub_141DA9270@@YAXPEAH000@Z", "ret": "void", "inputs": rectangle_inputs([bytes(4)] * 4)},
    {"symbol": "?sub_141DA94D0@@YAXXZ", "ret": "void", "inputs": rectangle_inputs([])},
    {"symbol": "?sub_141DAC020@@YAXXZ", "ret": "void", "inputs": fullscreen_inputs(),
     "fakes": {"?sub_141D46220@@YAXXZ": lambda mu: note(mu, "gamma set")}},
    {"symbol": "?sub_141D46220@@YAXXZ", "ret": "void", "inputs": gamma_inputs()},
    {"symbol": "?sub_141DA60E0@@YA_NPEAUGfxImage@@PEBU1@@Z", "ret": "char", "inputs": share_inputs(), "fakes": STATS},
]
