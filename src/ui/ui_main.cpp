// ui/ui_main.cpp (PS4 symbol builds' source file for UI_DrawBuildNumber and UI_Refresh)

#include <math.h>
#include <time.h>

#include "qcommon/com_clients.h"
#include "ui/ui_main.h"
#include "universal/dvar.h"

// 142363C10  ui/ui_main.cpp
// The version number in the top right of every menu ("33.1.9.1"-style, Live_SystemInfo's kind 0). UI_Refresh
// (142364430) calls it each frame while a menu is up. The PS4 builds have the same function, drawn at ui_buildLocation
// with ui_buildSize and gated by ui_drawBuildNumber in UI_Refresh; the Store build places it at (-10, 10) from the top
// right at 0.2 * the HUD scale squared and draws it unless dvar_7C93E5BA is set. ui_drawBuildNumber is still registered
// (default true) but nothing reads it. With live_timewarp set, the text is "TIMEWARP: <shifted time> - <version>".
void UI_DrawBuildNumber(int localClientNum, int contextIndex)
{
	ScreenPlacement *scrPlace = &scrPlaceView[contextIndex];
	if (Dvar_GetBool(dvar_7C93E5BA))
		return;
	int controller =
		clientGameStates[localClientNum].localClientNum == localClientNum ? clientGameStates[localClientNum].controllerIndex
		                                                                  : -1;
	char version[128];
	if (!Live_SystemInfo(controller, 0, version, sizeof(version)))
		return;
	char text[256];
	if (Dvar_GetFloat(live_timewarp) == 0.0f)
	{
		// I_strncpyz(text, version, 256), inlined
		int i = 0;
		for (; i < 256; i++)
		{
			text[i] = version[i];
			if (!version[i])
				break;
		}
		if (i == 256)
			text[255] = 0;
	}
	else
	{
		int now = dword_15492622C - (int)(Dvar_GetFloat(live_timewarp) * -60.0f * 60.0f * 24.0f);
		now += (int)_time64(nullptr);
		int base = dword_15492622C - (int)(Dvar_GetFloat(live_timewarp) * -60.0f * 60.0f * 24.0f);
		Com_sprintf(text, 256, "TIMEWARP: %s - %s", LiveStorage_GetLocalizedTimeString(now - base, 0, 0), version);
	}
	float hudScale = flt_1440E5A14;
	Font_s *font = UI_GetFontHandle(hudScale * 0.2f * hudScale * scrPlace->scaleVirtualToReal[1]);
	float pixelScale = 9.6f / (float)font->pixelHeight;
	int width = R_TextWidth(localClientNum, text, 64, font);
	float rounded = (float)width * pixelScale + 0.5f;
	if (flt_1440E5A14 * scrPlace->scaleVirtualToReal[0] > 0.0f)
		sub_142363ED0(scrPlace, text, 64, font, -10.0f - (float)(int)floorf(rounded), 10.0f, 10, 8, 0.2f, colorWhite, 0);
}
