// P0010: the settings menu lists the refresh rates of every display mode, not only of the first 128 (B0013).
//
// The original looks at the first 128 entries of the monitor's mode list. That list is sorted smallest size first and
// a modern monitor easily has more than 128 modes (DXGI_ENUM_MODES_SCALING lists every size at every rate), so the
// largest resolutions, usually the native one, get an empty list and the menu offers no refresh rate for them. The
// enhanced build scans the whole list, highest rate first as before, and still returns at most 128 rates (the
// table the original builds has room for that many). Lists of up to 128 modes give exactly the original's table.
// docs/refresh-rate.md.

#include <stdio.h>

#include "_external/hks/hks.h"
#include "gfx_d3d/r_init.h"
#include "qcommon/common.h"
#include "universal/dvar.h"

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
		for (long long i = (long long)dx_modeCount[monitor] - 1; i >= 0 && count < 128; i--)
		{
			const DXGI_MODE_DESC *mode = &dx_modes[monitor][i];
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

// A mod or usermap name as it may appear in a path: empty (no mod), or one folder name of printable characters with
// none that Windows forbids in a name (so no separator and no drive), not starting or ending with a dot or a space
// (so not "." or "..", and nothing Windows would trim into another name).
static bool UGC_IsFolderName(const char *name)
{
	if (name[0] == '\0')
		return true;
	int n = 0;
	for (; name[n] != '\0'; ++n) {
		unsigned char c = (unsigned char)name[n];
		if (c < 0x20 || c > 0x7E)
			return false;
		switch (c) {
		case '/': case '\\': case ':': case '*': case '?': case '"': case '<': case '>': case '|':
			return false;
		}
	}
	char first = name[0], last = name[n - 1];
	return first != '.' && first != ' ' && last != '.' && last != ' ';
}

// 142104A20  ui/lua_cod_luacalls.cpp
// P0047 (B0093): a name that isn't a folder name (UGC_IsFolderName) is refused and the loaded mod is kept. The
// original sets fs_game to whatever it is given; a mod that isn't installed is then loaded under that name, and
// its paths (<base>/mods/<name>/...) are built from it, so a name with "..", a separator or a drive reaches any
// folder. The lobby scripts call this with the host's ugcName. Every other name is handled as the original does.
int Lua_CoD_LuaCall_Mods_SetMod(lua_State *luaVM)
{
	const char *name = sub_14013D590(luaVM, 1);
	if (name == nullptr)
		return 0;
	if (!UGC_IsFolderName(name))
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
