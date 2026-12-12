"""Hand-written cases for game/g_cmds.cpp: Cmd_MenuResponse_f and Cmd_MenuResponse_Precached_f.

atoi (an import) is modelled like the UCRT's. Each input sets up the server command-argument stack (sv_cmd_args at nesting 0: argc and an argv array of scratch
strings), sv_serverId_value, the two server name caches, and the machine-wide lobby-host state. The script calls are
faked and observed (IncInParam, SL_GetStringOfSize with its string, Scr_AddString with its string, the menuresponse
thread start with its entity number and parameters, ScrVar_ReleaseVariable), and so are SpawnSystem_Cmd_User_BadSpawn
and Cbuf_AddText (with the text), so the cases compare exactly what each handler hands on. va keeps its buffer in TLS the emulator lacks, so it is
faked with a small formatter. The script stack top is a
scratch VariableValue, compared through the run's global writes.

The ban message's client number: the original takes the entity's offset in g_entities through an encoded pointer,
0 here (never set), so it prints address/0x4F8; the entity's number is set to that value, which is what the
reconstruction prints (for every real gentity the two agree).

Responses cover the four end-match words in different cases, 'badspawn', ordinary ones, empty, 1023/1024+ characters;
argument counts 0..6; server ids matching or not; menu indexes inside, at and past the cache, negative and huge;
host state set or not.

Mutation check: see the commit adding this file.
"""
import random

from harness import HEAP

MR = "?Cmd_MenuResponse_f@@YAXPEAUgentity_t@@@Z"
MRP = "?Cmd_MenuResponse_Precached_f@@YAXPEAUgentity_t@@@Z"
SV_CMD_ARGS, SERVER_ID = 0x148DEB160, 0x148F8C008
MENUS, EVENTS = 0x14E46E990, 0x14E784B90
SCR_TOP, HOST_A, HOST_B = 0x143F66B70, 0x14BF6C0F8, 0x14BF6C148
ENT_NUMBER = (HEAP // 0x4F8) & 0xFFFFFFFF  # see the docstring

OBSERVE = {"IncInParam": "i", "SL_GetStringOfSize": "sii", "Scr_AddString": "is", "sub_1413907F0": "iiqii",
           "ScrVar_ReleaseVariable": "ii", "Cbuf_AddText": "is", "SpawnSystem_Cmd_User_BadSpawn": "q"}
FAKES = {"IncInParam": lambda mu: None, "SL_GetStringOfSize": lambda mu: 0x1234,
         "Scr_AddString": lambda mu: None, "sub_1413907F0": lambda mu: 0x77,
         "ScrVar_ReleaseVariable": lambda mu: None, "Cbuf_AddText": lambda mu: None,
         "SpawnSystem_Cmd_User_BadSpawn": lambda mu: None, "va": None}


def crt_atoi(mu):
    """atoi as the UCRT does it: skip white space, an optional sign, decimal digits, clamped to the int range."""
    from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RAX
    a = mu.reg_read(UC_X86_REG_RCX)
    raw = b""
    while len(raw) < 0x400:
        c = bytes(mu.mem_read(a + len(raw), 1))
        if c == b"\0":
            break
        raw += c
    t = raw.lstrip(b" \t\n\v\f\r")
    sign = -1 if t[:1] == b"-" else 1
    if t[:1] in (b"-", b"+"):
        t = t[1:]
    digits = b""
    for ch in t:
        if not 0x30 <= ch <= 0x39:
            break
        digits += bytes([ch])
    v = sign * int(digits) if digits else 0
    v = max(-2**31, min(2**31 - 1, v))
    mu.reg_write(UC_X86_REG_RAX, v & 0xFFFFFFFF)


VA_OUT = 0x005F0000  # inside the harness scratch region, past anything a setup hands out


def fake_va(mu):
    """va (1423B4CF0) keeps its buffer in TLS the emulator lacks: format %i/%d/%s here, into scratch."""
    import struct
    from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RSP

    def cstr(a):
        out = b""
        while len(out) < 0x1000:
            c = bytes(mu.mem_read(a + len(out), 1))
            if c == b"\0":
                break
            out += c
        return out
    fmt = cstr(mu.reg_read(UC_X86_REG_RCX))
    regs = [mu.reg_read(r) for r in (UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9)]
    rsp = mu.reg_read(UC_X86_REG_RSP)
    args = regs + [struct.unpack("<Q", bytes(mu.mem_read(rsp + 0x28 + 8 * k, 8)))[0] for k in range(4)]
    out, i, n = b"", 0, 0
    while i < len(fmt):
        if fmt[i] == 0x25 and i + 1 < len(fmt):
            spec = fmt[i + 1]
            if spec in (0x69, 0x64):
                v = args[n] & 0xFFFFFFFF
                out += str(v - (1 << 32) if v >> 31 else v).encode()
            elif spec == 0x73:
                out += cstr(args[n])
            else:
                out += fmt[i:i + 2]
            n += spec in (0x69, 0x64, 0x73)
            i += 2
            continue
        out += fmt[i:i + 1]
        i += 1
    mu.mem_write(VA_OUT, out + b"\0")
    return VA_OUT


def entity(number=None):
    return (ENT_NUMBER if number is None else number).to_bytes(4, "little") + bytes(0x4F4)


SVS_CLIENTS_PTR, SESSION_MODE = 0x148F8CD98, 0x158AE65C4
CLIENTS_AT = 0x00508000  # scratch: client 0 at +0, client 1 at +0xE5170 (both inside the scratch region)


def make_setup(args, server_id=7, host=(1, 2), menus=None, events=None, clients=None, mode=None):
    """clients: {client number: netadr type} written to svs.clients[n].remoteAddress.type (0/2 local, 4 remote);
    mode: the session mode in com_sessionModeState's low 4 bits."""
    def setup(w):
        w.m.on_import("api-ms-win-crt-convert-l1-1-0.dll!atoi", crt_atoi)
        argv = [w.cstr(a) if a is not None else 0 for a in args]
        table = w.alloc(b"".join(v.to_bytes(8, "little") for v in argv) + bytes(8))
        w.u32(SV_CMD_ARGS, 0)
        w.u32(SV_CMD_ARGS + 0x64, len(args))
        w.u64(SV_CMD_ARGS + 0x88, table)
        w.u32(SERVER_ID, server_id)
        w.u32(HOST_A, host[0])
        w.u32(HOST_B, host[1])
        w.u64(SCR_TOP, w.alloc(bytes(16)))
        for i, name in (menus or {}).items():
            w.write(MENUS + i * 0x408, name.encode() + b"\0")
        for i, name in (events or {}).items():
            w.write(EVENTS + i * 0x408, name.encode() + b"\0")
        if clients is not None:
            w.u64(SVS_CLIENTS_PTR, CLIENTS_AT)
            for n, kind in clients.items():
                w.u32(CLIENTS_AT + n * 0xE5170 + 0x34, kind)
        if mode is not None:
            w.u32(SESSION_MODE, mode & 0xF)
    return setup


RESPONSES = ["endround", "ENDROUND", "endGame", "killserverpc", "KillServerPC", "badspawn", "BadSpawn", "class_assault",
             "changeteam", "", "endround ", "endroun", "endrounds", "restart_level_zm", "x" * 1023, "y" * 1100]


def mr_inputs():
    r = random.Random(86)
    out = []
    for resp in RESPONSES:
        for host in ((1, 2), (0, 2), (1, 1), (0, 0)):
            out.append({"args": [entity()], "setup": make_setup(["mr", "7", "3", resp], host=host,
                                                                menus={3: "popup_leavegame"})})
    for argc in range(0, 7):
        out.append({"args": [entity()], "setup": make_setup((["mr", "7", "3", "endround", "extra", "x"])[:argc])})
    for _ in range(80):
        idx = r.choice(["0", "1", "63", "64", "65", "-1", "4294967295", "99999999", "abc", str(r.randrange(0, 70))])
        out.append({"args": [entity()],
                    "setup": make_setup(["mr", r.choice(["7", "8", "-7", "007", ""]), idx, r.choice(RESPONSES)],
                                        host=r.choice(((1, 2), (0, 2))),
                                        menus={1: "menu_one", 63: "menu_last", 0: "menu_zero"}),
                    })
    out.append({"args": [entity()], "setup": make_setup(["mr", "7", None, None])})
    return out


def mrp_inputs():
    r = random.Random(87)
    out = []
    menus = {1: "popup_leavegame", 0x40: "menu_cap"}
    events = {1: "endround", 2: "endgame", 3: "killserverpc", 4: "changeclass", 0x100: "ev_cap"}
    for menu_idx in ("0", "1", "64", "3"):
        for resp in ("0", "1", "2", "3", "4", "256", "endround", "changeclass", "abc", ""):
            out.append({"args": [entity()], "setup": make_setup(["mr", "7", menu_idx, resp], menus=menus, events=events)})
    for argc in range(0, 7):
        out.append({"args": [entity()], "setup": make_setup((["mr", "7", "1", "1", "x", "y"])[:argc], menus=menus,
                                                           events=events)})
    for _ in range(40):
        out.append({"args": [entity()], "setup": make_setup(
            ["mr", r.choice(["7", "8"]), str(r.randrange(0, 3)), str(r.choice([0, 1, 2, 3, 4, 5, 255, 256]))],
            menus=menus, events=events)})
    return out


FAKES["va"] = fake_va

CASES = [{"symbol": MR, "ret": "void", "inputs": mr_inputs(), "fakes": FAKES, "observe": OBSERVE},
         {"symbol": MRP, "ret": "void", "inputs": mrp_inputs(), "fakes": FAKES, "observe": OBSERVE}]
