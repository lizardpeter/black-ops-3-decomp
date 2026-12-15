"""Hand-written cases for client/cl_parse.cpp: CL_ParseGamestate (1414153C0).

Buffers passed in order: the msg_t (0x38), the packet (its data), the local client's connection record
(0x25378 * (lc + 1)) and a clientActive_t stand-in (0x24600 bytes, big enough for every offset the function
dereferences itself; the baseline state buffer is faked). The connection and client pointers are installed in
clientConnections and returned by the faked CL_GetLocalClientGlobals.

Faked for both runs, recording their arguments (client-relative offsets for pointers into the two buffers):
CL_GetLocalClientGlobals; sub_1413E4FE0, sub_141406C50, CL_ResetSkeletonCache, sub_1414E1610 (returns bspLocal),
sub_141414DC0, CL_InitCGame, sub_141561AB0, sub_1414151B0, sub_14155F6E0, sub_1414150E0 (only named),
sub_142223C00 and sub_142224D40 (sequences per input, advancing msg->bit), sub_142224900, sub_14223E9F0,
sub_1423836C0 (records the string), sub_14220C7F0 (returns settingsOk), sub_142662590, sub_1427C9D20,
BG_LoadDefaultWeaponAttachment, sub_1427CB570, sub_1427CC390, sub_1409BE030, BG_Cache_Init, sub_140138970,
BG_Cache_RegisterSupportedConfigStringAtIndex (records the index), BG_GetFactionColor (returns factionOk and
writes three floats), Dvar_GetBool (per-dvar answers), Dvar_SetInt, sscanf (records the format string and string),
R_BeginRemoteScreenUpdate and R_EndRemoteScreenUpdate, SV_DropClient is not used. Com_Error_ records its format
and up to two stack arguments. MSG_ReadShort/ReadLong and sub_142224AA0 are the original's.

Inputs: the header fields and all three checksum errors, the early-return guard's conditions, commands 0x02,
0x03, 0x04, unknown commands and truncation at each point, the item list with counts 0..80 and more than 32
entries (the B0098 overflows into what follows the table), entity-state loops, settings/Lua/faction branches,
the clientUIActive branch (inactive and active, default-weapon states), both local clients and both
clientGameStates lookups.

Mutation check: see the commit adding this file.
"""
import random
import struct

import lobbymsg
import syms
from harness import HEAP, SCRATCH, _MACHINES
from unicorn.x86_const import UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9, UC_X86_REG_RSP

SYM = "?CL_ParseGamestate@@YAXHPEAUmsg_t@@@Z"
CONNECTION = 0x25378
CLIENT_GLOBALS_LEN = 0x24600
D_GUARD, D_BSP, D_BITFIELD, D_LUA, D_UI, D_PAUSED = 0x5101, 0x5102, 0x5103, 0x5104, 0x5105, 0x5106


def arg(mu, i):
    if i < 4:
        return mu.reg_read((UC_X86_REG_RCX, UC_X86_REG_RDX, UC_X86_REG_R8, UC_X86_REG_R9)[i])
    return struct.unpack("<Q", bytes(mu.mem_read(mu.reg_read(UC_X86_REG_RSP) + 8 + 8 * i, 8)))[0]


def rec(mu, item):
    m = _MACHINES[id(mu)]
    m.observed.append(item)
    return m


def make_fakes(c):
    g = c["client_globals_at"]

    def globals_fn(mu):
        rec(mu, ("CL_GetLocalClientGlobals", mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF))
        return g

    def simple(name, args_desc):
        def fn(mu):
            rec(mu, (name,) + tuple(args_desc(mu)))
        return fn

    def dvar(mu):
        ptr = mu.reg_read(UC_X86_REG_RCX)
        answer = c["dvars"].get(ptr, 0)
        rec(mu, ("Dvar_GetBool", ptr, answer))
        return answer

    def com_error(mu):
        m = _MACHINES[id(mu)]
        fmt = m.read_cstr(mu.reg_read(UC_X86_REG_R9))
        stack = mu.reg_read(UC_X86_REG_RSP)
        if b"%" in fmt:
            a1 = struct.unpack("<I", bytes(mu.mem_read(stack + 0x28, 4)))[0]
            a2 = struct.unpack("<I", bytes(mu.mem_read(stack + 0x30, 4)))[0]
        else:
            a1 = a2 = None
        rec(mu, ("Com_Error_", m.read_cstr(mu.reg_read(UC_X86_REG_RCX)),
                 mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF, mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF, fmt, a1, a2))

    def c00(mu):
        msg = mu.reg_read(UC_X86_REG_RCX)
        bit = struct.unpack("<I", bytes(mu.mem_read(msg + 0x28, 4)))[0]
        seq = c["c00"]
        value = seq[bit] if bit < len(seq) else seq[-1]
        mu.mem_write(msg + 0x28, struct.pack("<I", bit + 1))
        rec(mu, ("sub_142223C00", value))
        return value

    def d40(mu):
        msg = mu.reg_read(UC_X86_REG_RCX)
        bits = mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF
        bit = struct.unpack("<I", bytes(mu.mem_read(msg + 0x28, 4)))[0]
        seq = c["d40"]
        value = seq[bit] if bit < len(seq) else seq[-1]
        mu.mem_write(msg + 0x28, struct.pack("<I", bit + 1))
        rec(mu, ("sub_142224D40", bits, value))
        return value

    def faction(mu):
        out = mu.reg_read(UC_X86_REG_RDX)
        ok = c["faction_ok"]
        if ok:
            mu.mem_write(out, struct.pack("<fff", 1.5, 2.5, 3.5))
        return 1 if ok else 0

    def sscanf_fn(mu):
        m = _MACHINES[id(mu)]
        rec(mu, ("sscanf", m.read_cstr(mu.reg_read(UC_X86_REG_RCX)),
                 m.read_cstr(mu.reg_read(UC_X86_REG_RDX)),
                 mu.reg_read(UC_X86_REG_R8), mu.reg_read(UC_X86_REG_R9), arg(mu, 4)))
        return 0

    def e9f0(mu):
        rec(mu, ("sub_14223E9F0", mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF,
                 mu.reg_read(UC_X86_REG_R9) - g, arg(mu, 4) & 0xFFFFFFFF))

    def bsp_local(mu):
        rec(mu, ("sub_1414E1610",))
        return c["bspLocal"]

    def checksum_string(mu):
        rec(mu, ("sub_1423836C0", _MACHINES[id(mu)].read_cstr(mu.reg_read(UC_X86_REG_RCX))))
        return None

    def settings(mu):
        rec(mu, ("sub_14220C7F0",))
        return c["settingsOk"]

    result = {
        "CL_GetLocalClientGlobals": globals_fn,
        "sub_1413E4FE0": simple("sub_1413E4FE0", lambda mu: (mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,)),
        "sub_141406C50": simple("sub_141406C50", lambda mu: (mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,)),
        "CL_ResetSkeletonCache": simple("CL_ResetSkeletonCache",
                                        lambda mu: (mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,)),
        "sub_1414E1610": bsp_local,
        "sub_141414DC0": simple("sub_141414DC0", lambda mu: (mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,)),
        "CL_InitCGame": simple("CL_InitCGame", lambda mu: (mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,)),
        "sub_141561AB0": simple("sub_141561AB0", lambda mu: (mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF,)),
        "sub_1414151B0": simple("sub_1414151B0",
                                lambda mu: (mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF, mu.reg_read(UC_X86_REG_RDX),
                                            1 if mu.reg_read(UC_X86_REG_R8) else 0)),
        "sub_1414150E0": lambda mu: None,
        "sub_14155F6E0": simple("sub_14155F6E0", lambda mu: (mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,)),
        "sub_142223C00": c00,
        "sub_142224D40": d40,
        "sub_142224900": simple("sub_142224900", lambda mu: (mu.reg_read(UC_X86_REG_RCX),)),
        "sub_14223E9F0": e9f0,
        "sub_1423836C0": checksum_string,
        "sub_14220C7F0": settings,
        "sub_142662590": simple("sub_142662590", lambda mu: (mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,
                                                              mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF,
                                                              mu.reg_read(UC_X86_REG_R8), arg(mu, 4) & 0xFFFFFFFF)),
        "sub_1427C9D20": simple("sub_1427C9D20", lambda mu: ()),
        "BG_LoadDefaultWeaponAttachment": simple("BG_LoadDefaultWeaponAttachment", lambda mu: ()),
        "sub_1427CB570": simple("sub_1427CB570", lambda mu: (
            _MACHINES[id(mu)].read_cstr(mu.reg_read(UC_X86_REG_RCX)), mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF,
            mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF, mu.reg_read(UC_X86_REG_R9) & 0xFFFFFFFF)),
        "sub_1427CC390": simple("sub_1427CC390", lambda mu: (mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,)),
        "sub_1409BE030": simple("sub_1409BE030", lambda mu: (mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,)),
        "BG_Cache_Init": simple("BG_Cache_Init", lambda mu: (mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,)),
        "sub_140138970": simple("sub_140138970", lambda mu: (mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF,)),
        "BG_Cache_RegisterSupportedConfigStringAtIndex": simple(
            "BG_Cache_RegisterSupportedConfigStringAtIndex",
            lambda mu: (mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF, mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF,
                        mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF)),
        "BG_GetFactionColor": faction,
        "Dvar_GetBool": dvar,
        "Dvar_SetInt": simple("Dvar_SetInt", lambda mu: (mu.reg_read(UC_X86_REG_RDX) & 0xFFFFFFFF,
                                                          mu.reg_read(UC_X86_REG_R8) & 0xFFFFFFFF)),
        "sscanf": sscanf_fn,
        "R_BeginRemoteScreenUpdate": simple("R_BeginRemoteScreenUpdate", lambda mu: ()),
        "R_EndRemoteScreenUpdate": simple("R_EndRemoteScreenUpdate", lambda mu: ()),

        "Com_Error_": com_error,
    }
    result["?R_BeginRemoteScreenUpdate@@YAXXZ"] = result.pop("R_BeginRemoteScreenUpdate")
    result["?R_EndRemoteScreenUpdate@@YAXXZ"] = result.pop("R_EndRemoteScreenUpdate")
    return result


def long_(v):
    return struct.pack("<I", v & 0xFFFFFFFF)


def short_(v):
    return struct.pack("<H", v & 0xFFFF)


def default_packet(*, config_max=0, str1=b"a\0", str2=b"b\0", checksums=(1, 2, 3), expected_bsp=4,
                   checksums34=(5, 6), bitfield=7, configCheck=8, cmds=b"", serverId=1, localValue=2,
                   skip1=b"\x00", skip2=b"\x00", list=None, skip3=b"\x00", entity_reads=b"",
                   skip4=b"\x00", lua_check=9):
    p = long_(config_max) + str1 + str2 + struct.pack("<III", *checksums) + long_(expected_bsp)
    p += struct.pack("<II", *checksums34) + long_(bitfield) + long_(configCheck) + cmds + b"\x0e"
    p += long_(serverId) + long_(localValue) + skip1 + skip2
    if list is None:
        list = [(0x3FF, 0, ())]
    for ident, count, values in list:
        p += short_(ident) + bytes([count]) + b"".join(short_(v) for v in values)
    p += skip3 + entity_reads + skip4 + long_(lua_check)
    return p


def one(packet, lc=0, *, guard=0, bsp=0, bitfield=0, lua=0, ui=0, paused=0, bspLocal=4, settingsOk=1,
        mode=0, configChecksum=8, bitfieldChecksum=7, luaExpected=9, primary=0, uiConn=11, uiActive=0,
        gameLocal=0, controller=0, tableCount=0, configCalls=(), c00=(1,), d40=(0,), key=0, serverId=1,
        factionOk=0, factionReady=1, dvarMode2=0, weaponState=0, loading=0, poolAtoi=b"", poolVec=b"",
        entityState=None, runningUI=0, luaFrontend=0, modLoaded=0, session=0):
    packet = bytearray(packet)
    packet_at = HEAP + 0x1000
    conns_at = packet_at + lobbymsg.page(len(packet) + 16)
    globals_at = conns_at + lobbymsg.page(CONNECTION * (lc + 1) + 16)
    conns = bytearray(CONNECTION * (lc + 1))
    conns[0x2454F] = 1  # skip the atoi branch by default; 0 exercises it
    globals_buf = bytearray(CLIENT_GLOBALS_LEN)

    def bytes_for(va, data):
        return data

    def setup(w):
        lobbymsg.setup(w)
        w.u64(syms.va("clientConnections"), conns_at)
        w.write(syms.va("byte_158A58664"), bytes([modLoaded]))
        w.u32(syms.va("com_sessionModeState"), session)
        w.u32(syms.va("primaryLocalClient"), primary)
        w.write(syms.va("cl_gamestateGuardDvar"), struct.pack("<Q", D_GUARD))
        w.write(syms.va("cl_gamestateBspDvar"), struct.pack("<Q", D_BSP))
        w.write(syms.va("cl_gamestateBitfieldDvar"), struct.pack("<Q", D_BITFIELD))
        w.write(syms.va("cl_gamestateLuaDvar"), struct.pack("<Q", D_LUA))
        w.write(syms.va("ui_level_sv"), struct.pack("<Q", D_UI))
        w.write(syms.va("cl_paused"), struct.pack("<Q", D_PAUSED))
        w.write(syms.va("s_runningUILevel"), bytes([runningUI]))
        w.write(syms.va("s_luaInFrontend"), bytes([luaFrontend]))
        w.u32(syms.va("cl_gamestateMode"), mode)
        w.u32(syms.va("cl_gamestateConfigChecksum"), configChecksum)
        w.u32(syms.va("cl_gamestateBitfieldChecksum"), bitfieldChecksum)
        w.u32(syms.va("cl_gamestateLuaChecksumExpected"), luaExpected)
        w.u64(syms.va("cl_gamestateBufferKey"), key)
        w.write(syms.va("cl_factionColorsReady"), bytes([factionReady]))
        w.u32(syms.va("cl_defaultWeaponState"), weaponState)
        w.write(syms.va("cl_defaultWeaponLoading"), bytes([loading]))
        w.u32(syms.va("cl_stringPoolAtoiOffset"), 0x40)
        w.u32(syms.va("cl_stringPoolVecOffset"), 0x60)
        w.write(syms.va("cl_stringPool") + 0x40, poolAtoi)
        w.write(syms.va("cl_stringPool") + 0x60, poolVec)
        w.write(syms.va("cl_stringPool") + 0x80, b"x\0")
        for idx in configCalls:
            w.u32(syms.va("cl_configStringIndexTable") + 4 * idx, 0x80)
        w.write(syms.va("cl_gamestateStrings"), bytes(0))  # no-op documentation of the cleared buffer
        # clientUIActives entry
        ui_va = syms.va("clientUIActives") + lc * 0x1078
        w.write(ui_va + 8, struct.pack("<i", uiConn))
        w.write(ui_va + 0x10, struct.pack("<i", uiActive))
        w.write(ui_va + 0x1C, bytes([0x42]))
        w.write(ui_va + 0x20, struct.pack("<i", 0x1111))
        w.write(ui_va + 0x24, struct.pack("<i", 0x2222))
        w.write(ui_va + 0x28, struct.pack("<i", 0x3333))
        w.write(ui_va + 0x30, struct.pack("<Q", 0x4444555566667777))
        w.write(ui_va + 0x38, struct.pack("<Q", 0x88889999AAAA0000))
        # clientGameStates
        gs = syms.va("clientGameStates")
        w.write(gs + lc * 0x24 + 4, struct.pack("<i", lc if gameLocal == lc else -1))
        w.write(gs + lc * 0x24 + 8, struct.pack("<i", controller))
        # pointer table[-1..1] -> a scratch struct with dword +0x30 = tableCount
        ent = w.alloc(struct.pack("<Q", 0x11223344) + bytes(0x28) + struct.pack("<i", tableCount) + bytes(8))
        base = syms.va("ptr_1433614D0")
        for off in (-8, 0, 8):
            w.u64(base + off, ent)
        # entity state for the post-list loop
        state = entityState or []
        entries = b"".join(state)
        arr = w.alloc(entries if entries else b"\0")
        st = w.alloc(bytes(0x228) + struct.pack("<I", len(state)) + bytes(4) + struct.pack("<Q", arr))
        w.u64(syms.va("cl_gamestateEntryState"), st)
        w.u64(syms.va("cl_gamestateParsedInt"), 0)

    msg = struct.pack("<iiQQ8i", 0, 1, packet_at, 0, len(packet), len(packet), 0, 0, 0, 0, 0, 0)
    inp = {"args": [lc, msg, bytes(packet), bytes(conns), bytes(globals_buf)], "setup": setup,
           "packet_at": packet_at, "conns_at": conns_at, "client_globals_at": globals_at}
    inp["fakes"] = make_fakes({"client_globals_at": globals_at, "bspLocal": bspLocal,
                               "settingsOk": settingsOk, "c00": list(c00), "d40": list(d40),
                               "faction_ok": factionOk,
                               "dvars": {D_GUARD: guard, D_BSP: bsp, D_BITFIELD: bitfield, D_LUA: lua,
                                         D_UI: ui}})
    return inp


def ent_entry(ident_byte, field18):
    # 0xD0 bytes: dword +4 = 8, +8 = 2, +0x18 = field18
    b = bytearray(0xD0)
    struct.pack_into("<i", b, 4, 8)
    struct.pack_into("<i", b, 8, ident_byte)
    struct.pack_into("<i", b, 0x18, field18)
    return bytes(b)


def inputs():
    r = random.Random(94)
    out = []
    # baseline valid paths, both local clients, game state controller lookup
    for lc in (0, 1):
        out.append(one(default_packet(), lc=lc, gameLocal=lc, controller=0))
        out.append(one(default_packet(), lc=lc, gameLocal=lc, controller=1, tableCount=1))
        out.append(one(default_packet(config_max=0x7F, str1=b"hello\0", str2=b"world\0"), lc=lc))
    # early-return guard combinations
    for mod in (0, 1):
        for session in (0x80, 0x81, 0x100, 0x3C0, 0x40, 0x4000 | 0x80):
            for guard in (0, 1):
                for primary in (0, 1):
                    for uiConn in (0, 9, 10, 11):
                        out.append(one(default_packet(), lc=1, modLoaded=mod, session=session, guard=guard,
                                       primary=primary, uiConn=uiConn))
    # BSP / bitfield / Lua / configstring checksum outcomes
    for mode in (0, 2):
        for bsp in (0, 1):
            for bspLocal, expected in ((4, 4), (4, 5)):
                out.append(one(default_packet(expected_bsp=expected), mode=mode, bsp=bsp, bspLocal=bspLocal))
        for bf in (0, 1):
            for local_bf, read_bf in ((7, 7), (7, 8)):
                out.append(one(default_packet(bitfield=read_bf), mode=mode, bitfield=bf,
                               bitfieldChecksum=local_bf))
        for lua in (0, 1):
            for session in (0, 0x14000, 0x4000):
                for val in (9, 10, 0x30A5F3):
                    out.append(one(default_packet(lua_check=val), mode=mode, lua=lua, session=session,
                                   luaExpected=9))
    for cfg in (0, 0x1234):
        for check in (0, 0x1234, 0x5678):
            out.append(one(default_packet(configCheck=check), configChecksum=cfg, session=0))
    # header checksum XOR from pointer table
    for tableCount in (0, 1, 0x7FFFFFFF):
        out.append(one(default_packet(checksums34=(5, 6)), tableCount=tableCount))
    # commands 0x02, 0x03, 0x04, unknown commands, truncation
    out.append(one(default_packet(cmds=b"\x02"), poolVec=b"1 2 3\0"))
    out.append(one(default_packet(cmds=b"\x03" + long_(0x3FFF))))
    out.append(one(default_packet(cmds=b"\x03" + long_(0x4000))))
    out.append(one(default_packet(cmds=b"\x03" + long_(0xFFFFFFFF))))
    for c00, d40 in (((1,), (0,)), ((0, 1), (0,)), ((0, 0), (4,)), ((0, 0), (0x400,)),
                     ((0, 0), (0x3FF,)), ((0, 0), (0x400,))):
        out.append(one(default_packet(cmds=b"\x04"), c00=c00, d40=d40, tableCount=0))
    for cmd in (b"\x00", b"\x05", b"\xff"):
        out.append(one(default_packet(cmds=cmd)))
    # truncated at many offsets in a valid packet
    base = default_packet(cmds=b"\x02", list=[(0x12, 1, (0x34,)), (0x3FF, 0, ())])
    for cut in (0, 1, 4, 8, 40, 60, len(base) - 20, len(base) - 8, len(base) - 4, len(base) - 1):
        out.append(one(base[:cut]))
    # item list: counts 0, 1, 3, 64, 65, 80; ids; entries beyond 32
    for count in (0, 1, 3, 0x3F, 0x40, 0x41, 0x50, 0xFF):
        vals = tuple((i * 7 + 1) & 0xFFFF for i in range(count))
        out.append(one(default_packet(list=[(0x1234, count, vals), (0x3FF, 0, ())])))
    for entries in (1, 2, 5, 0x20, 0x21, 0x24, 0x30):
        lst = [(0x100 + i, 0, ()) for i in range(entries)] + [(0x3FF, 0, ())]
        out.append(one(default_packet(list=lst), lc=r.choice([0, 1])))
    # entity-state loop combinations
    states = [[ent_entry(2, 2)], [ent_entry(2, 0)], [ent_entry(0, 2)], [ent_entry(2, 2), ent_entry(2, 1)],
              [ent_entry(0, 0), ent_entry(2, 2)]]
    for st in states:
        out.append(one(default_packet(entity_reads=long_(0x1111) * 21), entityState=st))
    # settings, key, clientUIActive branch, default weapon, pool/atoi, configstring registration, faction
    out.append(one(default_packet(), settingsOk=0))
    out.append(one(default_packet(), key=1))
    for active in (0, 1):
        for weaponState in (0, 1, 2, 3):
            out.append(one(default_packet(), uiActive=active, weaponState=weaponState, mode=r.choice([0, 2]),
                           session=r.choice([0, 3, 0x4000]), luaFrontend=r.choice([0, 1]),
                           loading=r.choice([0, 1])))
    out.append(one(default_packet(), uiActive=1, weaponState=2, mode=2, session=0, luaFrontend=0, loading=1))
    out.append(one(default_packet(), uiActive=1, weaponState=1, mode=0, session=3, luaFrontend=0, loading=1))
    out.append(one(default_packet(), configCalls=(0x1AF, 0x1B0, 0xCA9)))
    out.append(one(default_packet(), configCalls=(0xCA8, 0xCA9)))
    for ui in (0, 1):
        for running in (0, 1):
            for ready in (0, 1):
                for ok in (0, 1):
                    out.append(one(default_packet(), ui=ui, runningUI=running, factionReady=ready, factionOk=ok))
    return out


CASES = [{"symbol": SYM, "ret": "void", "inputs": inputs()}]
