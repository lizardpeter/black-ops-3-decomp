// P0090: the enhanced build's own settings in the game's graphics options (docs/menus.md).
//
// The options pages are Lua: a page's list is a data source, made by DataSourceHelpers.ListSetup(name, listFunction, ...)
// when its script loads, and the list function returns a table of items each time the page opens. The enhanced build
// replaces ListSetup with a C function that, for the video page only, hands the game's ListSetup a list function of ours
// instead of the page's. Ours calls the page's and adds items to the table it returns, so the game's items, their order
// and what they do stay the game's, whatever version of the script is loaded.
//
// It is written with Havok Script's C API because this VM takes no source text: UI_Init makes it in the secure
// bytecode mode, where the loader refuses anything but the game's precompiled bytecode.
//
// The settings are saved in config.ini with the game's (P0060), so an item only has to name the setting: the page
// reads, writes, applies and saves it as its own. Everything we add runs in protected calls: if a script isn't
// as expected, the page shows the game's list.
#include "ui/enhanced_options.h"

#include "_external/hks/hks.h"
#include "universal/sys_critsect.h"

namespace
{
struct OptionItem
{
	const char *after;        // the setting of the game's item it goes below
	const char *setting;      // its own setting: the dvar's name, as hardware-profile settings are named
	const char *label;        // plain text: the game shows a name it has no translation for as it is
	const char *description;
	const char *widgetType;
	const char *properties;   // the field of CoD.PCUtil with what the widget does
	float lowValue;
	float highValue;
};

const char kVideoPage[] = "PC.OptionGraphicsVideo";
const OptionItem kVideoItems[] = {
	{"cg_fov_default", "cg_fovUserScale", "Field of View Scale",
	 "Multiplies the field of view, when aiming down the sights too.", "slider", "OptionsGenericSliderProperties", 0.2f,
	 2.0f},
	{"r_vsync", "r_lateLatch", "Late Latch",
	 "Turns the view with the mouse input read just before each frame is drawn, for lower input latency.", "checkbox",
	 "OptionsGenericCheckboxProperties", 0.0f, 1.0f},
};

bool Equal(const char *a, const char *b)
{
	if (!a)
		return false;
	while (*a && *a == *b)
		a++, b++;
	return *a == *b;
}

// The string at a stack index, or null for any other type (a number is not turned into a string in place)
const char *StringAt(lua_State *s, int index)
{
	return lua_type(s, index) == TSTRING ? sub_14013D590(s, index) : nullptr;
}

bool IsFunctionAt(lua_State *s, int index)
{
	const int type = lua_type(s, index);
	return type == TIFUNCTION || type == TCFUNCTION;
}

void SetString(lua_State *s, const char *key, const char *value)
{
	lua_pushstring(s, value);
	lua_setfield(s, -2, key);
}

void SetNumber(lua_State *s, const char *key, float value)
{
	lua_pushnumber(s, value);
	lua_setfield(s, -2, key);
}

// The position of the item with this setting in the list at index 1, or 0. The stack is left as it was.
float FindItem(lua_State *s, const char *setting)
{
	const int top = lua_gettop(s);
	float position = 0.0f;
	lua_pushnil(s);
	while (!position && lua_next(s, 1))
	{
		if (lua_type(s, -2) == TNUMBER && lua_type(s, -1) == TTABLE)
		{
			lua_getfield(s, -1, "models");
			if (lua_type(s, -1) == TTABLE)
			{
				lua_getfield(s, -1, "profileVarName");
				if (Equal(StringAt(s, -1), setting))
					position = s->base[top].v.number;
			}
		}
		lua_pop(s, lua_gettop(s) - top - 1);  // the key stays for lua_next
	}
	lua_pop(s, lua_gettop(s) - top);
	return position;
}

// (list, number of the item): inserts one item. The item is whole before the list is touched.
int InsertItem(lua_State *s)
{
	const OptionItem *item = &kVideoItems[(int)s->base[1].v.number];
	if (FindItem(s, item->setting))
		return 0;
	const float after = FindItem(s, item->after);

	lua_getfield(s, LUA_GLOBALSINDEX, "table");
	lua_getfield(s, -1, "insert");
	lua_pushvalue(s, 1);
	if (after)
		lua_pushnumber(s, after + 1.0f);  // else at the end of the list

	lua_newtable(s);
	lua_newtable(s);
	SetString(s, "label", item->label);
	SetString(s, "description", item->description);
	SetString(s, "profileVarName", item->setting);
	SetString(s, "widgetType", item->widgetType);
	SetNumber(s, "lowValue", item->lowValue);
	SetNumber(s, "highValue", item->highValue);
	lua_setfield(s, -2, "models");

	lua_getfield(s, LUA_GLOBALSINDEX, "CoD");
	lua_getfield(s, -1, "PCUtil");
	lua_getfield(s, -1, item->properties);
	const HksObject properties = s->top[-1];
	lua_pop(s, 3);
	*s->top++ = properties;
	if (lua_type(s, -1) != TTABLE)
		return 0;  // a widget without its properties would show and do nothing
	lua_setfield(s, -2, "properties");

	hksi_lua_call(s, after ? 3 : 2, 0, nullptr);
	return 0;
}

// The video page's list function: the page's own (upvalue 1) with the same arguments, then our items
int VideoOptions(lua_State *s)
{
	const int nargs = lua_gettop(s);
	lua_pushupvalue(s, 1);
	for (int i = 1; i <= nargs; i++)
		lua_pushvalue(s, i);
	hksi_lua_call(s, nargs, LUA_MULTRET, nullptr);
	const int nresults = lua_gettop(s) - nargs;
	if (nresults > 0 && lua_type(s, nargs + 1) == TTABLE)
	{
		for (int i = 0; i < (int)(sizeof(kVideoItems) / sizeof(kVideoItems[0])); i++)
		{
			hks_pushnamedcclosure(s, InsertItem, 0, "Enhanced_InsertItem", 0);
			lua_pushvalue(s, nargs + 1);
			lua_pushnumber(s, (float)i);
			if (hksi_lua_pcall(s, 2, 0, 0))
				lua_pop(s, 1);  // the message: the list is as it was without this item
		}
	}
	return nresults;
}

// DataSourceHelpers.ListSetup(name, listFunction, ...): the game's (upvalue 1), with our list function for our page
int ListSetup(lua_State *s)
{
	const int nargs = lua_gettop(s);
	const bool ours = Equal(StringAt(s, 1), kVideoPage) && IsFunctionAt(s, 2);
	lua_pushupvalue(s, 1);
	for (int i = 1; i <= nargs; i++)
	{
		lua_pushvalue(s, i);
		if (ours && i == 2)
			hks_pushnamedcclosure(s, VideoOptions, 1, "Enhanced_VideoOptions", 0);
	}
	hksi_lua_call(s, nargs, LUA_MULTRET, nullptr);
	return lua_gettop(s) - nargs;
}

int Install(lua_State *s)
{
	lua_getfield(s, LUA_GLOBALSINDEX, "DataSourceHelpers");
	if (lua_type(s, -1) != TTABLE)
		return 0;
	lua_getfield(s, -1, "ListSetup");
	if (!IsFunctionAt(s, -1))
		return 0;
	hks_pushnamedcclosure(s, ListSetup, 1, "Enhanced_ListSetup", 0);
	lua_setfield(s, -2, "ListSetup");
	return 0;
}
}  // namespace

void UI_InstallEnhancedOptions(lua_State *s)
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, s->info ? s->info->critSect : CRITSECT_LUI_VM, SCOPED_CRITSECT_NORMAL);
	hks_pushnamedcclosure(s, Install, 0, "Enhanced_Install", 0);
	if (hksi_lua_pcall(s, 0, 0, 0))
		lua_pop(s, 1);
	ScopedCriticalSection_Destruct(&lock);
}
