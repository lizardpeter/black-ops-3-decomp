// gfx_d3d/r_image_bodies.h (reconstructed): the part of 141D6F310 that Direct3D and Vulkan share. File name descriptive.
#pragma once

#include "gfx_d3d/r_image.h"
#include "gfx_d3d/r_resource_desc.h"
#include "universal/dvar.h"

namespace cubes
{
// The first mip level to load: the dvar's, or the last there is.
inline int FirstLevel(const GfxImage *image)
{
	const int last = image->levelCount - 1, wanted = Dvar_GetInt(unk_1486BF5C8);
	return last >= wanted ? wanted : last;
}

inline unsigned int LevelSize(const GfxImage *image, int level)
{
	const unsigned int size = (unsigned int)image->width >> (level & 31);
	return size > 1 ? size : 1;
}

// Where each level of each face is, levels first
inline void Describe(const GfxImage *image, int first, D3D11_SUBRESOURCE_DATA *at)
{
	const unsigned int faceCount = image->depth * 6u;
	for (unsigned int face = 0; face < faceCount; face++)
	{
		for (int level = first; level != image->levelCount; level++, at++)
		{
			unsigned int blockWidth, blockHeight;
			at->pSysMem = image->pixels + (unsigned int)sub_141DA6E80(image, (unsigned int)level, (int)face);
			at->SysMemPitch = (unsigned int)sub_141DA6D40((int)LevelSize(image, level), 1, image->format, &blockWidth, &blockHeight);
			at->SysMemSlicePitch = 0;
		}
	}
}
}
