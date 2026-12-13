// P0052: a clean menu: no version number in the top right corner (as black-ops-2-decomp's P0017 and
// modern-warfare-3-decomp's P0019).
//
// UI_Refresh draws Live_SystemInfo's version string ("33.1.9.1"-style) in the top right of every menu through
// UI_DrawBuildNumber. The enhanced build draws it only with ui_showBuildNumber set (default off, registered by the
// enhanced Dvar_Init, enhanced/universal/dvar.cpp). The game's own ui_drawBuildNumber can't be used: nothing in the
// Store build reads it, it is registered true, and the error cleanup (142210320) sets it back to true. With
// ui_showBuildNumber set, everything is the original's (src/ui/ui_main.cpp), dvar_7C93E5BA and the TIMEWARP text
// included. The version stays in Options > Network, where the player asks for it.

#include <math.h>
#include <time.h>

#include "qcommon/com_clients.h"
#include "ui/ui_main.h"
#include "universal/dvar.h"

const dvar_t *ui_showBuildNumber;

void UI_DrawBuildNumber(int localClientNum, int contextIndex)
{
	if (!ui_showBuildNumber || !Dvar_GetBool(ui_showBuildNumber))
		return;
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
