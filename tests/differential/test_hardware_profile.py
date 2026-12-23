"""Hand-written cases for the hardware profile (players/config.ini: universal/hardware_profile.h).

The setting table (s_hardwareProfileSettings, 1433881B0) is filled by a static initializer the harness doesn't run, so
each case's setup writes it: 58 entries with key strings and the real hashes of real setting names, sometimes with a
hash repeated (the first entry wins) or a key missing. The stored values (s_hardwareProfile, 159B7D390) and its
loaded and changed flags are set per case and compared as globals.

The Lua calls get a lua_State in their argument buffer. The arguments come through sub_14013D590, faked to return the
strings the case gives for stack indexes 1 and 2 (a nil argument is a null); hksi_lua_pushlstring is faked to record
the string and push it. Dvar_GenerateHash runs for real.
"""
import random
import struct

import syms
from harness import HEAP, SCRATCH, _MACHINES
from unicorn.x86_const import UC_X86_REG_R8, UC_X86_REG_RDX

rng = random.Random(58)

TABLE, PROFILE = 0x1433881B0, 0x159B7D390
COUNT, VALUE = 58, 0x40
LOADED, CHANGED = PROFILE + COUNT * VALUE, PROFILE + COUNT * VALUE + 1
L = HEAP
ARGS = L + 0x200       # the two argument string pointers sub_14013D590 returns
STRINGS = L + 0x300    # their text
KEYS = SCRATCH + 0x50000

GET = "?Lua_CoD_LuaCall_GetHardwareProfileValueAsString@@YAHPEAUlua_State@@@Z"
SET = "?Lua_CoD_LuaCall_SetHardwareProfileValue@@YAHPEAUlua_State@@@Z"

NAMES = ["com_maxfps", "com_drawFPS_PC", "com_smoothFrames", "cg_fov_default", "splitscreen_horizontal", "cl_voice",
         "snd_losOcclusion", "m_mouseFilter", "m_mouseAcceleration", "m_mouseSensitivity", "m_pitch", "cl_freelook",
         "r_maxFrameLatency", "r_serializeRendering", "r_recommendedSet", "r_driverVersion_nvidia", "r_fullscreen",
         "r_mode", "r_refreshRate", "r_vsync", "r_monitor", "r_textureQuality", "r_shadowQuality", "r_aaTechnique",
         "r_sceneBrightness", "r_dof_enable", "r_ssaoTechnique", "r_motionBlurMode", "r_volumetricLighting"]
NAMES += [f"hw_setting_{i}" for i in range(COUNT - len(NAMES))]


def fnv(name):
    v = 0x4B9ACE2F
    for b in name.lower().encode() + b"\0":
        v = ((v ^ b) * 0x1000193) & 0xFFFFFFFF
    return v


def record(mu, *values):
    _MACHINES[id(mu)].observed.append(values)


def get_arg(mu):
    index = mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF
    return struct.unpack("<Q", bytes(mu.mem_read(ARGS + 8 * (index - 1), 8)))[0] if index in (1, 2) else 0


def pushlstring(mu):
    m = _MACHINES[id(mu)]
    s, n = mu.reg_read(UC_X86_REG_RDX), mu.reg_read(UC_X86_REG_R8)
    record(mu, "pushlstring", m.read_cstr(s), n)
    top = struct.unpack("<Q", bytes(mu.mem_read(L + 0x48, 8)))[0]
    mu.mem_write(top, struct.pack("<IIQ", 4, 0, 0x5757))
    mu.mem_write(L + 0x48, struct.pack("<Q", top + 0x10))


FAKES = {"sub_14013D590": get_arg, "hksi_lua_pushlstring": pushlstring}


def lua_state(args):
    """The lua_State (top and base at +0x48 and +0x50, a value stack after them) and the argument strings."""
    buf = bytearray(0x800)
    buf[0x48:0x58] = struct.pack("<QQ", L + 0x100, L + 0x100)
    at = STRINGS
    for i, text in enumerate(args):
        if text is None:
            continue
        data = text.encode() + b"\0"
        buf[at - L:at - L + len(data)] = data
        buf[ARGS - L + 8 * i:ARGS - L + 8 * i + 8] = struct.pack("<Q", at)
        at += len(data) + 7 & ~7
    return bytes(buf)


def profile_setup(names, values, loaded=1, changed=0):
    def setup(w):
        for i, name in enumerate(names):
            key = KEYS + 0x40 * i
            w.write(key, f"Key{i}".encode() + b"\0")
            w.u64(TABLE + 0x18 * i, key)
            w.u32(TABLE + 0x18 * i + 8, fnv(name) if name else 0)
            w.u64(TABLE + 0x18 * i + 0x10, 0)
        for i, value in enumerate(values):
            w.write(PROFILE + VALUE * i, value.encode()[:VALUE - 1].ljust(VALUE, b"\0"))
        w.write(LOADED, bytes([loaded, changed]))
    return setup


def random_profile():
    names = list(NAMES)
    rng.shuffle(names)
    if rng.random() < 0.3:
        names[rng.randrange(1, COUNT)] = names[rng.randrange(COUNT)]  # a hash listed twice: the first wins
    values = [rng.choice(["", "1", "0", "165", "1.000", "2560x1440", "fullscreen", "x" * 63]) for _ in range(COUNT)]
    return names, values


def get_cases():
    out = []
    for _ in range(40):
        names, values = random_profile()
        ask = rng.choice(names + ["not_a_setting", "COM_MAXFPS", names[-1], names[0]])
        out.append({"args": [lua_state([ask])], "setup": profile_setup(names, values, loaded=rng.random() > 0.15)})
    return out


def set_cases():
    out = []
    for _ in range(50):
        names, values = random_profile()
        ask = rng.choice(names + ["not_a_setting", names[-1], names[0]])
        value = rng.choice([None, "", "1", "144", "x" * 62, "y" * 63, "z" * 64, "w" * 100])
        out.append({"args": [lua_state([ask, value])],
                    "setup": profile_setup(names, values, loaded=rng.random() > 0.15, changed=rng.randrange(2))})
    return out


CASES = [
    {"symbol": GET, "ret": "int", "fakes": FAKES, "inputs": get_cases()},
    {"symbol": SET, "ret": "int", "fakes": FAKES, "inputs": set_cases()},
]


# ---- The profile functions: dvars, config.ini and the parser, faked over one model ------------------------------
# Every function below gets the model as its first buffer argument (at HEAP; the ones that take a profile pointer get
# it there too, at the model's start). The dvars they find are model structs (dvar_t's PC layout: type at 0x1C, values
# at 0x28/0x48/0x68, domain 0x88; a session-mode dvar's per-mode dvar is kept at 0x98), the file they read is model
# text, what they write is collected in the model, and the parser is a small tokenizer over the model's parse state
# that can, on a schedule, leave an unget token behind as a caller of Com_UngetToken would. Every faked call is logged
# in the model, so both runs must make the same calls with the same arguments.
import zlib  # noqa: E402

from unicorn.x86_const import UC_X86_REG_R9, UC_X86_REG_RCX, UC_X86_REG_RSP, UC_X86_REG_XMM2  # noqa: E402

M = HEAP
M_LOG, M_DVARS, M_TEXT, M_OUT, M_PARSE, M_STRINGS, M_PLAN = 0x1000, 0x3000, 0x6000, 0xE000, 0x12000, 0x17000, 0x18000
M_SIZE = 0x19000
DVAR = 0xA0
CALLS = ["find", "mode", "reset", "equal", "tostring", "setvariant", "setstring", "domain", "begin_remote",
         "end_remote", "open_read", "open_write", "fread", "fclose", "printf", "begin_parse", "parse", "error"]
FILE_HANDLE = 0xF11E0000


def u64(mu, va):
    return struct.unpack("<Q", bytes(mu.mem_read(va, 8)))[0]


def u32(mu, va):
    return struct.unpack("<I", bytes(mu.mem_read(va, 4)))[0]


def cstr(mu, va):
    return _MACHINES[id(mu)].read_cstr(va) if va else b""


def h(data):
    return zlib.crc32(data)


def log(mu, name, a=0, b=0, c=0):
    n = u32(mu, M + M_LOG)
    if n < 250:
        mu.mem_write(M + M_LOG + 8 + 32 * n, struct.pack("<4Q", CALLS.index(name), a & (2**64 - 1), b & (2**64 - 1),
                                                         c & (2**64 - 1)))
    mu.mem_write(M + M_LOG, struct.pack("<I", n + 1))


def reg(mu, r):
    return mu.reg_read(r)


def stack_arg(mu, i):  # the i-th argument (0-based) from the stack, at a faked function's entry
    return u64(mu, mu.reg_read(UC_X86_REG_RSP) + 8 + 8 * i)


def dvar_off(va):
    return va - (M + M_DVARS) if va else -1


def find(mu):
    hash_ = reg(mu, UC_X86_REG_RCX) & 0xFFFFFFFF
    count = u32(mu, M + M_DVARS - 8)
    for j in range(count):
        at = M + M_DVARS + DVAR * j
        if u32(mu, at) == hash_ and u32(mu, at + 4) == 0:  # +4: 1 for a per-mode dvar, not findable by hash
            log(mu, "find", hash_, j)
            return at
    log(mu, "find", hash_, 2**32)
    return 0


def mode(mu):
    dvar, m = reg(mu, UC_X86_REG_RCX), reg(mu, UC_X86_REG_RDX) & 0xFFFFFFFF
    log(mu, "mode", dvar_off(dvar), m)
    return u64(mu, dvar + 0x98)


def reset(mu):
    log(mu, "reset", dvar_off(reg(mu, UC_X86_REG_RCX)), reg(mu, UC_X86_REG_RDX) & 0xFFFFFFFF)


def equal(mu):
    a, b = bytes(mu.mem_read(reg(mu, UC_X86_REG_RDX), 32)), bytes(mu.mem_read(reg(mu, UC_X86_REG_R8), 32))
    log(mu, "equal", reg(mu, UC_X86_REG_RCX) & 0xFFFFFFFF, h(a), h(b))
    return int(a == b)


def tostring(mu):
    dvar, value = reg(mu, UC_X86_REG_RCX), bytes(mu.mem_read(reg(mu, UC_X86_REG_RDX), 32))
    log(mu, "tostring", dvar_off(dvar), h(value))
    n = u32(mu, M + M_STRINGS)
    mu.mem_write(M + M_STRINGS, struct.pack("<I", n + 1))
    text = value[:8].hex().encode()
    if value[8] == 0xEE:  # a value whose text is longer than a setting can hold
        text = text * 6
    at = M + M_STRINGS + 0x10 + 0x100 * (n % 15)
    mu.mem_write(at, text + b"\0")
    return at


def setvariant(mu):
    dvar, value = reg(mu, UC_X86_REG_RCX), bytes(mu.mem_read(reg(mu, UC_X86_REG_RDX), 32))
    log(mu, "setvariant", dvar_off(dvar), h(value), reg(mu, UC_X86_REG_R8) & 0xFFFFFFFF)
    mu.mem_write(dvar + 0x28, value)


def setstring(mu):
    dvar, text = reg(mu, UC_X86_REG_RCX), cstr(mu, reg(mu, UC_X86_REG_RDX))
    log(mu, "setstring", dvar_off(dvar), h(text), reg(mu, UC_X86_REG_R8) & 0xFFFFFFFF)


def domain(mu):
    type_, dom, out = reg(mu, UC_X86_REG_RCX) & 0xFFFFFFFF, reg(mu, UC_X86_REG_RDX), reg(mu, UC_X86_REG_R8)
    data = bytes(mu.mem_read(dom, 16))
    log(mu, "domain", type_, h(data))
    mu.mem_write(out, f"dom{type_}-{data[:4].hex()}".encode() + b"\0")
    return out


def begin_remote(mu):
    log(mu, "begin_remote")


def end_remote(mu):
    log(mu, "end_remote")


def open_read(mu):
    log(mu, "open_read", h(cstr(mu, reg(mu, UC_X86_REG_RCX))), h(cstr(mu, reg(mu, UC_X86_REG_RDX))))
    return FILE_HANDLE if u32(mu, M + M_PLAN + 0x10) else 0


def open_write(mu):
    log(mu, "open_write", h(cstr(mu, reg(mu, UC_X86_REG_RCX))), h(cstr(mu, reg(mu, UC_X86_REG_RDX))))
    return FILE_HANDLE + 1 if u32(mu, M + M_PLAN + 0x14) else 0


def fread(mu):
    buf, size, count, f = (reg(mu, r) for r in (UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9))
    log(mu, "fread", size, count, f)
    text = bytes(mu.mem_read(M + M_TEXT, u32(mu, M + M_TEXT - 8)))[:count]
    mu.mem_write(buf, text)
    # where the text went (the function's own stack buffer): the parser logs positions relative to it
    mu.mem_write(TEXT_AT, struct.pack("<Q", buf))
    return len(text)


def fclose(mu):
    log(mu, "fclose", reg(mu, UC_X86_REG_RCX))
    return 0


def printf(mu):
    f, fmt = reg(mu, UC_X86_REG_RCX), cstr(mu, reg(mu, UC_X86_REG_RDX))
    args = [reg(mu, UC_X86_REG_R8), reg(mu, UC_X86_REG_R9), stack_arg(mu, 4), stack_arg(mu, 5)]
    out, k = b"", 0
    for i, part in enumerate(fmt.split(b"%s")):
        out += part
        if i < fmt.count(b"%s"):
            out += cstr(mu, args[k])
            k += 1
    log(mu, "printf", f, h(fmt))
    n = u32(mu, M + M_OUT - 8)
    mu.mem_write(M + M_OUT + n, out[:0x3FF0 - n])
    mu.mem_write(M + M_OUT - 8, struct.pack("<I", min(n + len(out), 0x3FF0)))


PI = 0x440


# The parse state lives in scratch memory, not in the model: its backup pointer points into the function's own stack
# buffer, which sits at a different address in each build. What the function does with it shows in the parser's log
# (positions relative to the text, the line count, the unget flag).
PARSE = SCRATCH + 0x60000
TEXT_AT = SCRATCH + 0x5F000


def parse_info(mu):
    base = PARSE
    return base, base + PI * u32(mu, base + 0x4400)


def begin_parse(mu):
    log(mu, "begin_parse", h(cstr(mu, reg(mu, UC_X86_REG_RCX))))
    base, _ = parse_info(mu)
    num = u32(mu, base + 0x4400) + 1
    mu.mem_write(base + 0x4400, struct.pack("<I", num))
    pi = base + PI * num
    mu.mem_write(pi + 0x404, struct.pack("<I", 1))
    mu.mem_write(pi + 0x408, bytes([0, u32(mu, M + M_PLAN + 0x18) & 1]))


def get_parse(mu):
    return PARSE


def parse(mu):
    """Com_ParseExt over the model text: quoted strings or words; without line breaks, a newline ends the line ("")."""
    data_p, breaks = reg(mu, UC_X86_REG_RCX), reg(mu, UC_X86_REG_RDX) & 0xFF
    _, pi = parse_info(mu)
    p = u64(mu, data_p)
    calls = u32(mu, M + M_PLAN + 0x100)
    mu.mem_write(M + M_PLAN + 0x100, struct.pack("<I", calls + 1))
    _, pi0 = parse_info(mu)
    log(mu, "parse", p - u64(mu, TEXT_AT) if p else -1, breaks | u32(mu, pi0 + 0x404) << 8,
        bytes(mu.mem_read(pi0 + 0x408, 2))[0] | u32(mu, PARSE + 0x4400) << 8)
    token = b""
    if p:
        mu.mem_write(pi + 0x430, struct.pack("<Q", p))
        mu.mem_write(pi + 0x428, struct.pack("<I", u32(mu, pi + 0x404)))
        lines = u32(mu, pi + 0x404)
        while True:
            c = bytes(mu.mem_read(p, 1))[0]
            if c == 0:
                p = 0
                break
            if c == 10:
                if not breaks:
                    break
                lines += 1
            if c > 32:
                break
            p += 1
        if p:
            c = bytes(mu.mem_read(p, 1))[0]
            if c == 34:
                p += 1
                while True:
                    c = bytes(mu.mem_read(p, 1))[0]
                    if c in (0, 34, 10):
                        break
                    token += bytes([c])
                    p += 1
                if c == 34:
                    p += 1
            elif c != 10:
                while c > 32:
                    token += bytes([c])
                    p += 1
                    c = bytes(mu.mem_read(p, 1))[0]
        mu.mem_write(pi + 0x404, struct.pack("<I", lines))
        mu.mem_write(data_p, struct.pack("<Q", p))
    mu.mem_write(pi, token[:1023] + b"\0")
    # an unget left behind on this call, as a caller of Com_UngetToken would
    plan = bytes(mu.mem_read(M + M_PLAN + 0x20, 64))
    if calls < 64 and plan[calls]:
        mu.mem_write(pi + 0x408, b"\1")
    return pi


def error(mu):
    log(mu, "error", reg(mu, UC_X86_REG_R8) & 0xFFFFFFFF)


PROFILE_FAKES = {"Dvar_FindVar": find, "Dvar_GetSessionModeSpecificDvarInternal": mode, "Dvar_Reset": reset,
                 "Dvar_ValuesEqual": equal, "Dvar_ValueToString": tostring, "Dvar_SetVariant": setvariant,
                 "Dvar_SetFromStringFromSource": setstring, "Dvar_DomainToString_Internal": domain,
                 # reconstructed (matches): faked by decorated name, so the reconstruction's own copy is faked too
                 "?R_BeginRemoteScreenUpdate@@YAXXZ": begin_remote, "?R_EndRemoteScreenUpdate@@YAXXZ": end_remote,
                 "FS_FOpenFileReadFromDir": open_read, "FS_FOpenFileWriteToDir": open_write,
                 "api-ms-win-crt-stdio-l1-1-0.dll!fread": fread, "api-ms-win-crt-stdio-l1-1-0.dll!fclose": fclose,
                 "FS_Printf": printf, "Com_BeginParseSession": begin_parse, "Com_GetParseThreadInfo": get_parse,
                 "Com_ParseExt": parse, "Com_Error_": error}

SAVE_DIR_DVAR, SESSION_MODE = 0x1491000D8, 0x158AE65C4


def model(names, profile_values=None, text=b"", readable=1, writable=1, space_delimited=0, ungets=(), present=0.8,
          per_mode=0.2, parse_depth=0):
    """The model buffer and the dvars in it (by setting index: dvar offset or None)."""
    buf = bytearray(M_SIZE)
    if profile_values:
        for i, v in enumerate(profile_values):
            data = v.encode()[:VALUE - 1]
            buf[VALUE * i:VALUE * i + len(data)] = data
        buf[COUNT * VALUE:COUNT * VALUE + 2] = bytes([1, rng.randrange(2)])
    dvars, j = [], 0
    for name in names:
        if not name or rng.random() > present:
            continue
        at = M_DVARS + DVAR * j
        type_ = rng.choice([1, 2, 6, 7, 8, 15 if rng.random() < per_mode else 6])
        current = bytes(rng.randrange(256) for _ in range(32))
        latched = current if rng.random() < 0.6 else bytes(rng.randrange(256) for _ in range(32))
        if rng.random() < 0.1:
            current = current[:8] + b"\xEE" + current[9:]
        buf[at:at + 8] = struct.pack("<II", fnv(name), 0)
        buf[at + 0x1C:at + 0x20] = struct.pack("<I", type_)
        buf[at + 0x28:at + 0x88] = current + latched + bytes(rng.randrange(256) for _ in range(32))
        buf[at + 0x88:at + 0x98] = bytes(rng.randrange(256) for _ in range(16))
        target = M + at
        if type_ == 15:  # its mode's own dvar, a separate model dvar not findable by hash
            j += 1
            sub = M_DVARS + DVAR * j
            buf[sub:sub + 8] = struct.pack("<II", 0x1234, 1)
            buf[sub + 0x1C:sub + 0x20] = struct.pack("<I", rng.choice([1, 6, 8]))
            cur = bytes(rng.randrange(256) for _ in range(32))
            buf[sub + 0x28:sub + 0x98] = cur + (cur if rng.random() < 0.5 else bytes(32)) + bytes(48)
            target = M + sub
        buf[at + 0x98:at + 0xA0] = struct.pack("<Q", target)
        j += 1
    buf[M_DVARS - 8:M_DVARS - 4] = struct.pack("<I", j)
    buf[M_TEXT - 8:M_TEXT - 4] = struct.pack("<I", len(text))
    buf[M_TEXT:M_TEXT + len(text)] = text
    buf[M_PLAN + 0x10:M_PLAN + 0x1C] = struct.pack("<III", readable, writable, space_delimited)
    for k in ungets:
        buf[M_PLAN + 0x20 + k] = 1
    return bytes(buf)


def full_setup(names, values, loaded=1, changed=0, save_dir=0, mode=1, parse_depth=0):
    base = profile_setup(names, values, loaded, changed)

    def setup(w):
        base(w)
        w.m.mu.mem_write(PARSE, bytes(0x4400 + 0x10))
        w.m.mu.mem_write(PARSE + 0x4400, struct.pack("<I", parse_depth))
        w.m.mu.mem_write(TEXT_AT, bytes(8))
        w.u64(SAVE_DIR_DVAR, M + M_DVARS + DVAR * 60 if save_dir else 0)
        w.u32(SESSION_MODE, mode)
    return setup


def config_text(names):
    """A config.ini as the game writes it, with keys in other cases, lines it doesn't know, broken lines."""
    lines = []
    for i, name in enumerate(names):
        key = f"Key{i}"
        r = rng.random()
        if r < 0.1:
            key = key.upper()
        elif r < 0.15:
            key = "Unknown" + key
        value = rng.choice(["1", "0", "165", "2560x1440", '"quoted value"', '"' + "q" * 80 + '"', '""'])
        sep = rng.choice([" = ", "=", " == ", " : ", " = "])
        comment = rng.choice(["", " // 0 or 1", "\t// %g to %g"])
        if rng.random() < 0.05:
            lines.append(f"{key}{sep}")  # no value
        elif rng.random() < 0.2:
            lines.append(f"//{name} setting")
            lines.append(f"{key}{sep}{value}{comment}")
        else:
            lines.append(f"{key}{sep}{value}{comment}")
    rng.shuffle(lines)
    return ("\r\n".join(lines) + rng.choice(["", "\r\n", "\n\n"])).encode()


def profile_cases(n, **kw):
    out = []
    for _ in range(n):
        names, values = random_profile()
        text = config_text(names) if rng.random() < 0.85 else rng.choice([b"", b"\n\n", b"x" * 0x9000])
        ungets = sorted(rng.sample(range(40), rng.randrange(0, 4))) if rng.random() < 0.4 else ()
        buf = model(names, values, text=text, readable=int(rng.random() > 0.1), writable=int(rng.random() > 0.1),
                    space_delimited=rng.randrange(2), ungets=ungets)
        out.append({"args": kw.get("args", lambda b: [b])(buf),
                    "setup": full_setup(names, values, loaded=int(rng.random() > 0.15), changed=rng.randrange(2),
                                        save_dir=rng.randrange(2), mode=rng.choice([0, 1, 2, 0xF, 0x13]),
                                        parse_depth=rng.choice([0, 0, 2]))})
    return out


CASES += [
    {"symbol": "?HardwareProfile_ReadFile@@YA_NPEAXPEAUHardwareProfile@@@Z", "ret": "char", "fakes": PROFILE_FAKES,
     "inputs": profile_cases(40, args=lambda b: [0, b])},
    {"symbol": "?HardwareProfile_Load@@YA_NPEAUHardwareProfile@@@Z", "ret": "char", "fakes": PROFILE_FAKES,
     "inputs": profile_cases(30)},
    {"symbol": "?HardwareProfile_Write@@YAXPEBUHardwareProfile@@@Z", "ret": "void", "fakes": PROFILE_FAKES,
     "inputs": profile_cases(30)},
    {"symbol": "?HardwareProfile_Init@@YAXXZ", "ret": "void", "fakes": PROFILE_FAKES, "inputs": profile_cases(20)},
    {"symbol": "?HardwareProfile_Apply@@YAXXZ", "ret": "void", "fakes": PROFILE_FAKES, "inputs": profile_cases(20)},
    {"symbol": "?HardwareProfile_SyncWithDvars@@YAX_N@Z", "ret": "void", "fakes": PROFILE_FAKES,
     "inputs": profile_cases(30, args=lambda b: [rng.randrange(2), b])},
    {"symbol": "?HardwareProfile_Flush@@YAXXZ", "ret": "void", "fakes": PROFILE_FAKES, "inputs": profile_cases(20)},
    {"symbol": "?Lua_CoD_LuaCall_SaveHardwareProfile@@YAHPEAUlua_State@@@Z", "ret": "int", "fakes": PROFILE_FAKES,
     "inputs": profile_cases(15)},
    {"symbol": "?Lua_CoD_LuaCall_ApplyHardwareProfileSettings@@YAHPEAUlua_State@@@Z", "ret": "int",
     "fakes": PROFILE_FAKES, "inputs": profile_cases(10)},
    {"symbol": "?Lua_CoD_LuaCall_SyncHardwareProfileWithDvars@@YAHPEAUlua_State@@@Z", "ret": "int",
     "fakes": PROFILE_FAKES, "inputs": profile_cases(10)},
]


# ---- ResetHardwareProfileSettings: everything it calls is faked and observed; what it hands to the settings lookup is
# recorded without its padding, and the lookup fills the setting in, which the set then has to be given.
RESET = "?Lua_CoD_LuaCall_ResetHardwareProfileSettings@@YAHPEAUlua_State@@@Z"
RESET_DVARS = ["cg_fov_default", "splitscreen_horizontal", "com_drawFPS_PC"]


def reset_input(found, filled, dvars):
    calls = []

    def setting(mu, at):
        raw = bytes(mu.mem_read(at, 0x20))
        return raw[:1] + raw[4:12] + raw[16:]

    def lookup(mu):
        m, n = _MACHINES[id(mu)], len(calls)
        at = mu.reg_read(UC_X86_REG_R8)
        calls.append(n)
        record(mu, "lookup", m.read_cstr(mu.reg_read(UC_X86_REG_RCX)), mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF,
               setting(mu, at))
        if found[n]:
            mu.mem_write(at, filled[n])
            mu.mem_write(mu.reg_read(UC_X86_REG_R9), struct.pack("<Q", 0x77770000 + n))
        return 0xABCD00 | found[n]

    def setter(name):
        def fn(mu):
            value = (mu.reg_read(UC_X86_REG_XMM2) if name == "float" else mu.reg_read(UC_X86_REG_R8)) & 0xFFFFFFFF
            record(mu, name, mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF, setting(mu, mu.reg_read(UC_X86_REG_RDX)), value,
                   mu.reg_read(UC_X86_REG_R9))
            return 1
        return fn

    def setup(w):
        calls.clear()
        for name, value in zip(RESET_DVARS, dvars):
            w.u64(syms.va(name), value)
    return {"args": [bytes(0x100)], "setup": setup,
            "fakes": {"sub_14171DD80": lookup, "sub_14171EAE0": setter("float"), "Settings_SetInt_Internal": setter("int"),
                      "Dvar_Reset": lambda mu: None, "sub_141DA9940": lambda mu: None,
                      "HardwareProfile_SyncWithDvars": lambda mu: None}}


def reset_cases():
    return [reset_input((a, b), (rng.randbytes(0x20), rng.randbytes(0x20)), [rng.getrandbits(40) for _ in range(3)])
            for a in (0, 1) for b in (0, 1) for _ in range(3)]


CASES += [{"symbol": RESET, "ret": "int", "inputs": reset_cases(),
           "observe": {"Dvar_Reset": "qi", "sub_141DA9940": "b", "HardwareProfile_SyncWithDvars": "b"}}]
