// P0090: the enhanced build's own settings in the game's graphics options (docs/menus.md).
//
// The options pages are Lua: a page's list is a data source, made by DataSourceHelpers.ListSetup(name, listFunction, ...)
// when its script loads, and the list function returns a table of items each time the page opens. The enhanced build
// replaces ListSetup with a C function that, for the pages in kItems only, hands the game's ListSetup a list function of ours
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
struct OptionChoice
{
	float value;
	const char *label;        // null after the last
};

struct OptionItem
{
	const char *page;         // the name the page's list is made with
	const char *after;        // the setting of the game's item it goes below; null for the end of the list
	const char *setting;      // its own setting: the dvar's name, as hardware-profile settings are named
	const char *label;        // plain text: the game shows a name it has no translation for as it is
	const char *description;
	const char *widgetType;
	const char *properties;   // the field of CoD.PCUtil with what the widget does
	float lowValue;
	float highValue;
	bool takesSpacer;         // in place of the page's last empty row: a page shows 14 rows, and those past them never
	const char *dataSource;   // a dropdown's: the name its choices get among the game's data sources
	const char *dataSourcePath;  // and the UI model they are kept in, as the game's own are named
	const OptionChoice *choices;
};

const OptionChoice kLateLatchChoices[] = {{0.0f, "Off"}, {1.0f, "CPU"}, {2.0f, "GPU (Vulkan)"}, {}};

const char kVideoPage[] = "PC.OptionGraphicsVideo";
const char kAdvancedPage[] = "PC.OptionGraphicsAdvanced";
const OptionItem kItems[] = {
	{kVideoPage, "cg_fov_default", "cg_fovUserScale", "Field of View Scale",
	 "Multiplies the field of view, when aiming down the sights too.", "slider", "OptionsGenericSliderProperties", 0.2f,
	 2.0f},
	{kVideoPage, "r_vsync", "r_lateLatch", "Late Latch",
	 "Turns the view with newer mouse input, for lower input latency. CPU: as the frame starts to be prepared. GPU: once more as "
	 "the GPU starts to draw it, which is the lowest. With Direct3D 11, GPU works as CPU.", "dropdown",
	 "OptionsGenericDropdownProperties", 0.0f, 0.0f, false, "EnhancedLateLatch", "PC.EnhancedLateLatch", kLateLatchChoices},
	{kAdvancedPage, nullptr, "r_vulkan", "Vulkan Renderer",
	 "Draws with Vulkan instead of Direct3D 11. Takes effect the next time the game starts. If Vulkan can't be started, "
	 "Direct3D 11 is used.", "checkbox", "OptionsGenericCheckboxProperties", 0.0f, 1.0f},
	{kAdvancedPage, nullptr, "r_lowLatency", "Low Latency Mode",
	 "Starts each frame just in time for the GPU, so that it is drawn with newer input: NVIDIA Reflex or AMD Anti-Lag 2 where "
	 "the GPU has it. Needs the Vulkan renderer.", "checkbox", "OptionsGenericCheckboxProperties", 0.0f, 1.0f, true},
};
const int kItemCount = sizeof(kItems) / sizeof(kItems[0]);

bool Equal(const char *a, const char *b)
{
	if (!a)
		return false;
	while (*a && *a == *b)
		a++, b++;
	return *a == *b;
}

// The page of ours with this name, or null
const char *OurPage(const char *name)
{
	for (const OptionItem &item : kItems)
		if (Equal(name, item.page))
			return item.page;
	return nullptr;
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

// The position of the last item with this in a field of its models in the list at index 1, or 0. The stack is left as it was.
float FindItem(lua_State *s, const char *setting, const char *field = "profileVarName")
{
	const int top = lua_gettop(s);
	float position = 0.0f;
	lua_pushnil(s);
	while (lua_next(s, 1))
	{
		if (lua_type(s, -2) == TNUMBER && lua_type(s, -1) == TTABLE)
		{
			lua_getfield(s, -1, "models");
			if (lua_type(s, -1) == TTABLE)
			{
				lua_getfield(s, -1, field);
				if (Equal(StringAt(s, -1), setting) && s->base[top].v.number > position)
					position = s->base[top].v.number;
			}
		}
		lua_pop(s, lua_gettop(s) - top - 1);  // the key stays for lua_next
	}
	lua_pop(s, lua_gettop(s) - top);
	return position;
}

// A dropdown's choices as a list, as the game's own: {models = {value = , valueDisplay = }} each. Upvalue 1: number of the item
int Choices(lua_State *s)
{
	lua_pushupvalue(s, 1);
	const OptionItem *item = &kItems[(int)s->top[-1].v.number];
	lua_pop(s, 1);
	lua_newtable(s);
	const int list = lua_gettop(s);
	for (const OptionChoice *choice = item->choices; choice->label; choice++)
	{
		lua_getfield(s, LUA_GLOBALSINDEX, "table");
		lua_getfield(s, -1, "insert");
		lua_pushvalue(s, list);
		lua_newtable(s);
		lua_newtable(s);
		SetNumber(s, "value", choice->value);
		SetString(s, "valueDisplay", choice->label);
		lua_setfield(s, -2, "models");
		hksi_lua_call(s, 2, 0, nullptr);
		lua_pop(s, lua_gettop(s) - list);
	}
	return 1;
}

// Makes the data source of a dropdown's choices, once: DataSources[name] = DataSourceHelpers.ListSetup(path, Choices, true)
void MakeDataSource(lua_State *s, const OptionItem *item)
{
	const int top = lua_gettop(s);
	lua_getfield(s, LUA_GLOBALSINDEX, "DataSources");
	lua_getfield(s, -1, item->dataSource);
	if (lua_type(s, -1) == TNIL)
	{
		lua_getfield(s, LUA_GLOBALSINDEX, "DataSourceHelpers");
		lua_getfield(s, -1, "ListSetup");
		lua_pushstring(s, item->dataSourcePath);
		lua_pushnumber(s, (float)(item - kItems));
		hks_pushnamedcclosure(s, Choices, 1, "Enhanced_Choices", 0);
		lua_pushboolean(s, 1);
		hksi_lua_call(s, 3, 1, nullptr);
		lua_setfield(s, top + 1, item->dataSource);
	}
	lua_pop(s, lua_gettop(s) - top);
}

// (list, number of the item): inserts one item. The item is whole before the list is touched.
int InsertItem(lua_State *s)
{
	const OptionItem *item = &kItems[(int)s->base[1].v.number];
	if (FindItem(s, item->setting))
		return 0;
	if (item->choices)
		MakeDataSource(s, item);
	const float after = item->after ? FindItem(s, item->after) : 0.0f;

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
	if (item->choices)
	{
		SetString(s, "datasource", item->dataSource);
	}
	else
	{
		SetNumber(s, "lowValue", item->lowValue);
		SetNumber(s, "highValue", item->highValue);
	}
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

	const float spacer = item->takesSpacer ? FindItem(s, "spacer", "widgetType") : 0.0f;
	if (spacer)
	{
		lua_getfield(s, LUA_GLOBALSINDEX, "table");
		lua_getfield(s, -1, "remove");
		lua_pushvalue(s, 1);
		lua_pushnumber(s, spacer);
		hksi_lua_call(s, 2, 0, nullptr);
	}
	return 0;
}

// A page's list function: the page's own (upvalue 1) with the same arguments, then our items for it (its name: upvalue 2)
int PageOptions(lua_State *s)
{
	const int nargs = lua_gettop(s);
	lua_pushupvalue(s, 2);
	const char *page = OurPage(StringAt(s, -1));
	lua_pop(s, 1);
	lua_pushupvalue(s, 1);
	for (int i = 1; i <= nargs; i++)
		lua_pushvalue(s, i);
	hksi_lua_call(s, nargs, LUA_MULTRET, nullptr);
	const int nresults = lua_gettop(s) - nargs;
	if (nresults > 0 && lua_type(s, nargs + 1) == TTABLE)
	{
		for (int i = 0; i < kItemCount; i++)
		{
			if (kItems[i].page != page)
				continue;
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
	const bool ours = OurPage(StringAt(s, 1)) && IsFunctionAt(s, 2);
	lua_pushupvalue(s, 1);
	for (int i = 1; i <= nargs; i++)
	{
		lua_pushvalue(s, i);
		if (ours && i == 2)
			{
			lua_pushvalue(s, 1);
			hks_pushnamedcclosure(s, PageOptions, 2, "Enhanced_PageOptions", 0);
		}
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
