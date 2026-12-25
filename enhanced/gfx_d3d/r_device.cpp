// P0104: small repairs to the display code with Direct3D (docs/refresh-rate.md, "Other display fixes"). The functions they are
// part of are the reconstruction's (src/gfx_d3d/r_device.cpp, r_init.cpp), which the game runs from the DLL for them.
#include <string.h>
#include <winuser.h>

#include "gfx_d3d/r_device.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_init.h"

#include <t7_redirect.h>

T7_REDIRECT("?sub_141DAA790@@YAXXZ");
T7_REDIRECT("?sub_141D46220@@YAXXZ");

// B0117: a monitor without a mode of 800 x 600 or more, or one whose modes can't be read, gets one: the desktop's size, at
// 60 Hz when Windows doesn't say, as with Vulkan. The original goes on to read past the end of the empty list.
void R_NoModes(unsigned int monitor)
{
	static DXGI_MODE_DESC s_desktop[DX_MAX_MONITORS];
	DEVMODEA now;
	memset(&now, 0, sizeof(now));
	now.dmSize = sizeof(now);
	const bool known = EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &now) && now.dmDisplayFrequency > 1;
	DXGI_MODE_DESC *mode = &s_desktop[monitor];
	mode->Width = (unsigned int)dx_desktopWidth;
	mode->Height = (unsigned int)dx_desktopHeight;
	mode->RefreshRate.Numerator = known ? now.dmDisplayFrequency : 60;
	mode->RefreshRate.Denominator = 1;
	mode->Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	dx_modes[monitor] = mode;  // the list it had is never freed anyway
	dx_modeCount[monitor] = 1;
}

// B0116: the gamma curve's last point is 1, so white is white. The original's ends one step short of it.
float R_GammaStep(unsigned int points)
{
	return points > 1 ? 1.0f / (float)(points - 1) : 1.0f;
}
