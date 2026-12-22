// Queries: how the CPU learns how far the GPU has got. The original's names and source file are not known.

#include "gfx_d3d/r_fence.h"

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "universal/sys_critsect.h"

// 141D452C0  gfx_d3d (file unknown)
// Ends a query on the immediate context.
void sub_141D452C0(void *query)
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	ComCall<void>(dx_context, CTX_End, query);
	ScopedCriticalSection_Destruct(&lock);
}

// 141D45380  gfx_d3d (file unknown)
// Asks for a query's result: S_OK, S_FALSE when the GPU is not there yet, or an error. The query is also asked for its
// result's size, which is not used.
int sub_141D45380(void *query, void *data, unsigned int size)
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	ComCall<unsigned int>(query, ASYNC_GetDataSize);
	const int hr = ComCall<int>(dx_context, CTX_GetData, query, data, size, 0u);
	ScopedCriticalSection_Destruct(&lock);
	return hr;
}

// 141393620  gfx_d3d (file unknown)
// Puts the next of the eight fences into the GPU's work and returns it through `fence`.
void sub_141393620(void *context, void **fence)
{
	*fence = unk_1486F0F18[unk_1486F0F58];
	unk_1486F0F58 = (unk_1486F0F58 + 1) & (GPU_FENCE_COUNT - 1);
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	ComCall<void>(context, CTX_End, *fence);
	ScopedCriticalSection_Destruct(&lock);
}

// 141361CA0  gfx_d3d (file unknown)
// Whether the GPU has yet to reach a fence. An error counts as yet to; no fence as reached.
int sub_141361CA0(void *context, void *const *fence)
{
	if (!*fence)
		return 0;
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	int reached;
	const int hr = ComCall<int>(context, CTX_GetData, *fence, &reached, (unsigned int)sizeof(reached), 0u);
	const int waiting = hr != 0 || reached == 0;
	ScopedCriticalSection_Destruct(&lock);
	return waiting;
}
