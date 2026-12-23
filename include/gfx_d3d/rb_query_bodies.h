// gfx_d3d/rb_query_bodies.h (reconstructed): the body of RB_DrawOcclusionQuerySprite, with the one call to the device in a class,
// `Device`: Direct3D's in src/gfx_d3d/rb_query.cpp, Vulkan's in enhanced/gfx_vk/layer_backend.cpp. File name descriptive.
//
//   static void BeginQuery(void *query);        from here to sub_141D452C0, pixels that pass the depth test are counted
#pragma once

#include <math.h>
#include <windows.h>

#include "gfx_d3d/r_fence.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_state.h"
#include "gfx_d3d/rb_query.h"
#include "gfx_d3d/rb_shade.h"

extern const char *unk_1486EFB48;      // the material the square is drawn with: depth test only
extern int unk_1486F0DA0;              // counts the frames the back end draws

void sub_141D6BA10(char *state, const char *material, unsigned char techniqueType);  // RB_BeginSurface: ends what is in tess first
void sub_141D45470(char *state);
// Adds a square of a size in pixels around a point or in a direction
void sub_141D6A6F0(char *state, const float *position, unsigned char isWorldPos, float width, float height, unsigned int color,
	float depthBias);

namespace query
{
enum
{
	STATE_VIEW_PARMS = 0x22B0,
	VIEW_PROJECTION_MATRIX = 0xC0,     // float[4][4]: a row for each of x, y, z and 1
};

// The part of the square around a direction that is on the screen, 0 to 1.
inline float VisibleOnScreen(const char *state, const float *direction)
{
	const float *m = (const float *)(*(const char *const *)(state + STATE_VIEW_PARMS) + VIEW_PROJECTION_MATRIX);
	const float x = direction[0], y = direction[1], z = direction[2];
	const float w = x * m[3] + y * m[7] + z * m[11];
	if (0.0f >= w)
		return 0.0f;
	const int width = vidConfig_displayWidth, height = vidConfig_displayHeight;
	const int left = (int)floorf((((y * m[4] + x * m[0] + z * m[8]) / w + 1.0f) * (float)width - 16.0f) * 0.5f + 0.5f);
	const int top = (int)floorf((((x * m[1] + y * m[5] + z * m[9]) / w + 1.0f) * (float)height - 16.0f) * 0.5f + 0.5f);
	const int x0 = left >= 0 ? left : 0, x1 = left + OCCLUSION_QUERY_SIZE <= width ? left + OCCLUSION_QUERY_SIZE : width;
	const int y0 = top >= 0 ? top : 0, y1 = top + OCCLUSION_QUERY_SIZE <= height ? top + OCCLUSION_QUERY_SIZE : height;
	if (x1 <= x0 || y1 <= y0)
		return 0.0f;
	return (float)((y1 - y0) * (x1 - x0)) * (1.0f / 256.0f);
}

// How much of the square passed, 0 to 1, from the answer to the query of two frames ago, waiting for it if it has to. Every
// pixel for an answer that is an error.
inline float ReadVisibility(OcclusionQuery *occlusionQuery, int frame)
{
	void *hwQuery = occlusionQuery->query[frame];
	unsigned long long answer;
	int hr;
	while ((hr = sub_141D45380(hwQuery, &answer, sizeof(answer))) == 1)  // S_FALSE
		Sleep(0);
	const unsigned int hits = hr < 0 ? 0xFFFFFFFF : (unsigned int)answer;
	if (hits > OCCLUSION_QUERY_SIZE * OCCLUSION_QUERY_SIZE)
		occlusionQuery->error = true;
	const float visibility = (float)hits * (1.0f / 256.0f);
	return 1.0f - visibility < 0.0f ? 1.0f : visibility;
}

template <typename Device>
inline void DrawSprite(char *state, OcclusionQuery *occlusionQuery)
{
	if (!occlusionQuery->isValidPos)
		return;
	const int frame = unk_1486F0DA0 % 2;
	if (!occlusionQuery->query[frame])
	{
		const float visibility = VisibleOnScreen(state, occlusionQuery->position);
		occlusionQuery->lastVisibility = visibility;
		if (visibility != 0.0f)
			occlusionQuery->hitNum = 0;
		return;
	}
	sub_141D6BA10(state, unk_1486EFB48, TECHNIQUE_UNLIT);
	sub_141D45470(state);
	sub_141D6A6F0(state, occlusionQuery->position, occlusionQuery->isWorldPos, 16.0f, 16.0f, 0xFF000000, occlusionQuery->depthBias);
	const float visibility = occlusionQuery->issued[frame] ? ReadVisibility(occlusionQuery, frame) : 0.0f;
	if (!occlusionQuery->error)
		occlusionQuery->lastVisibility = visibility;
	occlusionQuery->error = false;
	Device::BeginQuery(occlusionQuery->query[frame]);
	RB_EndTessSurface(state);
	sub_141D452C0(occlusionQuery->query[frame]);
	occlusionQuery->issued[frame] = true;
}
}
