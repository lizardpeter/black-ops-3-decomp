// universal/surfaceflags.cpp (Microsoft Store build)
#include "universal/q_shared.h"
#include "universal/surfaceflags.h"

// The name and surface flags are the fields read by Com_SurfaceTypeFromName.
// The PS4 beta symbols identify the table as infoParms.
struct SurfaceParm
{
	const char *name;
	unsigned int unk08;
	unsigned int surfaceFlags;
	unsigned int unk10[2];
};
static_assert(sizeof(SurfaceParm) == 0x18, "surface parameter stride");
extern const SurfaceParm infoParms[39];

// 1423B4FA0  Unlike the PS4 beta, the Store build treats an unknown name as the default surface.
int Com_SurfaceTypeFromName(const char *name)
{
	if (!name || !I_stricmp(name, "default"))
		return 0;

	for (const SurfaceParm &parm : infoParms)
	{
		if (!I_stricmp(name, parm.name))
			return (parm.surfaceFlags >> 20) & 63;
	}
	return 0;
}

// 1423B5100  Friction multiplier used by collide_vehicle_wheels.
float Com_SurfaceFrictionScale(int typeIndex)
{
	switch (typeIndex)
	{
	case 6:  // dirt
	case 10: // grass
	case 11: // gravel
		return 0.9f;
	case 12: // ice
		return 0.75f;
	case 14: // mud
	case 19: // snow
		return 0.8f;
	default:
		return 1.0f;
	}
}
