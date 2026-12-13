// P0016: the gameplay view shows exactly the field of view the player set (B0020).
//
// BO3's FOV setting (cg_fov_default, config.ini "FOV") is already the horizontal FOV at 16:9, MW2019's unit: it is
// turned into a lens of focal length f = 7 / (tan(FOV/2) * 9/16) mm. But CG_CalcFOVfromLens (1405AFA30) then focuses
// that lens at 500 mm whenever depth of field is off (cg+0x131D28 & 0x30000 == 0, all of normal play), and a lens
// focused that close sees a narrower picture: tan(vertical/2) = 7/f - 7/500. At FOV 80 the screen shows 78.31 at
// 16:9; at 120, 119.28 (docs/fov.md has the table). The enhanced build adds the 7/500 back in proportion to how far
// the weapon is from aimed down sights, so hip fire shows the set FOV exactly (focus at infinity) and a fully aimed
// weapon keeps the original's zoom; every other case (depth of field on, the cg_drawMinimap lens, a fixed FOV from a
// scripted camera) is the original. The horizontal FOV follows (tanX keeps its ratio to tanY, the aspect), and the
// stored FOV in degrees moves by the same amount as the vertical FOV it is derived from.
//
// P0051: then, for the gameplay lens view (depth of field on or off, not the cg_drawMinimap lens, not a scripted
// camera's fixed FOV), the FOV in degrees (horizontal at 4:3, the unit CG_CalcFOVfromLens returns) is multiplied by
// cg_fovUserScale, as BO2's CG_CalcFov multiplies by cg_fovScale after the aim-down-sights blend: hip fire and the
// aimed view widen alike. tanHalfFovY is rebuilt from the scaled FOV (tan(vertical/2) = 0.75 tan(fov/2)) and
// tanHalfFovX keeps its ratio to it (the aspect, Hor+). The result is capped at 160 degrees, cg_fov's maximum.

#include <math.h>
#include <t7_exe_call.h>

#include "cgame/cg_view.h"
#include "universal/dvar.h"

static const float LENS_SENSOR_HALF_HEIGHT = 7.0f;   // mm: tan(vertical/2) = 7 / f at infinity focus
static const float LENS_NEAR_FOCUS = 500.0f;         // mm: the focus CG_CalcFOVfromLens uses without depth of field
static const float FOV_SCALED_MAX = 160.0f;          // degrees at 4:3: cg_fov's maximum
static const float DEG_PER_RAD = 57.295776f;

void CG_CalcFov(int localClientNum, float fov)
{
	char *cgArray = T7ExeCall(sub_141406ED0);
	char *cg = cgArray && localClientNum < cg_localClientCount ? cgArray + (long long)localClientNum * CG_SIZE : 0;
	float requested = fov;
	float tanHalfFov, tanHalfFovX, tanHalfFovY;
	T7ExeCall(CG_CalcFOVfromLens, localClientNum, &fov, &tanHalfFov, &tanHalfFovX, &tanHalfFovY);
	bool gameplay = requested < 0.0f && cg && tanHalfFovY > 0.0f && !T7ExeCall(Dvar_GetBool, cg_drawMinimap);
	if (gameplay && !(*(unsigned int *)(cg + CG_LENS_FLAGS) & 0x30000))
	{
		float ads = *(float *)(cg + CG_PS_WEAPON_POS_FRAC);
		ads = ads < 0.0f ? 0.0f : ads > 1.0f ? 1.0f : ads;
		float exact = tanHalfFovY + (1.0f - ads) * (LENS_SENSOR_HALF_HEIGHT / LENS_NEAR_FOCUS);
		tanHalfFovX *= exact / tanHalfFovY;
		fov += (atanf(exact / 0.75f) - atanf(tanHalfFovY / 0.75f)) * (2.0f * DEG_PER_RAD);
		tanHalfFovY = exact;
	}
	float scale = gameplay ? CG_GetFovUserScale() : 1.0f;
	if (scale != 1.0f)
	{
		float scaled = fov * scale;
		scaled = scaled > FOV_SCALED_MAX ? FOV_SCALED_MAX : scaled;
		float tanY = 0.75f * tanf(scaled * 0.5f / DEG_PER_RAD);
		tanHalfFovX *= tanY / tanHalfFovY;
		tanHalfFovY = tanY;
		fov = scaled;
	}
	*(float *)(cg + CG_TAN_HALF_FOV_X) = tanHalfFovX;
	*(float *)(cg + CG_TAN_HALF_FOV_Y) = tanHalfFovY;
	*(float *)(cg + CG_MAINCAM_TAN_HALF_FOV_Y) = tanHalfFovY;
	*(float *)(cg + CG_FOV_X) = fov;
}
