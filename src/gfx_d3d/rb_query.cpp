// Occlusion queries: how much of a light can be seen. Source path and names from the PS4 builds (gfx_d3d/rb_query.cpp).

#include "gfx_d3d/rb_query.h"

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/rb_query_bodies.h"
#include "universal/sys_critsect.h"

struct Direct3DQuery
{
	static void BeginQuery(void *query)
	{
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
		ComCall<void>(dx_context, CTX_Begin, query);
		ScopedCriticalSection_Destruct(&lock);
	}
};

// 141D6AC00  gfx_d3d/rb_query.cpp
// Draws a light's square of 16 by 16 pixels, counting those that pass the depth test, and takes the answer from two frames
// ago for how much of the light can be seen. Without a query it goes by the part of the square that is on the screen.
void RB_DrawOcclusionQuerySprite(char *state, OcclusionQuery *occlusionQuery)
{
	query::DrawSprite<Direct3DQuery>(state, occlusionQuery);
}
