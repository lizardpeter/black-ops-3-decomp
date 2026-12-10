#pragma once
// Lens flares: the visibility queries drawn each frame. Source path, class and function names from the PS4 builds
// (effectscore/fx_lens_flares_manager.cpp).

#include "gfx_d3d/r_meshdata.h"

// The manager's fields are known by offset only.
enum
{
	LENS_FLARES_QUERY_MATERIAL = 0xA000,           // Material *
	LENS_FLARES_QUERY_RENDERING_MATERIAL = 0xA008, // Material *: what the queries are drawn with this frame
	LENS_FLARES_QUERY_MESH = 0xA018,               // GfxMeshData
};

// What the view gives the queries (offsets into GfxViewInfo).
enum
{
	VIEW_LENS_FLARE_SOURCES = 0x1008,    // entries of 0x34 bytes: u32 source index, two u32 instance ids, two bytes
	VIEW_LENS_FLARE_SOURCE_SIZE = 0x34,  // saying which of the two instances to query
	VIEW_LENS_FLARE_SOURCE_COUNT = 0x1414,
	VIEW_LENS_FLARE_CONSTANT = 0x398,    // a float the clearing pass gets in code constant 0x43
	VIEW_VOLUMETRIC_LIGHTS_ALPHA = 0xB0DFC,         // u16 render target ids (PS4: sceneComposition)
	VIEW_MAIN_SCENE_DEPTH_BEFORE_OIT = 0xB0DB4,
};

class FxLensFlaresManager
{
public:
	void KickOffVisibilityQueries(const char *viewInfo, char *state);
};

// The two buffers the queries count into: an object whose unordered-access view is at +8.
extern char g_totalAlphaBuffer[];   // 149F93128
extern char g_pixelCountBuffer[];   // 149F95A18
extern char *unk_1486EFEF0;         // the compute shader that clears them (its methods from +0x10)
extern const struct dvar_t *unk_1486BF690;

void DrawMesh(char *state, const char *viewInfo, const char *const *material, const GfxMeshData *mesh,
	unsigned int instanceId, unsigned int sourceIndex);
