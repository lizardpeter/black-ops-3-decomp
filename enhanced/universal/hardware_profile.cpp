// P0060: the enhanced build's own settings are saved in players/config.ini with the game's (docs/menus.md).
//
// The game keeps its PC settings in players/config.ini through a fixed list of 58 (s_hardwareProfileSettings) and 58
// value strings (s_hardwareProfile); every function that walks the list stops at 58. The enhanced build adds its own
// settings after them: their entries and values live here, numbered from 58, and these copies of the functions that
// walk the list go up to the end of the enhanced list. Everything else is the faithful code
// (src/universal/hardware_profile.cpp, src/ui/lua_cod_luacalls.cpp): config.ini reads, writes and applies the new
// settings exactly as the game's own, the menus' GetHardwareProfileValueAsString and SetHardwareProfileValue reach
// them, and the 58 entries and their values stay where the exe has them.
#include "universal/hardware_profile_inline.h"

using namespace hardware_profile;

// The enhanced build's settings, by their dvars' name hashes (Dvar_GenerateHash: 0x4113CAB2 is r_lateLatch, registered
// by P0021 in enhanced/gfx_d3d/r_dvars.cpp; 0xC0434030 is cg_fovUserScale, registered by P0051 in
// enhanced/universal/dvar.cpp; 0xB2A86D9D is r_vulkan, registered by P0092 in enhanced/gfx_d3d/r_dvars.cpp, and 0xF6613118 r_lowLatency, by P0103. The loader has
// read "Vulkan" from the file by itself before the game does: enhanced/gfx_vk/renderer_choice.cpp).
const HardwareProfileSetting s_enhancedProfileSettings[] = {
	{"LateLatch", 0x4113CAB2,
	 "\r\n//Enhanced build\r\n//\r\n\r\n//Late latch: the view is turned with newer mouse input, for lower input "
	 "latency. 0 off, 1 by the CPU as the frame starts to be prepared, 2 by the GPU too, as it starts to draw it (with Vulkan; as 1 with Direct3D 11)"},
	{"FieldOfViewScale", 0xC0434030, "Field of view scale: the field of view above is multiplied by it (0.2 to 2)"},
	{"Vulkan", 0xB2A86D9D,
	 "Vulkan: draw with Vulkan instead of Direct3D 11, from the next start of the game; Direct3D is used where Vulkan can't "
	 "be started"},
	{"LowLatency", 0xF6613118,
	 "Low latency mode, with Vulkan: frames don't wait in the GPU's queue. 0 off, 1 the best this GPU has, 2 built-in (any GPU), "
	 "3 NVIDIA Reflex, 4 NVIDIA Reflex + Boost, 5 AMD Radeon Anti-Lag 2"},
};
constexpr int kEnhancedCount = sizeof(s_enhancedProfileSettings) / sizeof(s_enhancedProfileSettings[0]);
constexpr int kTotalCount = HARDWARE_PROFILE_SETTING_COUNT + kEnhancedCount;
char s_enhancedProfileValues[kEnhancedCount][HARDWARE_PROFILE_VALUE_SIZE];

namespace
{
const HardwareProfileSetting *Setting(int i)
{
	return i < HARDWARE_PROFILE_SETTING_COUNT ? &s_hardwareProfileSettings[i]
	                                          : &s_enhancedProfileSettings[i - HARDWARE_PROFILE_SETTING_COUNT];
}

// Setting i's value: the game's own in the profile given, the enhanced build's here
char *Value(HardwareProfile *profile, int i)
{
	return i < HARDWARE_PROFILE_SETTING_COUNT ? profile->values[i] : s_enhancedProfileValues[i - HARDWARE_PROFILE_SETTING_COUNT];
}

const char *Value(const HardwareProfile *profile, int i)
{
	return Value(const_cast<HardwareProfile *>(profile), i);
}
}  // namespace

int Lua_CoD_LuaCall_GetHardwareProfileValueAsString(lua_State *luaVM)
{
	const char *dvarName = sub_14013D590(luaVM, 1);
	if (s_hardwareProfile.loaded)
	{
		unsigned int hash = Dvar_GenerateHash(dvarName);
		for (int i = 0; i < kTotalCount; i++)
		{
			if (hash == Setting(i)->dvarHash)
			{
				lua_pushstring(luaVM, Value(&s_hardwareProfile, i));
				return 1;
			}
		}
	}
	lua_pushnil(luaVM);
	return 1;
}

int Lua_CoD_LuaCall_SetHardwareProfileValue(lua_State *luaVM)
{
	const char *dvarName = sub_14013D590(luaVM, 1);
	const char *value = sub_14013D590(luaVM, 2);
	if (!s_hardwareProfile.loaded)
		return 0;
	unsigned int hash = Dvar_GenerateHash(dvarName);
	int i = 0;
	while (hash != Setting(i)->dvarHash)
	{
		if (++i >= kTotalCount)
			return 0;
	}
	CopyValue(Value(&s_hardwareProfile, i), value);
	s_hardwareProfile.changed = true;
	return 0;
}

bool HardwareProfile_ReadFile(void *unused, HardwareProfile *profile)
{
	(void)unused;
	TouchSaveDirectory();
	FILE *file = FS_FOpenFileReadFromDir("config.ini", "players");
	if (!file)
		return false;
	char text[0x8000];
	unsigned long long size = fread(text, 1, 0x7FFF, file);
	if (size >= sizeof(text))
		__report_rangecheckfailure();
	text[size] = 0;
	fclose(file);
	const char *data = text;
	int read = 0;
	Com_BeginParseSession("config.ini");
	for (;;)
	{
		const char *token = ParseToken(&data);
		if (!*token)
			break;
		for (int i = 0; i < kTotalCount; i++)
		{
			if (CompareKey(token, Setting(i)->key))
				continue;
			if (IsEquals(ParseTokenOnLine(&data)))
			{
				CopyValue(Value(profile, i), ParseTokenOnLine(&data));
				read++;
			}
			break;
		}
		SkipRestOfLine(&data);
	}
	ParseThreadInfo *info = Com_GetParseThreadInfo();
	if (!info->parseInfoNum)
		Com_Error_("", 0, ERR_DROP, "\x15" "Com_EndParseSession: session underflow");
	info->parseInfoNum--;
	return read != 0;
}

bool HardwareProfile_Load(HardwareProfile *profile)
{
	r_remoteScreenUpdateInGame++;
	R_BeginRemoteScreenUpdate();
	for (int i = 0; i < kTotalCount; i++)
	{
		const dvar_t *dvar = Dvar_FindVar(Setting(i)->dvarHash);
		if (!dvar)
			continue;
		Dvar_Reset(dvar, DVAR_SOURCE_EXTERNAL);
		const dvar_t *modeDvar = ForSessionMode(dvar);
		const bool pending = !Dvar_ValuesEqual(modeDvar->type, modeDvar->current, modeDvar->latched);
		const dvar_t *valueDvar = ForSessionMode(dvar);
		const DvarValue value = pending ? valueDvar->latched : valueDvar->current;
		CopyValue(Value(profile, i), Dvar_ValueToString(valueDvar, value));
		profile->changed = true;
	}
	bool read = HardwareProfile_ReadFile(nullptr, profile);
	R_EndRemoteScreenUpdate();
	r_remoteScreenUpdateInGame--;
	return read;
}

void HardwareProfile_Write(const HardwareProfile *profile)
{
	TouchSaveDirectory();
	FILE *file = FS_FOpenFileWriteToDir("config.ini", "players");
	if (!file)
		return;
	for (int i = 0; i < kTotalCount; i++)
	{
		const HardwareProfileSetting *setting = Setting(i);
		if (i > 0)
			FS_Printf(file, "\r\n");
		if (setting->comment && *setting->comment)
			FS_Printf(file, "//%s\r\n", setting->comment);
		const dvar_t *dvar = Dvar_FindVar(setting->dvarHash);
		if (!dvar)
		{
			FS_Printf(file, "%s = \"%s\"\r\n", setting->key, Value(profile, i));
			continue;
		}
		char domain[1024];
		const dvar_t *modeDvar = ForSessionMode(dvar);
		Dvar_DomainToString_Internal(modeDvar->type, ForSessionMode(dvar)->domain, domain);
		FS_Printf(file, "%s = \"%s\" // %s\r\n", setting->key, Value(profile, i), domain);
	}
	fclose(file);
}

void HardwareProfile_Apply()
{
	for (int i = 0; i < kTotalCount; i++)
	{
		const dvar_t *dvar = Dvar_FindVar(Setting(i)->dvarHash);
		if (dvar)
			Dvar_SetFromStringFromSource(dvar, Value(&s_hardwareProfile, i), DVAR_SOURCE_EXTERNAL);
	}
}

void HardwareProfile_SyncWithDvars(bool makeLatchedCurrent)
{
	for (int i = 0; i < kTotalCount; i++)
	{
		const dvar_t *dvar = Dvar_FindVar(Setting(i)->dvarHash);
		if (!dvar)
			continue;
		if (makeLatchedCurrent)
		{
			const dvar_t *modeDvar = ForSessionMode(dvar);
			Dvar_SetVariant(modeDvar, modeDvar->latched, DVAR_SOURCE_INTERNAL);
		}
		const dvar_t *modeDvar = ForSessionMode(dvar);
		CopyValue(Value(&s_hardwareProfile, i), Dvar_ValueToString(modeDvar, modeDvar->current));
		s_hardwareProfile.changed = true;
	}
}

// P0091: "Reset To Default" of the graphics options resets the enhanced build's settings too. The game resets its own
// settings one by one, so ours, on the same page since P0090, would keep their values.
int Lua_CoD_LuaCall_ResetHardwareProfileSettings(lua_State *luaVM)
{
	(void)luaVM;
	hardware_profile::ResetGameSettings();
	for (int i = 0; i < kEnhancedCount; i++)
		if (const dvar_t *dvar = Dvar_FindVar(s_enhancedProfileSettings[i].dvarHash))
			Dvar_Reset(dvar, DVAR_SOURCE_INTERNAL);
	HardwareProfile_SyncWithDvars(false);
	return 0;
}
