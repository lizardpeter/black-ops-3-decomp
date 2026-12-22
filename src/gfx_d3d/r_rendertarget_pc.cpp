// Render targets on Direct3D 11: making, sharing and releasing one target's textures and views at one size. Source path
// from the PS4 builds, which name gfx_d3d/r_rendertarget_pc.cpp; its functions there are the Orbis file's.

#include "gfx_d3d/r_rendertarget.h"

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_image.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_resource_desc.h"

extern const GUID IID_ID3D11Texture2D;

// 141DD2020  gfx_d3d/r_rendertarget_pc.cpp
// Makes one of a target's colours the same texture as another target's. The read-write view is not shared.
void sub_141DD2020(const GfxRenderTarget *from, unsigned int fromColor, GfxRenderTarget *to, unsigned int toColor,
                   unsigned int resolution)
{
	const GfxResolutionParts *source = &from->resolutions[resolution];
	GfxResolutionParts *dest = &to->resolutions[resolution];
	dest->width = source->width;
	dest->height = source->height;
	dest->colorViews[toColor] = source->colorViews[fromColor];
	ComCall<unsigned long>(dest->colorViews[toColor], UNK_AddRef);
	void **texture = &dest->textures[(unsigned char)(toColor + RT_COLOR0)];
	*texture = source->textures[(unsigned char)(fromColor + RT_COLOR0)];
	ComCall<unsigned long>(*texture, UNK_AddRef);
	sub_141DD35D0(*texture, MEMORY_RENDER_TARGETS);
}

// 141DD20E0  gfx_d3d/r_rendertarget_pc.cpp
// Makes a target's depth the same texture as another target's. The stencil texture is not shared (B0113).
void sub_141DD20E0(const GfxRenderTarget *from, GfxRenderTarget *to, unsigned int resolution)
{
	const GfxResolutionParts *source = &from->resolutions[resolution];
	GfxResolutionParts *dest = &to->resolutions[resolution];
	to->depthFormat = from->depthFormat;
	dest->width = source->width;
	dest->height = source->height;
	for (unsigned int i = 0; i < from->slices; i++)
	{
		dest->depthViews[i] = source->depthViews[i];
		ComCall<unsigned long>(dest->depthViews[i], UNK_AddRef);
	}
	dest->textures[RT_DEPTH] = source->textures[RT_DEPTH];
	ComCall<unsigned long>(dest->textures[RT_DEPTH], UNK_AddRef);
	sub_141DD35D0(dest->textures[RT_DEPTH], MEMORY_RENDER_TARGETS);
	const unsigned int slices = from->slices;
	if (slices <= 1)
		return;
	for (unsigned int i = 0; i < slices; i++)
	{
		dest->sliceTextures[RT_DEPTH][i] = source->sliceTextures[RT_DEPTH][i];
		ComCall<unsigned long>(dest->sliceTextures[RT_DEPTH][i], UNK_AddRef);
	}
}

// 141DD2200  gfx_d3d/r_rendertarget_pc.cpp
// Makes the texture of one part of a target, and what the shaders read it through: a view of it all; for depth with
// stencil, a second view of the stencil; for depth with slices, one view per slice (per cube when it is made of
// cubes). Colour textures can also be written by the shaders. Only the first view keeps the memory statistics.
void sub_141DD2200(GfxRenderTarget *target, unsigned char part, unsigned int resolution)
{
	GfxResolutionParts *parts = &target->resolutions[resolution];
	const int format = part == RT_DEPTH ? target->depthFormat : (&target->colorFormat[0])[(int)part - RT_COLOR0];
	D3D11_TEXTURE2D_DESC desc;
	desc.Width = parts->width;
	desc.Height = parts->height;
	desc.MipLevels = 1;
	desc.ArraySize = target->slices;
	desc.SampleCount = 1;
	desc.SampleQuality = 0;
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_DEPTH_STENCIL;
	desc.CPUAccessFlags = 0;
	desc.MiscFlags = target->isCube ? D3D11_RESOURCE_MISC_TEXTURECUBE : 0;
	int viewFormat;
	int stencilFormat = DXGI_FORMAT_UNKNOWN;
	switch (format)
	{
	case DXGI_FORMAT_D32_FLOAT:
		desc.Format = DXGI_FORMAT_R32_TYPELESS;
		viewFormat = DXGI_FORMAT_R32_FLOAT;
		break;
	case DXGI_FORMAT_D16_UNORM:
		desc.Format = DXGI_FORMAT_R16_TYPELESS;
		viewFormat = DXGI_FORMAT_R16_UNORM;
		break;
	case DXGI_FORMAT_D24_UNORM_S8_UINT:
		desc.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
		viewFormat = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
		stencilFormat = DXGI_FORMAT_X24_TYPELESS_G8_UINT;
		break;
	case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
		desc.Format = DXGI_FORMAT_R32G8X24_TYPELESS;
		viewFormat = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
		stencilFormat = DXGI_FORMAT_X32_TYPELESS_G8X24_UINT;
		break;
	default:
		if (format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)
			desc.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;
		else if (format == DXGI_FORMAT_R10G10B10A2_UNORM)
			desc.Format = DXGI_FORMAT_R10G10B10A2_TYPELESS;
		else
			desc.Format = (unsigned int)format;
		viewFormat = format;
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET | D3D11_BIND_UNORDERED_ACCESS;
		break;
	}
	void *texture;
	R_CreateTexture2DEx(&desc, nullptr, &texture, !(target->flags & RENDER_TARGET_NO_GPU_TRANSFER));

	D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc;
	viewDesc.Format = (unsigned int)viewFormat;
	viewDesc.Texture.MostDetailedMip = 0;
	viewDesc.Texture.MipLevels = 0xFFFFFFFF;
	viewDesc.Texture.FirstArraySlice = 0;
	viewDesc.Texture.ArraySize = 0;
	if (target->slices == 1)
	{
		viewDesc.ViewDimension = target->isCube ? D3D11_SRV_DIMENSION_TEXTURECUBE : D3D11_SRV_DIMENSION_TEXTURE2D;
	}
	else if (target->isCube)
	{
		viewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBEARRAY;
		viewDesc.TextureCubeArray.NumCubes = (unsigned int)target->slices / CUBE_FACES;
	}
	else
	{
		viewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
		viewDesc.Texture.ArraySize = target->slices;
	}
	ComCall<int>(dx_device, DEV_CreateShaderResourceView, texture, &viewDesc, &parts->textures[part]);
	sub_141DD3220(parts->textures[part], &desc, MEMORY_RENDER_TARGETS);
	if (stencilFormat != DXGI_FORMAT_UNKNOWN && part == RT_DEPTH)
	{
		D3D11_SHADER_RESOURCE_VIEW_DESC stencilDesc = viewDesc;
		stencilDesc.Format = (unsigned int)stencilFormat;
		ComCall<int>(dx_device, DEV_CreateShaderResourceView, texture, &stencilDesc, &parts->textures[RT_STENCIL]);
	}
	if (target->slices > 1 && part == RT_DEPTH)
	{
		D3D11_SHADER_RESOURCE_VIEW_DESC sliceDesc = viewDesc;
		sliceDesc.Texture.ArraySize = 1;
		const unsigned int count = target->isCube ? (unsigned int)target->slices / CUBE_FACES : target->slices;
		for (unsigned int i = 0; i < count; i++)
		{
			sliceDesc.Texture.FirstArraySlice = target->isCube ? i * CUBE_FACES : i;
			ComCall<int>(dx_device, DEV_CreateShaderResourceView, texture, &sliceDesc,
			             &parts->sliceTextures[RT_DEPTH][i]);
		}
	}
	ComCall<unsigned long>(texture, UNK_Release);
}

// 141DD24F0  gfx_d3d/r_rendertarget_pc.cpp
// Makes one of a target's colours: its texture, the views it is drawn into, and its read-write view. The first colour
// of a target with 2 to 7 slices gets a view per slice, in the places of the other colours' views; anything else gets
// one view, of the first slice. sRGB (and R10G10B10A2 with its flag) is written as 32-bit integers.
void sub_141DD24F0(GfxRenderTarget *target, int color, unsigned int resolution)
{
	const unsigned char part = (unsigned char)(color + RT_COLOR0);
	sub_141DD2200(target, part, resolution);
	const int format = target->colorFormat[color];
	GfxResolutionParts *parts = &target->resolutions[resolution];
	void *texture = nullptr;
	ComCall<void>(parts->textures[part], VIEW_GetResource, &texture);
	D3D11_RENDER_TARGET_VIEW_DESC viewDesc = {};
	viewDesc.Format = (unsigned int)format;
	if (target->slices >= 2 && target->slices <= 7 && color == 0)
	{
		for (unsigned int i = 0; i < target->slices; i++)
		{
			viewDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
			viewDesc.FirstArraySlice = i;
			viewDesc.ArraySize = 1;
			ComCall<int>(dx_device, DEV_CreateRenderTargetView, texture, &viewDesc, &parts->colorViews[i]);
		}
	}
	else
	{
		viewDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
		ComCall<int>(dx_device, DEV_CreateRenderTargetView, texture, &viewDesc, &parts->colorViews[color]);
	}
	D3D11_UNORDERED_ACCESS_VIEW_DESC rwDesc;
	rwDesc.Format = (unsigned int)format;
	if (format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ||
	    (format == DXGI_FORMAT_R10G10B10A2_UNORM && (target->flags & RENDER_TARGET_UINT_WRITES)))
		rwDesc.Format = DXGI_FORMAT_R32_UINT;
	rwDesc.Texture.MipSlice = 0;
	rwDesc.Texture.First = 0;
	rwDesc.Texture.Size = 0;
	if (target->slices == 1)
	{
		rwDesc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
	}
	else
	{
		rwDesc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2DARRAY;
		rwDesc.Texture.Size = target->slices;
	}
	ComCall<int>(dx_device, DEV_CreateUnorderedAccessView, texture, &rwDesc, &parts->rwTextures[part]);
	ComCall<unsigned long>(texture, UNK_Release);
}

// 141DD26A0  gfx_d3d/r_rendertarget_pc.cpp
// Makes a target's depth: its texture and the views it is drawn into, one per slice.
void sub_141DD26A0(GfxRenderTarget *target, unsigned int resolution)
{
	sub_141DD2200(target, RT_DEPTH, resolution);
	GfxResolutionParts *parts = &target->resolutions[resolution];
	void *texture = nullptr;
	ComCall<void>(parts->textures[RT_DEPTH], VIEW_GetResource, &texture);
	D3D11_DEPTH_STENCIL_VIEW_DESC viewDesc = {};
	viewDesc.Format = (unsigned int)target->depthFormat;
	if (target->slices == 1)
	{
		viewDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
		ComCall<int>(dx_device, DEV_CreateDepthStencilView, texture, &viewDesc, parts->depthViews);
	}
	else
	{
		for (unsigned int i = 0; i < target->slices; i++)
		{
			viewDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
			viewDesc.FirstArraySlice = i;
			viewDesc.ArraySize = 1;
			ComCall<int>(dx_device, DEV_CreateDepthStencilView, texture, &viewDesc, &parts->depthViews[i]);
		}
	}
	ComCall<unsigned long>(texture, UNK_Release);
}

// 141DD27B0  gfx_d3d/r_rendertarget_pc.cpp
// Makes the target that is the swap chain's back buffer, with a depth buffer of its own unless 143B1F343 is set. The
// depth buffer is D24S8, though the target's depth format says typeless. GetBuffer's result is not looked at.
void sub_141DD27B0(GfxRenderTarget *target)
{
	GfxResolutionParts *parts = &target->resolutions[0];
	target->isCube = 0;
	target->slices = 1;
	target->baseWidth = (unsigned short)vidConfig_displayWidth;
	target->baseHeight = (unsigned short)vidConfig_displayHeight;
	target->colorFormat[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
	target->depthFormat = DXGI_FORMAT_R24G8_TYPELESS;
	parts->width = (unsigned short)vidConfig_displayWidth;
	parts->height = (unsigned short)vidConfig_displayHeight;
	if (dx_backBuffer)
		ComCall<unsigned long>(dx_backBuffer, UNK_Release);
	dx_backBuffer = nullptr;
	ComCall<HRESULT>(dx_swapChain, SWAPCHAIN_GetBuffer, 0u, &IID_ID3D11Texture2D, &dx_backBuffer);
	D3D11_TEXTURE2D_DESC backBufferDesc;
	ComCall<void>(dx_backBuffer, TEXTURE2D_GetDesc, &backBufferDesc);
	if (!parts->depthViews)
	{
		for (unsigned int i = 0; i < RESOLUTION_COUNT; i++)
		{
			target->resolutions[i].depthViews = &target->resolutions[i].depthView;
			target->resolutions[i].depthView = nullptr;
			target->resolutions[i].depthViewCount = 1;
		}
	}
	sub_141D6E5F0(dx_backBuffer, 0);
	ComCall<int>(dx_device, DEV_CreateShaderResourceView, dx_backBuffer, (const void *)nullptr,
	             &parts->textures[RT_COLOR0]);
	sub_141DD3220(parts->textures[RT_COLOR0], &backBufferDesc, MEMORY_RENDER_TARGETS);
	ComCall<int>(dx_device, DEV_CreateRenderTargetView, dx_backBuffer, (const void *)nullptr, &parts->colorViews[0]);
	target->numColorRenderTargets = 1;
	if (unk_143B1F343)
		return;
	D3D11_TEXTURE2D_DESC desc;
	desc.Width = (unsigned int)vidConfig_displayWidth;
	desc.Height = (unsigned int)vidConfig_displayHeight;
	desc.MipLevels = 1;
	desc.ArraySize = 1;
	desc.Format = DXGI_FORMAT_R24G8_TYPELESS;
	desc.SampleCount = 1;
	desc.SampleQuality = 0;
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
	desc.CPUAccessFlags = 0;
	desc.MiscFlags = 0;
	void *texture;
	R_CreateTexture2DEx(&desc, nullptr, &texture, 1);
	D3D11_DEPTH_STENCIL_VIEW_DESC viewDesc = {};
	viewDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	viewDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
	ComCall<int>(dx_device, DEV_CreateDepthStencilView, texture, &viewDesc, parts->depthViews);
	sub_141DD3220(parts->depthViews[0], &desc, MEMORY_RENDER_TARGETS);
	ComCall<unsigned long>(texture, UNK_Release);
}

static void ReleaseView(void **view)
{
	if (!*view)
		return;
	ComCall<unsigned long>(*view, UNK_Release);
	*view = nullptr;
}

// 141DD2C80  gfx_d3d/r_rendertarget_pc.cpp
// Releases a target's textures and views at one size, and marks that size as not made. PS4:
// R_ShutDownSingleRenderTargetPart, by its parameters and callers.
void R_ShutDownSingleRenderTargetPart(GfxRenderTarget *target, unsigned int resolution)
{
	GfxResolutionParts *parts = &target->resolutions[resolution];
	if (!parts->width)
		return;
	for (unsigned int i = 0; i < RENDER_TARGET_COLOR_MAX; i++)
		ReleaseView(&parts->colorViews[i]);
	for (unsigned int i = 0; i < parts->depthViewCount; i++)
		ReleaseView(&parts->depthViews[i]);
	for (unsigned int i = 0; i < RENDER_TARGET_PART_COUNT; i++)
	{
		if (parts->textures[i] && i != RT_STENCIL)
			sub_141DD3730(parts->textures[i], MEMORY_RENDER_TARGETS);
		ReleaseView(&parts->textures[i]);
	}
	for (unsigned int i = 0; i < RENDER_TARGET_PART_COUNT; i++)
		ReleaseView(&parts->rwTextures[i]);
	for (unsigned int i = 0; i < RENDER_TARGET_PART_COUNT; i++)
	{
		void **slices = parts->sliceTextures[i];
		if (!slices)
			continue;
		const unsigned int count = target->isCube ? (unsigned int)target->slices / CUBE_FACES : target->slices;
		for (unsigned int slice = 0; slice < count; slice++)
		{
			ComCall<unsigned long>(slices[slice], UNK_Release);
			slices[slice] = nullptr;
		}
	}
	parts->width = 0;
	parts->height = 0;
	parts->cleared = 0;
}
