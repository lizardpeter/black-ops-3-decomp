// The glyph cache's texture. Source path from the PS4 builds, whose FontCache_* functions are in this file.

#include <string.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_startup.h"
#include "universal/sys_critsect.h"

// 141D9C510  gfx_d3d/r_fontcache.cpp
// Once a frame: brings the texture up to date with the glyphs drawn since. All of the CPU's copy goes to the staging texture,
// whatever changed and whatever the row pitch it was mapped with (B0120), then each changed part from there.
void sub_141D9C510()
{
	ScopedCriticalSection changedLock;
	ScopedCriticalSection_Construct(&changedLock, CRITSECT_GLYPHS_CHANGED, SCOPED_CRITSECT_NORMAL);
	if (unk_150446E7C != 0)
	{
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
		D3D11_MAPPED_SUBRESOURCE mapped;
		ComCall<int>(dx_context, CTX_Map, unk_150446E80, 0u, (unsigned int)D3D11_MAP_WRITE, 0u, &mapped);
		memcpy(mapped.pData, unk_150042D60, sizeof(unk_150042D60));
		ComCall<void>(dx_context, CTX_Unmap, unk_150446E80, 0u);
		void *texture;
		ComCall<void>(unk_1486EFAE8->texture, VIEW_GetResource, &texture);
		for (int i = 0; i < unk_150446E7C; i++)
		{
			const D3D11_BOX *box = &unk_150446E90[i];
			if (box->left < box->right && box->top < box->bottom && box->front < box->back)
				ComCall<void>(dx_context, CTX_CopySubresourceRegion, texture, 0u, box->left, box->top, 0u, unk_150446E80, 0u, box);
		}
		ComCall<unsigned long>(texture, UNK_Release);
		unk_150446E7C = 0;
		ScopedCriticalSection_Destruct(&lock);
	}
	ScopedCriticalSection_Destruct(&changedLock);
}
