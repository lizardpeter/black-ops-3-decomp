// Films: the textures decoded frames go to. Source path from the PS4 builds (cinematic/cinematic_mp4.cpp), which decode and
// make textures in cinematic_mp4_orbis.cpp; the name of the PC's file is not known.

#include "cinematic/cinematic_mp4.h"

#include <string.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_resource_desc.h"

// 141363B90  cinematic (file unknown)
// Makes one of a frame's textures: one the CPU writes (staging), or one that is copied to and read by shaders.
void sub_141363B90(Mp4Image *image, unsigned int width, unsigned int height, int format, int usage)
{
	image->image.width = (unsigned short)width;
	image->image.height = (unsigned short)height;
	image->image.format = format;
	image->image.name = "Mp4Image";
	image->image.depth = 1;
	image->image.alignment = 16;
	D3D11_TEXTURE2D_DESC desc;
	desc.Width = width;
	desc.Height = height;
	desc.MipLevels = 1;
	desc.ArraySize = 1;
	desc.Format = (unsigned int)format;
	desc.SampleCount = 1;
	desc.SampleQuality = 0;
	desc.Usage = (unsigned int)usage;
	desc.MiscFlags = 0;
	if (usage == D3D11_USAGE_STAGING)
	{
		desc.BindFlags = 0;
		desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
		R_CreateTexture2DEx(&desc, nullptr, &image->texture, 0);
		return;
	}
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	desc.CPUAccessFlags = 0;
	R_CreateTexture2DEx(&desc, nullptr, &image->texture, 0);
	ComCall<int>(dx_device, DEV_CreateShaderResourceView, image->texture, nullptr, &image->image.texture);
	sub_141DD3220(image->image.texture, &desc, MEMORY_TEXTURES);
}

// 141364C90  cinematic (file unknown)
// Copies rows of pixels to a staging texture and from there to the one that is shown. A failed Map is not noticed (B0122).
void sub_141364C90(const Mp4Image *staging, Mp4Image *image, const char *pixels, size_t rowBytes, unsigned long long rows)
{
	D3D11_MAPPED_SUBRESOURCE mapped;
	ComCall<int>(dx_context, CTX_Map, staging->texture, 0u, (unsigned int)D3D11_MAP_WRITE, 0u, &mapped);
	for (unsigned int row = 0; row < rows; row++)
		memcpy((char *)mapped.pData + mapped.RowPitch * row, pixels + row * rowBytes, rowBytes);
	ComCall<void>(dx_context, CTX_Unmap, staging->texture, 0u);
	ComCall<void>(dx_context, CTX_CopyResource, image->texture, staging->texture);
}
