// P0102: what a new player starts with (docs/defaults.md), and what "Reset To Default" gives in the graphics options.
//
// - The resolution is the monitor's native one, not the largest listed, at the highest refresh rate it lists for it.
// - The frame rate limit is 240, or the refresh rate when that is higher, up to com_maxfps's own 1000 (B0173). The original's is the refresh rate.
// - A card with 6 GB or more gets the best of the original's settings and the scene at the full resolution. The original goes
//   by names from 2015: any "GeForce RTX" is a middle card to it and draws a 4K screen's scene at 60%, an AMD card at 40 to
//   60%. Smaller cards get what the original gives them.
// - Motion blur is off.
//
// Called at the end of 141DA9940, after the rest of the original's choices.

#include "gfx_d3d/r_autodetect.h"

#include "gfx_d3d/r_autodetect_scale.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_init.h"
#include "../win32/win_display.h"

extern const dvar_t *com_maxfps;

namespace
{
enum
{
	DEFAULT_MAX_FPS = 240,
	HIGHEST_MAX_FPS = 1000,   // com_maxfps is registered with 0 to 1000
	MODERN_CARD_MEGABYTES = 5500,  // cards sold as 6 GB have a little less
};

struct Setting
{
	const char *name;
	int value;
	bool isBool;
};

// The original's choice for the best card and processor it knows (141DA9940's classes 2 and 2)
const Setting kBest[] = {
	{"r_restrictOptions", 0, true},
	{"r_modelLodLimit", 0, false},
	{"r_picmip", 0, false},
	{"r_picfxmip", 0, false},
	{"r_lightingReflectionProbeMipDrop", 0, false},
	{"r_streamLowDetail", 1, true},
	{"r_texFilterQuality", 2, false},
	{"r_spotShadowRes", 4096, false},
	{"r_omniShadowRes", 512, false},
	{"r_lightingSunShadowSSTMipDrop", 0, false},
	{"r_lightingShadowFiltering", 1, true},
	{"r_actorShadowCount", 8, false},
	{"r_lightingSunShadowDisableDynamicDraw", 0, true},
	{"r_deferredForceShadowNeverUpdate", 0, true},
	{"r_OIT", 1, true},
	{"r_OIT_MaxEntries", 3, false},  // 16 layers
	{"r_aaTechnique", 5, false},     // Filmic SMAA T2x
	{"r_ssaoTechnique", 5, false},   // GTAO Ultra Quality
	{"r_sssblurEnable", 1, true},
};

void SetByName(const Setting *setting, DvarSetSource source)
{
	const dvar_t *dvar = Dvar_FindVar(Dvar_GenerateHash(setting->name));
	if (!dvar)
		return;
	if (setting->isBool)
		Dvar_SetBool(dvar, setting->value != 0, source);
	else
		Dvar_SetInt(dvar, setting->value, source);
}

// The highest rate of a size among the first monitor's modes, which are sorted by size, then rate; null when it isn't there
const DXGI_MODE_DESC *BestOfSize(int width, int height)
{
	const DXGI_MODE_DESC *best = nullptr;
	for (unsigned int i = 0; i < dx_modeCount[0]; i++)
	{
		const DXGI_MODE_DESC *mode = &dx_modes[0][i];
		if ((int)mode->Width == width && (int)mode->Height == height)
			best = mode;
	}
	return best;
}
}

void sub_141DA9620(int megabytes, int processorClass, int cardClass, bool halfScale, int source)
{
	int nativeWidth, nativeHeight;
	const DXGI_MODE_DESC *mode = Sys_NativeSize(&nativeWidth, &nativeHeight) ? BestOfSize(nativeWidth, nativeHeight) : nullptr;
	if (!mode)
		mode = BestOfSize(dx_desktopWidth, dx_desktopHeight);
	if (!mode)
		mode = &dx_modes[0][dx_modeCount[0] - 1];  // the original's
	const int width = (int)mode->Width;
	const int height = (int)mode->Height;
	const float rate = (float)mode->RefreshRate.Numerator / (float)mode->RefreshRate.Denominator;
	const int wholeRate = (int)(rate + 0.5f);
	sub_141DA93E0(width, height, source);
	Dvar_SetFloat(r_refreshRate, rate, (DvarSetSource)source);
	Dvar_SetInt(r_monitor, 1, (DvarSetSource)source);
	int maxFps = wholeRate > DEFAULT_MAX_FPS ? wholeRate : DEFAULT_MAX_FPS;
	if (maxFps > HIGHEST_MAX_FPS)
		maxFps = HIGHEST_MAX_FPS;  // more is refused, and the limit would stay what it was
	Dvar_SetInt(com_maxfps, maxFps, DVAR_SOURCE_INTERNAL);
	int percent = 100;
	if (megabytes >= MODERN_CARD_MEGABYTES)
	{
		for (const Setting &setting : kBest)
			SetByName(&setting, (DvarSetSource)source);
		sub_141DAC2B0(2, source);
	}
	else
	{
		percent = autodetect::ScenePercent(width, height, megabytes, processorClass, cardClass, halfScale, dx_gpuCount);
	}
	const Setting motionBlur = {"r_motionBlurMode", 0, false};
	SetByName(&motionBlur, (DvarSetSource)source);
	Dvar_SetInt(r_sceneResolutionMultiplier, percent, (DvarSetSource)source);
	Dvar_SetInt(r_fullscreen, 1, (DvarSetSource)source);
}
