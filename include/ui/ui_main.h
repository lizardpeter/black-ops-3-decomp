// ui/ui_main.h (reconstructed: what UI_DrawBuildNumber uses). Treyarch's names from the PS4 symbol builds where the
// Store build's code has the same shape; others are descriptive.
#pragma once

#include "universal/q_string.h"

struct dvar_t;

// ScreenPlacement (PS4 name), 0x7C bytes in the Store build. Fields also set by R_UI3D_SetupTextureWindow.
struct ScreenPlacement
{
	float scaleVirtualToReal[2];
	float scaleVirtualToFull[2];
	float scaleRealToVirtual[2];
	float virtualViewableMin[2];     // +0x18
	float virtualViewableMax[2];
	unsigned char unknown28[0x10];
	float realViewportBase[2];       // +0x38
	float realViewportSize[2];
	unsigned char unknown48[8];
	float realViewableMin[2];        // +0x50
	float realViewableMax[2];
	unsigned char unknown60[0x10];
	float subScreen[2];              // +0x70
	float hudSplitscreenScale;
};
static_assert(sizeof(ScreenPlacement) == 0x7C, "ScreenPlacement");

// scrPlaceView (14F3B0B70): one per UI context; UI_Refresh passes the context's index
extern ScreenPlacement scrPlaceView[];

// The font's height in pixels is the int at +8 (the build number is scaled to 9.6 / height)
struct Font_s
{
	const char *fontName;
	int pixelHeight;
};

extern float flt_1440E5A14;              // a HUD scale: the build number's size is 0.2 * it squared; name unknown
extern const dvar_t *dvar_7C93E5BA;      // 1490E7E50, bool, default false, registered in UI_InitOnceForAllClients
                                         // (1423631A0) after ui_demoname and cleared by UI_CoD_Init: true hides the
                                         // build number; name unknown
extern const dvar_t *live_timewarp;      // 148D896E0, float: days the live clock is shifted by (hash 0x73BF08DB)
extern int dword_15492622C;              // the live clock's offset in seconds, before live_timewarp

// Live_SystemInfo (141F009E0): the system info string of a kind (0 is the version number) into buffer
bool Live_SystemInfo(int controllerIndex, int info, char *buffer, int bufferSize);
// 141FB63D0: a time as text
const char *LiveStorage_GetLocalizedTimeString(int seconds, int arg2, int arg3);
// 142364110: the UI font for a scale (ui_smallFont, ui_bigFont, ... thresholds)
Font_s *UI_GetFontHandle(float scale);
// 141D9B8B0: the width of text in pixels (the first argument is not read)
int R_TextWidth(int localClientNum, const char *text, int maxChars, Font_s *font);
// 142363ED0: draws text in a screen placement (x, y, alignment, scale, color, style); name unknown
void sub_142363ED0(ScreenPlacement *scrPlace, const char *text, int maxChars, Font_s *font, float x, float y,
                   int horzAlign, int vertAlign, float scale, const float *color, int style);
extern const float colorWhite[4];        // 142EE43B8

void UI_DrawBuildNumber(int localClientNum, int contextIndex);
