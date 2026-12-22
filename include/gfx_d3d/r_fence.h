// gfx_d3d/r_fence.h (reconstructed): how the CPU learns how far the GPU has got. File name descriptive.
#pragma once

enum
{
	GPU_FENCE_COUNT = 8,
};
extern void *unk_1486F0F18[GPU_FENCE_COUNT];  // ID3D11Query: events
extern unsigned int unk_1486F0F58;            // the next to use

void sub_141D452C0(void *query);
int sub_141D45380(void *query, void *data, unsigned int size);
void sub_141393620(void *context, void **fence);
int sub_141361CA0(void *context, void *const *fence);
