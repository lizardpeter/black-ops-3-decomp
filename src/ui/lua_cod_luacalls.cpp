// UI Lua calls (the LuaCall_* functions the menus call into C). Source path unknown; names are the community clients'
// (records/names.tsv).

#include <stdio.h>

#include "_external/hks/hks.h"
#include "gfx_d3d/r_init.h"
#include "qcommon/common.h"
#include "universal/dvar.h"
#include "universal/hardware_profile_inline.h"

// 1420E7490  ui/lua_cod_luacalls.cpp
// GetAvailableRefreshRates(width, height, monitor): a table {"144.000", "120.000", ...} of the refresh rates of the
// monitor's display modes at width x height, highest first. Only the first 128 modes of the monitor's list (sorted
// by size, smallest first) are looked at (B0013): on a monitor with more modes, the large resolutions list nothing,
// and the settings menu offers no refresh rate for them. The menu stores the chosen string in r_refreshRate.
int Lua_CoD_LuaCall_GetAvailableRefreshRates(lua_State *luaVM)
{
	int width = hks_obj_tonumber(luaVM, 1);
	int height = hks_obj_tonumber(luaVM, 2);
	unsigned int monitor = hks_obj_tonumber(luaVM, 3) - 1;
	int count = 0;
	char buffer[4096];
	const char *rateNames[128];
	if (monitor < DX_MAX_MONITORS)
	{
		char *out = buffer;
		int last = (int)dx_modeCount[(int)monitor] > 128 ? 128 : (int)dx_modeCount[(int)monitor];
		for (long long i = last - 1; i >= 0; i--)
		{
			const DXGI_MODE_DESC *mode = &dx_modes[(int)monitor][i];
			if ((int)mode->Width != width || (int)mode->Height != height)
				continue;
			rateNames[count] = out;
			int len = sprintf(out, "%.3f",
			                  (double)((float)mode->RefreshRate.Numerator / (float)mode->RefreshRate.Denominator));
			count++;
			out += len + 1;
		}
	}
	HksObject table = {};
	table.t = TTABLE;
	table.v.ptr = lua_createtable(luaVM, 0, 0);
	*luaVM->top = table;
	luaVM->top++;
	for (long long i = 0; i < count; i++)
	{
		lua_pushnumber(luaVM, (float)(int)(i + 1));
		lua_pushstring(luaVM, rateNames[i]);
		lua_settable(luaVM, -3);
	}
	return 1;
}

// 142104A20  ui/lua_cod_luacalls.cpp
// Mods_SetMod(name): when name is not the mod loaded now (byte_158A58664), sets fs_game to it; Com_Frame then loads
// it with UGC_LoadModByPublisherId (1421F00B0), which adopts a name that isn't installed as it is, and the mod paths
// are built from it (B0093). Returns no values.
int Lua_CoD_LuaCall_Mods_SetMod(lua_State *luaVM)
{
	const char *name = sub_14013D590(luaVM, 1);
	if (name == nullptr)
		return 0;
	for (int i = 0;; ++i) {
		if (byte_158A58664[i] != name[i])
			break;
		if (byte_158A58664[i] == '\0')
			return 0;
	}
	const dvar_t *dvar = fs_game;
	if (dvar != nullptr && *(const int *)((const char *)dvar + 0x1C) == 0xF)
		dvar = Dvar_GetSessionModeSpecificDvarInternal(dvar, (int)(com_sessionModeState << 28) >> 28);
	Dvar_SetStringFromSource(dvar, name, 0);
	return 0;
}

// 1420E6D90  ui/lua_cod_luacalls.cpp
// GetHardwareProfileValueAsString(dvarName): the setting's stored string in the hardware profile (players/config.ini,
// universal/hardware_profile.h), or nil when the profile isn't loaded or the dvar isn't one of its 58 settings.
int Lua_CoD_LuaCall_GetHardwareProfileValueAsString(lua_State *luaVM)
{
	const char *dvarName = sub_14013D590(luaVM, 1);
	if (s_hardwareProfile.loaded)
	{
		unsigned int hash = Dvar_GenerateHash(dvarName);
		for (int i = 0; i < HARDWARE_PROFILE_SETTING_COUNT; i++)
		{
			if (hash == s_hardwareProfileSettings[i].dvarHash)
			{
				lua_pushstring(luaVM, s_hardwareProfile.values[i]);
				return 1;
			}
		}
	}
	lua_pushnil(luaVM);
	return 1;
}

// 1420E6E30  ui/lua_cod_luacalls.cpp
// SetHardwareProfileValue(dvarName, value): stores value (up to 63 characters; nil stores "") as the setting's string
// and marks the profile changed, so SaveHardwareProfile writes it. Nothing happens when the profile isn't loaded or the
// dvar isn't one of its settings. Returns no values.
int Lua_CoD_LuaCall_SetHardwareProfileValue(lua_State *luaVM)
{
	const char *dvarName = sub_14013D590(luaVM, 1);
	const char *value = sub_14013D590(luaVM, 2);
	if (!s_hardwareProfile.loaded)
		return 0;
	unsigned int hash = Dvar_GenerateHash(dvarName);
	int i = 0;
	while (hash != s_hardwareProfileSettings[i].dvarHash)
	{
		if (++i >= HARDWARE_PROFILE_SETTING_COUNT)
			return 0;
	}
	// I_strncpyz(s_hardwareProfile.values[i], value, HARDWARE_PROFILE_VALUE_SIZE), inlined
	char *out = s_hardwareProfile.values[i];
	if (!value)
		out[0] = 0;
	else
	{
		int n = 0;
		while ((out[n] = value[n]) != 0)
		{
			if (++n == HARDWARE_PROFILE_VALUE_SIZE)
			{
				out[HARDWARE_PROFILE_VALUE_SIZE - 1] = 0;
				break;
			}
		}
	}
	s_hardwareProfile.changed = true;
	return 0;
}

// 1420E6F00  ui/lua_cod_luacalls.cpp
// SaveHardwareProfile(): writes config.ini if the profile changed. Returns no values.
int Lua_CoD_LuaCall_SaveHardwareProfile(lua_State *luaVM)
{
	(void)luaVM;
	if (s_hardwareProfile.changed)
	{
		HardwareProfile_Write(&s_hardwareProfile);
		s_hardwareProfile.changed = false;
	}
	return 0;
}

// 1420E6F30  ui/lua_cod_luacalls.cpp
// ApplyHardwareProfileSettings(): applies the stored values to the dvars. Returns no values.
int Lua_CoD_LuaCall_ApplyHardwareProfileSettings(lua_State *luaVM)
{
	(void)luaVM;
	HardwareProfile_Apply();
	return 0;
}

// 1420E6F40  ui/lua_cod_luacalls.cpp
// ResetHardwareProfileSettings(): "Reset To Default" of the graphics options. Returns no values.
int Lua_CoD_LuaCall_ResetHardwareProfileSettings(lua_State *luaVM)
{
	(void)luaVM;
	hardware_profile::ResetGameSettings();
	HardwareProfile_SyncWithDvars(false);
	return 0;
}

// 1420E7020  ui/lua_cod_luacalls.cpp
// SyncHardwareProfileWithDvars(): stores the dvars' current values. Returns no values.
int Lua_CoD_LuaCall_SyncHardwareProfileWithDvars(lua_State *luaVM)
{
	(void)luaVM;
	HardwareProfile_SyncWithDvars(false);
	return 0;
}
