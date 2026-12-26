"""Store hotplug, port ownership and input model updates with deterministic device APIs."""
import random
import struct

from harness import SCRATCH, _MACHINES, program_write
import syms
from test_win_gamepad import _send
from test_win_input import i32, regs


REMOVED, INSERTED = SCRATCH + 0x1000, SCRATCH + 0x2000


def trace(name, count=1, result=0):
    def fake(mu):
        _MACHINES[id(mu)].observed.append((name, *(i32(x) for x in regs(mu)[:count])))
        return result
    return fake


def keyboard(mu):
    client, value, force, _ = regs(mu)
    _MACHINES[id(mu)].observed.append(("keyboard", i32(client), i32(value), force & 255))


def ports(seed):
    r = random.Random(0x1423BBAB0 + seed)
    ownership = [-1] * 8
    slots = []
    available = list(range(8))
    for port in range(2):
        device = r.choice(available + [8] * 5)
        if device < 8:
            ownership[device] = port
            available.remove(device)
        raw = bytearray(r.randbytes(0x70))
        struct.pack_into("<B3xi", raw, 0, r.randrange(2), device)
        slots.append(bytes(raw))

    handles = [r.choice([-1, d if d < 4 else 100 + d]) for d in range(8)]
    models = (r.choice([0, 33]), r.choice([0, 876]))
    xinput = [r.randrange(2) for _ in range(4)]
    read = [r.choice([-1, 0, 1, 1]) for _ in range(4)]
    opened = [r.choice([-1, 104 + d]) for d in range(4)]

    def setup(w):
        w.write(syms.va("s_gamePads"), b"".join(slots))
        for d in range(8):
            w.write(syms.va("s_gamePadDevices") + 8 * d, struct.pack("<ii", handles[d], ownership[d]))
        w.u64(syms.va("s_removedCB"), REMOVED if seed % 4 else 0)
        w.u64(syms.va("s_insertedCB"), INSERTED if seed % 3 else 0)
        w.u64(syms.va("unk_1493317F0"), 0x500)
        w.u64(syms.va("splitscreen_playerCount"), 0 if seed % 5 == 0 else 0x600)
        for i in range(2):
            at = syms.va("clientGameStates") + i * 36
            w.write(at + 4, struct.pack("<ii", i, i ^ (seed & 1)))
            w.u32(at + 32, models[i])

    def get_state(mu):
        index = i32(regs(mu)[0])
        trace("xinput")(mu)
        return xinput[index] if 0 <= index < 4 else 1

    def pad_read(mu):
        handle, dest = regs(mu)[:2]
        trace("read")(mu)
        state = read[(handle - 104) % 4]
        program_write(mu, dest + 0x4C, bytes([state > 0]))
        return -1 if state < 0 else 0

    def pad_open(mu):
        trace("open", 4)(mu)
        return opened[i32(regs(mu)[0]) - 1]

    fakes = {
        REMOVED: trace("removed"), INSERTED: trace("inserted"),
        "XINPUT9_1_0.dll!XInputGetState": get_state, "XINPUT9_1_0.dll!XInputSetState": _send("stop", 4),
        "libScePad.dll!scePadReadState": pad_read, "libScePad.dll!scePadOpen": pad_open,
        "libScePad.dll!scePadClose": trace("close"), "UI_Model_NotifySubscriptions": trace("model"),
        "Dvar_GetInt": trace("players", 1, seed % 3), "Dvar_GetBool": trace("enabled", 1, int(seed % 4 != 1)),
        "sub_1413E79F0": trace("reset port"), "sub_1413F2130": trace("reset client"),
        "Com_LocalClient_LastInput_Set": keyboard,
        "GPad_UpdateSticks": trace("sticks"), "GPad_UpdateDigitals": trace("buttons"),
        "GPad_UpdateAnalogs": trace("triggers"),
    }
    return setup, fakes


def hotplug(symbol, signature, nargs):
    inputs = []
    for seed in range(96):
        setup, fakes = ports(seed)
        inputs.append({"setup": setup, "fakes": fakes, "args": [seed % 2, (seed // 2) % 9][:nargs]})
    return {"symbol": f"?sub_{symbol}@@YAX{signature}@Z" if nargs else f"?sub_{symbol}@@YAXXZ",
            "ret": "void", "inputs": inputs}


CASES = [
    hotplug("1423BB9A0", "H", 1), hotplug("1423BBAB0", "H", 1), hotplug("1423BBC00", "HI", 2),
    hotplug("1423BBCF0", "", 0), hotplug("1423BBDD0", "", 0), hotplug("1423BBF10", "", 0),
    hotplug("1423BBFB0", "", 0),
]
