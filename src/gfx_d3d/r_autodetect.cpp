// The settings chosen for the player the first time the game runs, and by "Reset To Default" in the graphics options.

#include "gfx_d3d/r_autodetect.h"

#include "gfx_d3d/r_autodetect_scale.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_dx.h"

extern const dvar_t *com_maxfps;

// 141DA9620  gfx_d3d (file unknown)
// The window: fullscreen on the first monitor, at the last of its modes (the widest, at its highest rate), the frame rate
// limit at that rate, and how much of that size the scene is drawn at.
void sub_141DA9620(int megabytes, int processorClass, int cardClass, bool halfScale, int source)
{
	const DXGI_MODE_DESC *mode = &dx_modes[0][dx_modeCount[0] - 1];
	const int width = (int)mode->Width;
	const int height = (int)mode->Height;
	const float rate = (float)mode->RefreshRate.Numerator / (float)mode->RefreshRate.Denominator;
	sub_141DA93E0(width, height, source);
	Dvar_SetFloat(r_refreshRate, rate, (DvarSetSource)source);
	Dvar_SetInt(r_monitor, 1, (DvarSetSource)source);
	Dvar_SetInt(com_maxfps, (int)(rate + 0.5f), DVAR_SOURCE_INTERNAL);
	const int percent = autodetect::ScenePercent(width, height, megabytes, processorClass, cardClass, halfScale, dx_gpuCount);
	Dvar_SetInt(r_sceneResolutionMultiplier, percent, (DvarSetSource)source);
	Dvar_SetInt(r_fullscreen, 1, (DvarSetSource)source);
}
