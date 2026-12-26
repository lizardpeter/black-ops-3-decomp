// Havok Script (hks), BO3's Lua: the part of its C API reconstructed code uses so far. Layouts from use in the Store
// build (Lua_CoD_LuaCall_GetAvailableRefreshRates and the hks routines it calls), not from hks headers.
#pragma once

#include <string.h>  // size_t

enum HksObjectType
{
	TNIL = 0,
	TBOOLEAN = 1,
	TNUMBER = 3,
	TSTRING = 4,
	TTABLE = 5,
	TIFUNCTION = 9,   // a script function
	TCFUNCTION = 10,  // a C function
};

struct HksObject
{
	unsigned int t;      // HksObjectType in the low 4 bits
	unsigned int pad;
	union
	{
		float number;
		int boolean;
		void *ptr;
	} v;
};
static_assert(sizeof(HksObject) == 0x10, "HksObject");

// What a VM belongs to (s->shared +0xA0): its critical section is entered around every use from outside the VM.
struct LuaVMInfo
{
	int index;
	int critSect;
};

struct lua_State
{
	char unknown00[0x48];
	HksObject *top;
	HksObject *base;
	char unknown58[0x48];
	const LuaVMInfo *info;  // null in a VM without one, whose critical section is CRITSECT_LUI_VM
};
static_assert(__builtin_offsetof(lua_State, info) == 0xA0, "lua_State::info");

typedef int (*lua_CFunction)(lua_State *s);

enum
{
	LUA_GLOBALSINDEX = -10002,  // the table of globals as a stack index, as in Lua 5.1 (lua_getfield, 141E196B0)
	LUA_MULTRET = -1,
};

// 1414E3C40: the value at a stack index truncated to int (numbers; strings converted; anything else 0). The Steam
// build's name for it (records/names.tsv) is kept, with the index-based prototype the Store build shows.
int hks_obj_tonumber(lua_State *s, int index);
void *lua_createtable(lua_State *s, int narr, int nrec);
void hksi_lua_pushlstring(lua_State *s, const char *str, size_t len);
void lua_settable(lua_State *s, int index);
// 141E196B0: pushes t[k], t at a stack index (metamethods run)
void lua_getfield(lua_State *s, int index, const char *k);
// 1414E3EB0: t[k] = the value on top, which it pops (metamethods run)
void lua_setfield(lua_State *s, int index, const char *k);
// 1414F1610: replaces the key on top with the table's next key and value; 0 and nothing pushed at the end
int lua_next(lua_State *s, int index);
// 141E553A0: pushes a C function with the top n values, which it pops, as its upvalues; the name is for tracebacks
void hks_pushnamedcclosure(lua_State *s, lua_CFunction fn, int n, const char *name, int treatArgsAsInstance);
// 141E54C00, 141E54EF0. hksi_lua_call's pc is where the VM returns to when it is the caller: null from C.
void hksi_lua_call(lua_State *s, long long nargs, int nresults, const void *pc);
int hksi_lua_pcall(lua_State *s, int nargs, int nresults, int errfunc);
// 14013D590: the string at a stack index, or null (Lua_CoD_LuaCall_Mods_SetMod, Mods_SubscribeUGC take their argument
// with it)
const char *sub_14013D590(lua_State *s, int index);

// hks pushes inline: the Store build has these expanded at every call site.
inline void lua_pushnumber(lua_State *s, float n)
{
	HksObject *top = s->top;
	top->t = TNUMBER;
	top->v.number = n;
	s->top = top + 1;
}

inline int lua_gettop(lua_State *s)
{
	return (int)(s->top - s->base);
}

inline void lua_pop(lua_State *s, int n)
{
	s->top -= n;
}

// The type of the value at an index from the base (1 is the first) or from the top (-1 is the last)
inline int lua_type(lua_State *s, int index)
{
	const HksObject *o = index > 0 ? s->base + index - 1 : s->top + index;
	return o >= s->top || o < s->base ? TNIL : (int)(o->t & 0xF);
}

inline void lua_pushvalue(lua_State *s, int index)
{
	HksObject *top = s->top;
	*top = index > 0 ? s->base[index - 1] : top[index];
	s->top = top + 1;
}

// The i-th upvalue (1 is the first) of the C function that is running
inline void lua_pushupvalue(lua_State *s, int i)
{
	const HksObject *upvalues = (const HksObject *)((const char *)s->base[-1].v.ptr + 0x30);
	HksObject *top = s->top;
	*top = upvalues[i - 1];
	s->top = top + 1;
}

inline void lua_newtable(lua_State *s)
{
	void *table = lua_createtable(s, 0, 0);
	HksObject *top = s->top;
	top->t = TTABLE;
	top->v.ptr = table;
	s->top = top + 1;
}

inline void lua_pushnil(lua_State *s)
{
	HksObject *top = s->top;
	top->t = TNIL;
	s->top = top + 1;
}

inline void lua_pushboolean(lua_State *s, int b)
{
	HksObject *top = s->top;
	top->t = TBOOLEAN;
	top->v.boolean = b;
	s->top = top + 1;
}

inline void lua_pushstring(lua_State *s, const char *str)
{
	if (!str)
	{
		lua_pushnil(s);
		return;
	}
	size_t len = 0;
	while (str[len])
		len++;
	hksi_lua_pushlstring(s, str, len);
}
