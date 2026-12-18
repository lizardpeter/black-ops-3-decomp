// universal/hardware_profile.cpp: the PC "hardware profile", the settings kept in players/config.ini (docs/menus.md).
// No BO3 build with symbols has this code (it is PC-only): the names are descriptive, the layouts the Store build's.
//
// The 58 settings are a fixed table (s_hardwareProfileSettings, filled by a static initializer at 140080840): each
// is a config.ini key, the hash of the dvar it holds and a comment. Their values are kept as strings (s_hardwareProfile):
// read from the file at start-up, applied to the dvars, synced back from the dvars when they change, and written out.
#include <stdio.h>
#include <string.h>

#include "gfx_d3d/r_rendercmds.h"
#include "qcommon/files.h"
#include "qcommon/qcommon.h"
#include "universal/com_parse.h"
#include "universal/dvar.h"
#include "universal/hardware_profile.h"

#include "universal/hardware_profile_inline.h"

using namespace hardware_profile;

// 1423BC330  universal/hardware_profile.cpp
// Reads players/config.ini into the profile's values: each line is `Key = value`, the key one of the 58 (any case),
// and the value the token after the '='; anything else is skipped to the end of its line. The first argument is never
// read (its callers leave whatever is in the register). Returns whether any setting was read.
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
		for (int i = 0; i < HARDWARE_PROFILE_SETTING_COUNT; i++)
		{
			if (CompareKey(token, s_hardwareProfileSettings[i].key))
				continue;
			if (IsEquals(ParseTokenOnLine(&data)))
			{
				const char *value = ParseTokenOnLine(&data);
				char *out = profile->values[i];
				CopyValue(out, value);
				read++;
			}
			break;
		}
		SkipRestOfLine(&data);
	}
	// Com_EndParseSession, inlined
	ParseThreadInfo *info = Com_GetParseThreadInfo();
	if (!info->parseInfoNum)
		Com_Error_("", 0, ERR_DROP, "\x15" "Com_EndParseSession: session underflow");
	info->parseInfoNum--;
	return read != 0;
}

// 1423BC760  universal/hardware_profile.cpp
// Fills the profile with every setting's default (each dvar is reset, and its reset value stored; one with a change
// waiting for a restart stores that), then reads config.ini over it. Returns whether config.ini had any setting.
bool HardwareProfile_Load(HardwareProfile *profile)
{
	r_remoteScreenUpdateInGame++;
	R_BeginRemoteScreenUpdate();
	for (int i = 0; i < HARDWARE_PROFILE_SETTING_COUNT; i++)
	{
		const dvar_t *dvar = Dvar_FindVar(s_hardwareProfileSettings[i].dvarHash);
		if (!dvar)
			continue;
		Dvar_Reset(dvar, DVAR_SOURCE_EXTERNAL);
		const dvar_t *modeDvar = ForSessionMode(dvar);
		const bool pending = !Dvar_ValuesEqual(modeDvar->type, modeDvar->current, modeDvar->latched);
		const dvar_t *valueDvar = ForSessionMode(dvar);
		const DvarValue value = pending ? valueDvar->latched : valueDvar->current;
		CopyValue(profile->values[i], Dvar_ValueToString(valueDvar, value));
		profile->changed = true;
	}
	bool read = HardwareProfile_ReadFile(nullptr, profile);
	R_EndRemoteScreenUpdate();
	r_remoteScreenUpdateInGame--;
	return read;
}

// 1423BC930  universal/hardware_profile.cpp
// Writes the profile to players/config.ini: each setting's comment line (if it has one), then `Key = "value"`, with
// the dvar's domain after a `//` when the dvar exists, a blank line between settings.
void HardwareProfile_Write(const HardwareProfile *profile)
{
	TouchSaveDirectory();
	FILE *file = FS_FOpenFileWriteToDir("config.ini", "players");
	if (!file)
		return;
	for (int i = 0; i < HARDWARE_PROFILE_SETTING_COUNT; i++)
	{
		const HardwareProfileSetting *setting = &s_hardwareProfileSettings[i];
		if (i > 0)
			FS_Printf(file, "\r\n");
		if (setting->comment && *setting->comment)
			FS_Printf(file, "//%s\r\n", setting->comment);
		const dvar_t *dvar = Dvar_FindVar(setting->dvarHash);
		if (!dvar)
		{
			FS_Printf(file, "%s = \"%s\"\r\n", setting->key, profile->values[i]);
			continue;
		}
		char domain[1024];
		const dvar_t *modeDvar = ForSessionMode(dvar);
		Dvar_DomainToString_Internal(modeDvar->type, ForSessionMode(dvar)->domain, domain);
		FS_Printf(file, "%s = \"%s\" // %s\r\n", setting->key, profile->values[i], domain);
	}
	fclose(file);
}

// 1423BCB50  universal/hardware_profile.cpp
// Applies the stored values to their dvars (as an external set, so the dvars' own checks apply).
void HardwareProfile_Apply()
{
	for (int i = 0; i < HARDWARE_PROFILE_SETTING_COUNT; i++)
	{
		const dvar_t *dvar = Dvar_FindVar(s_hardwareProfileSettings[i].dvarHash);
		if (dvar)
			Dvar_SetFromStringFromSource(dvar, s_hardwareProfile.values[i], DVAR_SOURCE_EXTERNAL);
	}
}

// 1423BCB10  universal/hardware_profile.cpp
// Start-up: clears the profile, marks it loaded, loads it, and applies it when config.ini had any setting.
void HardwareProfile_Init()
{
	memset(&s_hardwareProfile, 0, sizeof(s_hardwareProfile));
	s_hardwareProfile.loaded = true;
	if (HardwareProfile_Load(&s_hardwareProfile))
		HardwareProfile_Apply();
}

// 1423BCBB0  universal/hardware_profile.cpp
// Stores every setting's dvar's current value (after making a change waiting for a restart current, when asked) and
// marks the profile changed.
void HardwareProfile_SyncWithDvars(bool makeLatchedCurrent)
{
	for (int i = 0; i < HARDWARE_PROFILE_SETTING_COUNT; i++)
	{
		const dvar_t *dvar = Dvar_FindVar(s_hardwareProfileSettings[i].dvarHash);
		if (!dvar)
			continue;
		if (makeLatchedCurrent)
		{
			const dvar_t *modeDvar = ForSessionMode(dvar);
			Dvar_SetVariant(modeDvar, modeDvar->latched, DVAR_SOURCE_INTERNAL);
		}
		const dvar_t *modeDvar = ForSessionMode(dvar);
		CopyValue(s_hardwareProfile.values[i], Dvar_ValueToString(modeDvar, modeDvar->current));
		s_hardwareProfile.changed = true;
	}
}

// 1423BCCF0  universal/hardware_profile.cpp
// Syncs the profile with the dvars and writes it if anything changed (when it is loaded).
void HardwareProfile_Flush()
{
	if (!s_hardwareProfile.loaded)
		return;
	HardwareProfile_SyncWithDvars(false);
	if (s_hardwareProfile.changed)
	{
		HardwareProfile_Write(&s_hardwareProfile);
		s_hardwareProfile.changed = false;
	}
}
