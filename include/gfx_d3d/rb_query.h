// gfx_d3d/rb_query.h (reconstructed): how much of a light can be seen, which its corona and lens flare fade by. Names from the
// PS4 builds.
#pragma once

#include <stddef.h>

enum
{
	OCCLUSION_QUERY_COUNT = 40,
	OCCLUSION_QUERY_SIZE = 16,           // pixels: each is a square of this size
};

struct OcclusionQuery
{
	bool enabled;
	bool error;                      // the last answer can't be right: lastVisibility stays what it was
	bool isWorldPos;                 // the position is a point; otherwise it is a direction from the eye
	bool isValidPos;
	float position[3];               // +0x04
	float depthBias;                 // +0x10
	float lastVisibility;            // +0x14 0 to 1
	int localClientNum;              // +0x18
	int hitNum;                      // +0x1C
	bool issued[2];                  // +0x20 one for each of two frames, so that the answer has had time to arrive
	void *query[2];                  // +0x28 ID3D11Query
};
static_assert(offsetof(OcclusionQuery, position) == 4 && offsetof(OcclusionQuery, hitNum) == 0x1C &&
              offsetof(OcclusionQuery, query) == 0x28 && sizeof(OcclusionQuery) == 0x38, "OcclusionQuery");
extern OcclusionQuery occlusionQueryArray[OCCLUSION_QUERY_COUNT];

void RB_DrawOcclusionQuerySprite(char *state, OcclusionQuery *occlusionQuery);  // 141D6AC00
