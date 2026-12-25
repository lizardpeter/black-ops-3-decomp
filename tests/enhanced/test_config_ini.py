"""P0060: the enhanced build's settings (LateLatch: r_lateLatch, FieldOfViewScale: cg_fovUserScale, Vulkan: r_vulkan,
LowLatency: r_lowLatency) are kept in
players/config.ini with the game's 58.

The functions run on the faithful test's models (tests/differential/test_hardware_profile.py: dvars, config.ini text,
parser and file output faked over one buffer, every call logged). Checks:
- the game's own settings are handled exactly as by the original: on every model, the enhanced copies store, apply,
  sync and write the same values with the same calls, apart from looking up the enhanced dvars;
- the enhanced settings are read from config.ini (any case), applied to their dvars, synced from them, written after
  the game's settings with their comments and domains, and reached by the menus' Lua get and set calls.
"""
import struct

import test_hardware_profile as faithful  # tests/differential's

M = faithful.M
ENHANCED = {"LateLatch": 0x4113CAB2, "FieldOfViewScale": faithful.fnv("cg_fovUserScale"), "Vulkan": faithful.fnv("r_vulkan"),
            "LowLatency": faithful.fnv("r_lowLatency")}
READ = "?HardwareProfile_ReadFile@@YA_NPEAXPEAUHardwareProfile@@@Z"
LOAD = "?HardwareProfile_Load@@YA_NPEAUHardwareProfile@@@Z"
WRITE = "?HardwareProfile_Write@@YAXPEBUHardwareProfile@@@Z"
APPLY = "?HardwareProfile_Apply@@YAXXZ"
SYNC = "?HardwareProfile_SyncWithDvars@@YAX_N@Z"
GET = faithful.GET
SET = faithful.SET


# the two bool functions set only AL, so only that byte is compared
RETURNS = {READ: "char", LOAD: "char", WRITE: "void", APPLY: "void", SYNC: "void"}


def call(env, symbol, case, original=False, setup=None):
    def both(w):
        case["setup"](w)
        if setup:
            setup(w)
    value, buffers, writes, observed = env.call(symbol, case["args"], ret=RETURNS[symbol], setup=both,
                                                fakes=faithful.PROFILE_FAKES | faithful.FAKES, original=original)
    assert not (isinstance(value, str) and value.startswith("fault")), value
    return value, buffers, writes


def calls(buffer):
    """The model's call log, without lookups of the enhanced dvars."""
    n = struct.unpack("<I", buffer[faithful.M_LOG:faithful.M_LOG + 4])[0]
    out = []
    for i in range(min(n, 250)):
        entry = struct.unpack("<4Q", buffer[faithful.M_LOG + 8 + 32 * i:faithful.M_LOG + 40 + 32 * i])
        if entry[0] == faithful.CALLS.index("find") and entry[1] in ENHANCED.values():
            continue
        out.append(entry)
    return out


def full(buffer):
    return struct.unpack("<I", buffer[faithful.M_LOG:faithful.M_LOG + 4])[0] >= 250


def without_log(buffer):
    return buffer[:faithful.M_LOG] + buffer[faithful.M_LOG + 8 + 32 * 250:]


def output(buffer):
    n = struct.unpack("<I", buffer[faithful.M_OUT - 8:faithful.M_OUT - 4])[0]
    return buffer[faithful.M_OUT:faithful.M_OUT + n]


def values(env, writes):
    at = env.data("s_enhancedProfileValues")
    return [bytes(writes.get(at + 64 * i + k, b"\0")[0] for k in range(64)).split(b"\0")[0] for i in range(len(ENHANCED))]


def test_game_settings_unchanged(env):
    for symbol, cases in ((READ, faithful.profile_cases(25, args=lambda b: [0, b])), (LOAD, faithful.profile_cases(20)),
                          (APPLY, faithful.profile_cases(15)), (SYNC, faithful.profile_cases(15, args=lambda b: [1, b]))):
        for case in cases:
            want = call(env, symbol, case, original=True)
            got = call(env, symbol, case)
            assert got[0] == want[0], symbol
            assert without_log(got[1][-1]) == without_log(want[1][-1]), symbol
            a, b = calls(want[1][-1]), calls(got[1][-1])
            if full(want[1][-1]) or full(got[1][-1]):  # a full log (250 calls): compare what both have
                a, b = a[:min(len(a), len(b))], b[:min(len(a), len(b))]
            assert a == b, symbol
            exe = {a: v for a, v in got[2].items() if a < 0x180000000}
            assert exe == {a: v for a, v in want[2].items() if a < 0x180000000}, symbol


def model_with_enhanced(text, extra_lines=True):
    names, values_ = faithful.random_profile()
    buf = bytearray(faithful.model(names, values_, text=text, present=1.0, per_mode=0.0))
    # the enhanced dvars as model dvars, findable by their hashes
    count = struct.unpack("<I", buf[faithful.M_DVARS - 8:faithful.M_DVARS - 4])[0]
    for k, (key, hash_) in enumerate(ENHANCED.items()):
        at = faithful.M_DVARS + faithful.DVAR * (count + k)
        buf[at:at + 8] = struct.pack("<II", hash_, 0)
        buf[at + 0x1C:at + 0x20] = struct.pack("<I", 2 if key == "FieldOfViewScale" else 1)
        buf[at + 0x28:at + 0x88] = bytes([0x11 * (k + 1)] * 32) * 3
        buf[at + 0x88:at + 0x98] = bytes([k + 1] * 16)
        buf[at + 0x98:at + 0xA0] = struct.pack("<Q", M + at)
    buf[faithful.M_DVARS - 8:faithful.M_DVARS - 4] = struct.pack("<I", count + len(ENHANCED))
    return names, values_, bytes(buf)


def test_reads_enhanced_settings(env):
    text = b'Key0 = "1"\r\nlatelatch = "0" // 0 or 1\r\nKey5 = "2"\r\nFieldOfViewScale = "1.25"\r\nVulkan = "1" // 0 or 1\r\nLowLatency = "3"\r\n'
    names, values_, buf = model_with_enhanced(text)
    case = {"args": [0, buf], "setup": faithful.full_setup(names, values_)}
    value, buffers, writes = call(env, READ, case)
    assert value == 1
    assert values(env, writes) == [b"0", b"1.25", b"1", b"3"], values(env, writes)


def test_applies_and_syncs_enhanced_settings(env):
    names, values_, buf = model_with_enhanced(b"")
    case = {"args": [buf], "setup": faithful.full_setup(names, values_)}
    at = env.data("s_enhancedProfileValues")

    def stored(w):
        w.write(at, b"0".ljust(64, b"\0") + b"1.25".ljust(64, b"\0") + b"1".ljust(64, b"\0") + b"3".ljust(64, b"\0"))
    _, buffers, _ = call(env, APPLY, case, setup=stored)
    sets = [e for e in struct_log(buffers[-1]) if e[0] == faithful.CALLS.index("setstring")]
    assert [s[2] for s in sets[-4:]] == [faithful.h(b"0"), faithful.h(b"1.25"), faithful.h(b"1"), faithful.h(b"3")], sets[-4:]
    # sync stores what the dvars' current values print as
    case = {"args": [0, buf], "setup": faithful.full_setup(names, values_)}
    _, _, writes = call(env, SYNC, case)
    assert values(env, writes) == [bytes([0x11] * 8).hex().encode(), bytes([0x22] * 8).hex().encode(),
                                   bytes([0x33] * 8).hex().encode(), bytes([0x44] * 8).hex().encode()]


def struct_log(buffer):
    n = struct.unpack("<I", buffer[faithful.M_LOG:faithful.M_LOG + 4])[0]
    return [struct.unpack("<4Q", buffer[faithful.M_LOG + 8 + 32 * i:faithful.M_LOG + 40 + 32 * i])
            for i in range(min(n, 250))]


def test_writes_enhanced_settings_last(env):
    names, values_, buf = model_with_enhanced(b"")
    profile = bytearray(buf)
    case = {"args": [bytes(profile)], "setup": faithful.full_setup(names, values_)}
    at = env.data("s_enhancedProfileValues")

    def stored(w):
        w.write(at, b"1".ljust(64, b"\0") + b"1.6".ljust(64, b"\0") + b"0".ljust(64, b"\0") + b"1".ljust(64, b"\0"))
    want = output(call(env, WRITE, case, original=True)[1][-1])
    got = output(call(env, WRITE, case, setup=stored)[1][-1])
    assert got.startswith(want), "the game's settings aren't written as the original writes them"
    extra = got[len(want):].decode()
    assert extra.startswith("\r\n//\r\n//Enhanced build\r\n//\r\n\r\n//Late latch:"), extra
    assert '\r\nLateLatch = "1" // dom1-01010101\r\n' in extra, extra
    assert '//Field of view scale' in extra and 'FieldOfViewScale = "1.6" // dom2-02020202\r\n' in extra, extra
    assert '//Vulkan: ' in extra and '\r\nVulkan = "0" // dom1-03030303\r\n' in extra, extra
    assert '//Low latency mode' in extra and '\r\nLowLatency = "1" // dom1-04040404\r\n' in extra, extra


def test_menu_reaches_enhanced_settings(env):
    names, values_ = faithful.random_profile()
    at = env.data("s_enhancedProfileValues")
    state = faithful.lua_state(["cg_fovUserScale", "1.4"])

    def setup(w):
        faithful.profile_setup(names, values_, loaded=1, changed=0)(w)
    _, _, writes, _ = env.call(SET, [state], ret="int", setup=setup, fakes=faithful.FAKES)
    assert bytes(writes[at + 64 + k][0] for k in range(4)) == b"1.4\0"
    assert writes.get(faithful.CHANGED) == b"\1"

    def stored(w):
        setup(w)
        w.write(at, b"0".ljust(64, b"\0") + b"1.4".ljust(64, b"\0"))
    _, _, _, observed = env.call(GET, [faithful.lua_state(["r_lateLatch"])], ret="int", setup=stored,
                                 fakes=faithful.FAKES)
    assert ("pushlstring", b"0", 1) in observed, observed
