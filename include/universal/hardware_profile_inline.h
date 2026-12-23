// universal/hardware_profile_inline.h: what the Store build inlines into the hardware profile functions, shared by
// the faithful copies (src/universal/hardware_profile.cpp) and the enhanced ones (enhanced/universal/
// hardware_profile.cpp), so the two differ only where the enhanced build means them to.
#pragma once

#include <stdio.h>
#include <string.h>

#include "gfx_d3d/r_rendercmds.h"
#include "qcommon/files.h"
#include "qcommon/qcommon.h"
#include "universal/com_parse.h"
#include "universal/dvar.h"
#include "universal/hardware_profile.h"

extern "C" void __report_rangecheckfailure();
extern unsigned int com_sessionModeState;  // 158AE65C4, low 4 bits sign-extended: the session mode
const char *sub_142396F80(const dvar_t *dvar);
// 1491000D8: a string dvar registered with the GDK save directory as its value (hash 0xE3F20801, name unknown)
extern const dvar_t *dvar_1491000D8;

extern const dvar_t *splitscreen_horizontal;
extern const dvar_t *com_drawFPS_PC;  // 148DEE2C8

// A setting of the settings files (user_settings), as 14171DD80 finds it by name
struct SettingLookup
{
	bool unknown00;
	int unknown04;
	int unknown08;
	void *unknown10[2];
};
bool sub_14171DD80(const char *name, int controllerIndex, SettingLookup *setting, void **settings);
bool sub_14171EAE0(int controllerIndex, const SettingLookup *setting, float value, void *settings);
bool Settings_SetInt_Internal(int controllerIndex, const SettingLookup *setting, int value, void *settings);
void sub_141DA9940(bool unknown);  // settings chosen by the card

namespace hardware_profile
{
// The dvar for the current session mode (inlined before reads of a session-mode dvar's value)
inline const dvar_t *ForSessionMode(const dvar_t *dvar)
{
	if (dvar->type == DVAR_TYPE_SESSIONMODE_BASE_DVAR)
		return Dvar_GetSessionModeSpecificDvarInternal(dvar, (int)(com_sessionModeState << 28) >> 28);
	return dvar;
}

// I_strncpyz(out, value, HARDWARE_PROFILE_VALUE_SIZE), inlined everywhere a value is stored; null stores ""
inline void CopyValue(char *out, const char *value)
{
	if (!value)
	{
		out[0] = 0;
		return;
	}
	for (int n = 0; (out[n] = value[n]) != 0;)
	{
		if (++n == HARDWARE_PROFILE_VALUE_SIZE)
		{
			out[HARDWARE_PROFILE_VALUE_SIZE - 1] = 0;
			return;
		}
	}
}

// Both file functions read the GDK save directory dvar and drop the result (an inlined call whose use was compiled out)
inline void TouchSaveDirectory()
{
	const dvar_t *dvar = dvar_1491000D8;
	if (!dvar)
		return;
	dvar = ForSessionMode(dvar);
	if (dvar->type == DVAR_TYPE_ENUM)
		sub_142396F80(dvar);
}

inline parseInfo_t *CurrentParse()
{
	ParseThreadInfo *info = Com_GetParseThreadInfo();
	return &info->parseInfo[info->parseInfoNum];
}

// Com_Parse(data_p), inlined: a token, crossing lines; an unget token is re-read from where it started
inline const char *ParseToken(const char **data_p)
{
	parseInfo_t *parse = CurrentParse();
	if (parse->ungetToken)
	{
		*data_p = parse->backup_text;
		parse->lines = parse->backup_lines;
		parse->ungetToken = false;
	}
	return Com_ParseExt(data_p, true);
}

// Com_ParseOnLine(data_p), inlined: a token on this line; an unget token is the one already read unless the parse is
// space-delimited, where it is re-read
inline const char *ParseTokenOnLine(const char **data_p)
{
	parseInfo_t *parse = CurrentParse();
	if (parse->ungetToken)
	{
		const bool reread = parse->spaceDelimited;
		parse->ungetToken = false;
		if (!reread)
			return parse->token;
		*data_p = parse->backup_text;
		parse->lines = parse->backup_lines;
	}
	return Com_ParseExt(data_p, false);
}

// I_stricmp(token, key), inlined (I_strnicmp with INT_MAX): letters compare without case
inline int CompareKey(const char *token, const char *key)
{
	if (!key)
		return -(int)(unsigned long long)token;
	for (long long n = 0x7FFFFFFF;; key++, token++)
	{
		int c1 = (unsigned char)*token;
		int c2 = (unsigned char)*key;
		if (n-- == 0)
			return 0;
		if (c1 != c2)
		{
			if ((unsigned int)(c1 - 'A') <= 25)
				c1 += 0x20;
			if ((unsigned int)(c2 - 'A') <= 25)
				c2 += 0x20;
			if (c1 != c2)
				return c1 < c2 ? -1 : 1;
		}
		if (!c1)
			return 0;
	}
}

// strcmp(token, "="), inlined; a null token differs
inline bool IsEquals(const char *token)
{
	static const char equals[] = "=";
	if (!token)
		return false;
	for (int i = 0;; i++)
	{
		if (token[i] != equals[i])
			return false;
		if (!token[i])
			return true;
	}
}

// Com_SkipRestOfLine(data_p), inlined
inline void SkipRestOfLine(const char **data_p)
{
	parseInfo_t *parse = CurrentParse();
	const char *p = *data_p;
	if (!p)
		return;
	for (int c = *p; c; c = *p)
	{
		p++;
		if (c == '\n')
		{
			parse->lines++;
			break;
		}
	}
	*data_p = p;
}
// What ResetHardwareProfileSettings resets: a few dvars by name, two of the saved settings of the first controller and
// everything the hardware detection chooses. The values are stored in the profile after this.
inline void ResetGameSettings()
{
	Dvar_Reset(cg_fov_default, DVAR_SOURCE_INTERNAL);
	Dvar_Reset(splitscreen_horizontal, DVAR_SOURCE_INTERNAL);
	Dvar_Reset(com_drawFPS_PC, DVAR_SOURCE_INTERNAL);
	void *settings;
	SettingLookup brightness = {false, 0, -1, {nullptr, nullptr}};
	if (sub_14171DD80("r_sceneBrightness", 0, &brightness, &settings))
		sub_14171EAE0(0, &brightness, 0.0f, settings);
	SettingLookup teamIndicator = {false, 0, -1, {nullptr, nullptr}};
	if (sub_14171DD80("team_indicator", 0, &teamIndicator, &settings))
		Settings_SetInt_Internal(0, &teamIndicator, 0, settings);
	sub_141DA9940(true);
}
}  // namespace hardware_profile
