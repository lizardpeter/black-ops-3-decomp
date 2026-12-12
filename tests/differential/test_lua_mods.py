"""Hand-written cases for ui/lua_cod_luacalls.cpp: Lua_CoD_LuaCall_Mods_SetMod.

The Lua argument getter (sub_14013D590) is faked to return a scratch string (or null); the loaded mod's name
(byte_158A58664), fs_game (null, a plain string dvar, or a session-mode dvar of type 0xF) and the session mode are
set per input. Dvar_GetSessionModeSpecificDvarInternal (returns a fixed variant) and Dvar_SetStringFromSource are
faked and observed with their arguments, so a case shows which dvar is set to what.

Names: the loaded one, others, prefixes and extensions of it, empty, 31/32/40 characters, and names with "..",
separators and drive letters (passed on unchanged by the original: B0093).

Mutation check: see the commit adding this file.
"""
import struct

SYM = "?Lua_CoD_LuaCall_Mods_SetMod@@YAHPEAUlua_State@@@Z"
FS_GAME, LOADED, MODE = 0x1491000E8, 0x158A58664, 0x158AE65C4
NAME_AT, DVAR_AT, VARIANT_AT = 0x5E0000, 0x5E1000, 0x5E2000

FAKES = {"Dvar_GetSessionModeSpecificDvarInternal": lambda mu: VARIANT_AT,
         "Dvar_SetStringFromSource": lambda mu: None}
OBSERVE = {"sub_14013D590": "qi", "Dvar_GetSessionModeSpecificDvarInternal": "qi",
           "Dvar_SetStringFromSource": "qsi"}

NAMES = [b"", b"zm_mod", b"zm_mod2", b"zm_mo", b"ZM_MOD", b"my mod", b"1234567890", b"x" * 31, b"y" * 32, b"z" * 40,
         b"..", b".", b"../../x", b"..\\..\\Users\\Public\\x", b"C:\\x", b"mods/evil", b"evil.", b" evil", b"a:b",
         b"\x01ctl", b"\xffhigh"]


def make_setup(name, loaded, dvar_type, mode):
    def setup(w):
        if name is not None:
            w.write(NAME_AT, name + b"\0")
        w.write(LOADED, loaded + b"\0")
        if dvar_type is None:
            w.u64(FS_GAME, 0)
        else:
            w.u64(FS_GAME, DVAR_AT)
            w.u32(DVAR_AT + 0x1C, dvar_type)
        w.u32(MODE, mode)
    return setup


def getter(name):
    return (lambda mu: NAME_AT) if name is not None else (lambda mu: 0)


def one(name, loaded=b"zm_mod", dvar_type=7, mode=1):
    return {"args": [bytes(0x60)], "setup": make_setup(name, loaded, dvar_type, mode),
            "fakes": {"sub_14013D590": getter(name)}, "name": name}


def inputs():
    out = [one(n) for n in NAMES]
    out += [one(n, loaded=b"") for n in (b"", b"zm_mod", b"../x")]
    out += [one(b"zm_other", dvar_type=t, mode=m) for t in (None, 7, 0xF) for m in (0, 1, 2, 0xF)]
    out.append(one(None))
    out.append(one(b"zm_mod", dvar_type=0xF))
    return out


CASES = [{"symbol": SYM, "ret": "int", "inputs": inputs(), "fakes": FAKES, "observe": OBSERVE}]
