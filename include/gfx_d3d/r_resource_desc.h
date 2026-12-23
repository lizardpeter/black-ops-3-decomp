// gfx_d3d/r_resource_desc.h: what Direct3D 11 is told when a buffer, a texture or a view of one is made.
//
// Build environment, not game source: the layouts and values are d3d11.h's and dxgiformat.h's.
#pragma once

#include <dxgi.h>  // DXGI_FORMAT_UNKNOWN and the back buffer's format

enum
{
	DXGI_FORMAT_R32G32B32A32_FLOAT = 0x2,
	DXGI_FORMAT_R16G16B16A16_SNORM = 0xD,
	DXGI_FORMAT_R32G8X24_TYPELESS = 0x13,
	DXGI_FORMAT_D32_FLOAT_S8X24_UINT = 0x14,
	DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS = 0x15,
	DXGI_FORMAT_X32_TYPELESS_G8X24_UINT = 0x16,
	DXGI_FORMAT_R10G10B10A2_TYPELESS = 0x17,
	DXGI_FORMAT_R10G10B10A2_UNORM = 0x18,
	DXGI_FORMAT_R11G11B10_FLOAT = 0x1A,
	DXGI_FORMAT_A8_UNORM = 0x41,
	DXGI_FORMAT_B8G8R8X8_UNORM = 0x58,
	DXGI_FORMAT_R8G8B8A8_TYPELESS = 0x1B,
	DXGI_FORMAT_R8G8B8A8_UNORM_SRGB = 0x1D,
	DXGI_FORMAT_R32_TYPELESS = 0x27,
	DXGI_FORMAT_D32_FLOAT = 0x28,
	DXGI_FORMAT_R32_FLOAT = 0x29,
	DXGI_FORMAT_R16_FLOAT = 0x36,
	DXGI_FORMAT_R32_UINT = 0x2A,
	DXGI_FORMAT_R24G8_TYPELESS = 0x2C,
	DXGI_FORMAT_D24_UNORM_S8_UINT = 0x2D,
	DXGI_FORMAT_R24_UNORM_X8_TYPELESS = 0x2E,
	DXGI_FORMAT_X24_TYPELESS_G8_UINT = 0x2F,
	DXGI_FORMAT_R16_TYPELESS = 0x35,
	DXGI_FORMAT_D16_UNORM = 0x37,
	DXGI_FORMAT_R16_UNORM = 0x38,
	DXGI_FORMAT_BC1_UNORM = 0x47,
	DXGI_FORMAT_BC1_UNORM_SRGB = 0x48,
	DXGI_FORMAT_BC2_UNORM = 0x4A,
	DXGI_FORMAT_BC2_UNORM_SRGB = 0x4B,
	DXGI_FORMAT_BC3_UNORM = 0x4D,
	DXGI_FORMAT_BC3_UNORM_SRGB = 0x4E,
	DXGI_FORMAT_BC4_UNORM = 0x50,
	DXGI_FORMAT_BC5_UNORM = 0x53,
	DXGI_FORMAT_BC6H_UF16 = 0x5F,
	DXGI_FORMAT_BC6H_SF16 = 0x60,
	DXGI_FORMAT_BC7_UNORM = 0x62,
	DXGI_FORMAT_BC7_UNORM_SRGB = 0x63,

	D3D11_USAGE_DEFAULT = 0,
	D3D11_USAGE_IMMUTABLE = 1,
	D3D11_USAGE_STAGING = 3,

	D3D11_CPU_ACCESS_READ = 0x20000,

	D3D11_BIND_VERTEX_BUFFER = 1,
	D3D11_BIND_INDEX_BUFFER = 2,
	D3D11_BIND_SHADER_RESOURCE = 8,
	D3D11_BIND_RENDER_TARGET = 0x20,
	D3D11_BIND_DEPTH_STENCIL = 0x40,
	D3D11_BIND_UNORDERED_ACCESS = 0x80,

	D3D11_RESOURCE_MISC_TEXTURECUBE = 4,
	D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS = 0x10,
	D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS = 0x20,
	D3D11_RESOURCE_MISC_BUFFER_STRUCTURED = 0x40,

	D3D11_SRV_DIMENSION_BUFFER = 1,
	D3D11_SRV_DIMENSION_TEXTURE2D = 4,
	D3D11_SRV_DIMENSION_TEXTURE2DARRAY = 5,
	D3D11_SRV_DIMENSION_TEXTURE3D = 8,
	D3D11_SRV_DIMENSION_TEXTURECUBE = 9,
	D3D11_SRV_DIMENSION_TEXTURECUBEARRAY = 10,
	D3D11_SRV_DIMENSION_BUFFEREX = 11,
	D3D11_BUFFEREX_SRV_FLAG_RAW = 1,

	D3D11_RTV_DIMENSION_TEXTURE2D = 4,
	D3D11_RTV_DIMENSION_TEXTURE2DARRAY = 5,
	D3D11_DSV_DIMENSION_TEXTURE2D = 3,
	D3D11_DSV_DIMENSION_TEXTURE2DARRAY = 4,

	D3D11_UAV_DIMENSION_BUFFER = 1,
	D3D11_UAV_DIMENSION_TEXTURE2D = 4,
	D3D11_UAV_DIMENSION_TEXTURE2DARRAY = 5,
	D3D11_UAV_DIMENSION_TEXTURE3D = 8,
	D3D11_BUFFER_UAV_FLAG_RAW = 1,
	D3D11_BUFFER_UAV_FLAG_COUNTER = 4,
};

struct D3D11_BOX
{
	unsigned int left, top, front, right, bottom, back;
};

struct D3D11_SUBRESOURCE_DATA
{
	const void *pSysMem;
	unsigned int SysMemPitch;
	unsigned int SysMemSlicePitch;
};

struct D3D11_TEXTURE2D_DESC
{
	unsigned int Width;
	unsigned int Height;
	unsigned int MipLevels;
	unsigned int ArraySize;
	unsigned int Format;
	unsigned int SampleCount;
	unsigned int SampleQuality;
	unsigned int Usage;
	unsigned int BindFlags;
	unsigned int CPUAccessFlags;
	unsigned int MiscFlags;
};

struct D3D11_TEXTURE3D_DESC
{
	unsigned int Width;
	unsigned int Height;
	unsigned int Depth;
	unsigned int MipLevels;
	unsigned int Format;
	unsigned int Usage;
	unsigned int BindFlags;
	unsigned int CPUAccessFlags;
	unsigned int MiscFlags;
};

struct D3D11_SHADER_RESOURCE_VIEW_DESC
{
	unsigned int Format;
	unsigned int ViewDimension;
	union
	{
		struct { unsigned int FirstElement, NumElements, Flags, unused; } Buffer;  // Flags: BUFFEREX only
		struct { unsigned int MostDetailedMip, MipLevels, FirstArraySlice, ArraySize; } Texture;  // 2D (array), 3D, cube
		struct { unsigned int MostDetailedMip, MipLevels, First2DArrayFace, NumCubes; } TextureCubeArray;
	};
};

struct D3D11_UNORDERED_ACCESS_VIEW_DESC
{
	unsigned int Format;
	unsigned int ViewDimension;
	union
	{
		struct { unsigned int FirstElement, NumElements, Flags; } Buffer;
		struct { unsigned int MipSlice, First, Size; } Texture;  // First, Size: array slices, or a 3D texture's depth
	};
};

struct D3D11_RENDER_TARGET_VIEW_DESC
{
	unsigned int Format;
	unsigned int ViewDimension;
	unsigned int MipSlice;
	unsigned int FirstArraySlice;  // 2D arrays only
	unsigned int ArraySize;
};

struct D3D11_DEPTH_STENCIL_VIEW_DESC
{
	unsigned int Format;
	unsigned int ViewDimension;
	unsigned int Flags;
	unsigned int MipSlice;
	unsigned int FirstArraySlice;  // 2D arrays only
	unsigned int ArraySize;
};

enum
{
	D3D11_QUERY_EVENT = 0,
	D3D11_QUERY_OCCLUSION = 1,
};

struct D3D11_QUERY_DESC
{
	unsigned int Query;
	unsigned int MiscFlags;
};
