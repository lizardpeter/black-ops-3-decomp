// P0015: the FOV setting goes down to 60, MW2019's minimum (B0021).
//
// cg_fov_default is the player's field of view, already in MW2019's unit (the horizontal FOV at 16:9, docs/fov.md),
// default 80 like MW2019's, but registered with the range 65-120. The enhanced build allows 60-120, MW2019's range;
// everything else Dvar_Init does is unchanged. The settings menu's slider is Lua in the game's fastfiles and keeps its
// own range; 60-64 can be set in config.ini ("FOV") or the console.
//
// P0102: the default is 81 instead of 80. Times the scale of 1.6 that is 120 degrees at 16:9 (119.7), what BO2's 65 x 1.6 gives
// (119.3): BO2's 65 is the FOV at 4:3, which is 80.2 here (docs/fov.md).
//
// P0051: also registers cg_fovUserScale (default 1.6, 0.2-2), BO2's cg_fovScale: the gameplay view's FOV, in hip
// fire and aimed down sights alike, is multiplied by it (enhanced/cgame/cg_camera.cpp). The game's own cg_fovScale
// can't be used: 14095AE50 resets it to 1.0 or 0.75 as a mode preset whenever the mode changes, and nothing reads it.
//
// P0052: also registers ui_showBuildNumber (default false): the menus' version number is drawn only when it is set
// (enhanced/ui/ui_main.cpp).
//
// P0101: Dvar_ForEachName gives the console every dvar with a known name.

#include "universal/dvar.h"

void Dvar_Init()
{
	byte_158835226 = 1;
	dword_1599E7624 = 0;
	r_cmdbuf_worker = Dvar_RegisterBool(Dvar_GenerateHash("r_cmdbuf_worker"), "r_cmdbuf_worker", false, 0x4400,
	                                    "Process command buffer in a separate thread", false);
	snd_losOcclusion = Dvar_RegisterBool(Dvar_GenerateHash("snd_losOcclusion"), "snd_losOcclusion", true, 0x4400,
	                                     "occlusion based off of LOS", false);
	// P0015: the minimum was 65; P0102: the default was 80
	cg_fov_default = Dvar_RegisterFloat(Dvar_GenerateHash("cg_fov_default"), "cg_fov_default", 81.0f, 60.0f, 120.0f,
	                                    0x4400, "User default field of view angle in degrees", false);
	// P0051
	cg_fovUserScale = Dvar_RegisterFloat(Dvar_GenerateHash("cg_fovUserScale"), "cg_fovUserScale", 1.6f, 0.2f, 2.0f,
	                                     0x4400, "Multiplies the field of view, aimed down sights too (BO2's cg_fovScale)",
	                                     false);
	cg_fov_default_thirdperson =
		Dvar_RegisterFloat(Dvar_GenerateHash("cg_fov_default_thirdperson"), "cg_fov_default_thirdperson", 40.0f, 1.0f,
	                       160.0f, 0x4400, "User default 3rd person field of view angle in degrees", false);
	cg_chatHeight = Dvar_RegisterInt(Dvar_GenerateHash("cg_chatHeight"), "cg_chatHeight", 0, 0, 8, 0x4400,
	                                 "The font height of a chat message", false);
	sv_cheats = Dvar_RegisterBool(0xF70E34E1, "", false, 0x84, "", false);              // sv_cheats
	Dvar_RegisterBool(0xBFA02692, "", false, 0x1000, "", false);                       // allClientDvarsEnabled
	// P0052
	ui_showBuildNumber = Dvar_RegisterBool(Dvar_GenerateHash("ui_showBuildNumber"), "ui_showBuildNumber", false, 0,
	                                       "Draw the version number in the top right of the menus", false);
	Dvar_AddCommands();
}

const dvar_t *cg_fovUserScale;

// The FOV user scale, 1 until cg_fovUserScale is registered (MW2019's CG_View_GetFovUserScale)
float CG_GetFovUserScale()
{
	return cg_fovUserScale ? Dvar_GetFloat(cg_fovUserScale) : 1.0f;
}

// ---- P0101: the console's completion ------------------------------------------------------------------------------
namespace
{
struct DvarName
{
	unsigned int hash;
	const char *name;
};

// By hash. The Store build registers these without their names.
const DvarName kDvarNames[] = {
#include "dvar_names.inc"
};

const char *NameOfHash(unsigned int hash)
{
	int low = 0, high = sizeof(kDvarNames) / sizeof(kDvarNames[0]) - 1;
	while (low <= high)
	{
		const int middle = (low + high) / 2;
		if (kDvarNames[middle].hash == hash)
			return kDvarNames[middle].name;
		if (kDvarNames[middle].hash < hash)
			low = middle + 1;
		else
			high = middle - 1;
	}
	return nullptr;
}
}  // namespace

// Every dvar that has a name, its own or a known one, where the original has only those on the console's list. One whose
// name isn't known is left out instead of being offered as a number; typing its name still finds it.
void Dvar_ForEachName(int localClientNum, void (*callback)(int localClientNum, const char *name))
{
	for (int i = 0; i < s_dvarCount; i++)
	{
		const dvar_t *dvar = &s_dvarPool[i];
		if ((com_sessionModeState & 0xF) == 3 && dvar->type == DVAR_TYPE_SESSIONMODE_BASE_DVAR)
			continue;
		if (dvar->flags & DVAR_NOT_LISTED)
			continue;
		const char *name = dvar->debugName && dvar->debugName[0] ? dvar->debugName : NameOfHash(dvar->name);
		if (name)
			callback(localClientNum, name);
	}
}
