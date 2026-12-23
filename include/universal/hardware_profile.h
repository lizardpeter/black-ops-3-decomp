// universal/hardware_profile.h: the PC "hardware profile", the settings kept in players/config.ini (docs/menus.md).
// No BO3 build with symbols has this code (it is PC-only); names are descriptive except the Lua calls (the Steam
// build's), and the layouts are the Store build's.
#pragma once

#include "_external/hks/hks.h"

// One setting: its config.ini key, the dvar it holds (by name hash) and the comment written above it.
struct HardwareProfileSetting
{
	const char *key;
	unsigned int dvarHash;
	const char *comment;
};
static_assert(sizeof(HardwareProfileSetting) == 0x18, "HardwareProfileSetting");

enum
{
	HARDWARE_PROFILE_SETTING_COUNT = 58,
	HARDWARE_PROFILE_VALUE_SIZE = 64,
};

// The stored values, one string a setting, and whether they were loaded and changed since the last save.
struct HardwareProfile
{
	char values[HARDWARE_PROFILE_SETTING_COUNT][HARDWARE_PROFILE_VALUE_SIZE];
	bool loaded;
	bool changed;
};
static_assert(sizeof(HardwareProfile) == 0xE82, "HardwareProfile (memset at 1423BCB18)");

extern HardwareProfileSetting s_hardwareProfileSettings[HARDWARE_PROFILE_SETTING_COUNT];  // 1433881B0
extern HardwareProfile s_hardwareProfile;                                                // 159B7D390

bool HardwareProfile_ReadFile(void *unused, HardwareProfile *profile);  // 1423BC330
bool HardwareProfile_Load(HardwareProfile *profile);                    // 1423BC760
void HardwareProfile_Write(const HardwareProfile *profile);             // 1423BC930
void HardwareProfile_Init();                                            // 1423BCB10
void HardwareProfile_Apply();                                           // 1423BCB50
void HardwareProfile_SyncWithDvars(bool makeLatchedCurrent);            // 1423BCBB0
void HardwareProfile_Flush();                                           // 1423BCCF0

int Lua_CoD_LuaCall_GetHardwareProfileValueAsString(lua_State *luaVM);
int Lua_CoD_LuaCall_SetHardwareProfileValue(lua_State *luaVM);
int Lua_CoD_LuaCall_SaveHardwareProfile(lua_State *luaVM);
int Lua_CoD_LuaCall_ApplyHardwareProfileSettings(lua_State *luaVM);
int Lua_CoD_LuaCall_SyncHardwareProfileWithDvars(lua_State *luaVM);
int Lua_CoD_LuaCall_ResetHardwareProfileSettings(lua_State *luaVM);
