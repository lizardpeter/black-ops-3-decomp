// Buffers and read-write textures the shaders use. Source path and names from the PS4 builds (gfx_d3d/r_buffers.cpp).

#include "gfx_d3d/r_buffers.h"

#include <string.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_fence.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_resource_desc.h"
#include "universal/sys_critsect.h"

// 141D7E870  gfx_d3d/r_buffers.cpp
// Makes a buffer of `count` elements and the views asked for. Without the constant-buffer flag the shaders can read
// it, and with GFX_BUFFER_READ_WRITE alone among the low flags (or with only the raw or higher ones) write it. A raw
// buffer's views are of 32-bit words but still say `count` elements, whatever the stride. What the view creations
// return is not looked at. PS4: R_CreateGfxBuffer, with a name as a last parameter.
void R_CreateGfxBuffer(GfxBuffer *buffer, unsigned int flags, const void *data, int stride, int count,
                       bool readWrite, bool shaderRead)
{
	void *resource;
	void *rwView = nullptr;
	void *view = nullptr;
	D3D11_BUFFER_DESC desc;
	desc.CPUAccessFlags = 0;
	desc.MiscFlags = 0;
	if (flags & GFX_BUFFER_CONSTANT)
	{
		desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	}
	else
	{
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		if ((flags & (GFX_BUFFER_DYNAMIC | GFX_BUFFER_IMMUTABLE | GFX_BUFFER_NO_WRITE_BIND | GFX_BUFFER_READ_WRITE)) ==
		    GFX_BUFFER_READ_WRITE)
			desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
		if (flags & GFX_BUFFER_RAW)
			desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
		else if (flags & GFX_BUFFER_INDIRECT)
			desc.MiscFlags = D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS;
		else
			desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
	}
	const int size = stride * count;
	desc.ByteWidth = (unsigned int)size;
	desc.StructureByteStride = (unsigned int)stride;
	if (flags & GFX_BUFFER_IMMUTABLE)
	{
		desc.Usage = D3D11_USAGE_IMMUTABLE;
		D3D11_SUBRESOURCE_DATA init;
		init.pSysMem = data;
		init.SysMemPitch = 0;
		init.SysMemSlicePitch = 0;
		R_CreateBufferEx(&desc, &init, &resource, 0);
	}
	else
	{
		int amdTransfer = 0;
		if (flags & GFX_BUFFER_DYNAMIC)
		{
			desc.Usage = D3D11_USAGE_DYNAMIC;
			desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
		}
		else
		{
			desc.Usage = D3D11_USAGE_DEFAULT;
			amdTransfer = readWrite && !(flags & GFX_BUFFER_NO_GPU_TRANSFER);
		}
		R_CreateBufferEx(&desc, nullptr, &resource, amdTransfer);
	}
	sub_141DD34C0(resource, &desc, MEMORY_BUFFERS);
	if (readWrite)
	{
		D3D11_UNORDERED_ACCESS_VIEW_DESC viewDesc;
		viewDesc.Format = DXGI_FORMAT_UNKNOWN;
		viewDesc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
		viewDesc.Buffer.FirstElement = 0;
		viewDesc.Buffer.NumElements = (unsigned int)count;
		viewDesc.Buffer.Flags = 0;
		if (flags & GFX_BUFFER_INDIRECT)
		{
			viewDesc.Format = DXGI_FORMAT_R32_UINT;
		}
		else if (flags & GFX_BUFFER_COUNTER)
		{
			viewDesc.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_COUNTER;
		}
		else if (flags & GFX_BUFFER_RAW)
		{
			viewDesc.Format = DXGI_FORMAT_R32_TYPELESS;
			viewDesc.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;
		}
		ComCall<int>(dx_device, DEV_CreateUnorderedAccessView, resource, &viewDesc, &rwView);
	}
	if (shaderRead)
	{
		D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc;
		viewDesc.Buffer.FirstElement = 0;
		viewDesc.Buffer.NumElements = (unsigned int)count;
		viewDesc.Buffer.Flags = 0;
		viewDesc.Buffer.unused = 0;
		if (flags & GFX_BUFFER_RAW)
		{
			viewDesc.Format = DXGI_FORMAT_R32_TYPELESS;
			viewDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
			viewDesc.Buffer.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;
		}
		else
		{
			viewDesc.Format = flags & GFX_BUFFER_INDIRECT ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_UNKNOWN;
			viewDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
		}
		ComCall<int>(dx_device, DEV_CreateShaderResourceView, resource, &viewDesc, &view);
	}
	buffer->buffer = resource;
	buffer->rwView = rwView;
	buffer->view = view;
	buffer->data = data;
	buffer->size = size;
}

// 141D7EB40  gfx_d3d/r_buffers.cpp
// Drops one reference to a buffer and to its views. The fields are cleared only when the memory statistics hold no
// other reference to the buffer. PS4: R_ReleaseGfxBuffer (empty there).
void R_ReleaseGfxBuffer(GfxBuffer *buffer)
{
	if (!buffer->buffer)
		return;
	const int references = sub_141DD3730(buffer->buffer, MEMORY_BUFFERS);
	if (buffer->rwView)
		ComCall<unsigned long>(buffer->rwView, UNK_Release);
	if (buffer->view)
		ComCall<unsigned long>(buffer->view, UNK_Release);
	if (buffer->buffer)
		ComCall<unsigned long>(buffer->buffer, UNK_Release);
	if (references == 0)
	{
		buffer->buffer = nullptr;
		buffer->rwView = nullptr;
		buffer->view = nullptr;
		buffer->data = nullptr;
		buffer->size = 0;
	}
}

// 141D7EBE0  gfx_d3d/r_buffers.cpp
// The same, with the views released some frames later (141DA5310), when the GPU is done with them; the buffer itself
// is released now (its views hold it).
void sub_141D7EBE0(GfxBuffer *buffer)
{
	if (!buffer->buffer)
		return;
	const int references = sub_141DD3730(buffer->buffer, MEMORY_BUFFERS);
	if (buffer->rwView)
		sub_141DA5310(buffer->rwView, 0);
	if (buffer->view)
		sub_141DA5310(buffer->view, 0);
	if (buffer->buffer)
		ComCall<unsigned long>(buffer->buffer, UNK_Release);
	if (references == 0)
	{
		buffer->buffer = nullptr;
		buffer->rwView = nullptr;
		buffer->view = nullptr;
		buffer->data = nullptr;
		buffer->size = 0;
	}
}

// 141D7EC90  gfx_d3d/r_buffers.cpp
// Replaces a dynamic buffer's contents, on the immediate context. Map's result is not looked at.
void sub_141D7EC90(GfxBuffer *buffer, const void *data, unsigned int size)
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	D3D11_MAPPED_SUBRESOURCE mapped;
	ComCall<int>(dx_context, CTX_Map, buffer->buffer, 0u, (unsigned int)D3D11_MAP_WRITE_DISCARD, 0u, &mapped);
	memcpy(mapped.pData, data, size);
	ComCall<void>(dx_context, CTX_Unmap, buffer->buffer, 0u);
	ScopedCriticalSection_Destruct(&lock);
}

// 141D7EDA0  gfx_d3d/r_buffers.cpp
// Maps a dynamic buffer for writing on a context, dropping its contents, and returns the memory; the caller unmaps
// it. Only the immediate context needs the lock.
void *sub_141D7EDA0(GfxBuffer *buffer, void *context)
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT,
	                                context != dx_context ? SCOPED_CRITSECT_DISABLED : SCOPED_CRITSECT_NORMAL);
	D3D11_MAPPED_SUBRESOURCE mapped;
	ComCall<int>(context, CTX_Map, buffer->buffer, 0u, (unsigned int)D3D11_MAP_WRITE_DISCARD, 0u, &mapped);
	ScopedCriticalSection_Destruct(&lock);
	return mapped.pData;
}

// 141D7F020  gfx_d3d/r_buffers.cpp
// Makes a texture the shaders can write, with its read-write view (of mip level 0, all slices), in place of what the
// image and the view held. PS4: R_CreateRWTexture.
void R_CreateRWTexture(GfxImage *image, GfxRWTexture *rwTexture, unsigned int width, unsigned int height,
                       unsigned int depth, int levelCount, unsigned int flags, int format, const char *name)
{
	if (!image || !rwTexture)
		return;
	if (image->texture)
	{
		sub_141DD3730(image->texture, MEMORY_TEXTURES);
		ComCall<unsigned long>(image->texture, UNK_Release);
		image->texture = nullptr;
	}
	if (rwTexture->view)
	{
		ComCall<unsigned long>(rwTexture->view, UNK_Release);
		rwTexture->view = nullptr;
	}
	memset(image, 0, sizeof(*image));
	const unsigned char levels = (unsigned char)(levelCount <= 1 ? 1 : levelCount);
	image->name = name;
	if (levels <= 1)
		flags |= IMAGE_NO_MIPMAPS;
	image->levelCount = levels;
	Image_Setup(image, width, height, depth, levels, flags | IMAGE_READ_WRITE, format);
	void *texture = nullptr;
	ComCall<void>(image->texture, VIEW_GetResource, &texture);
	if (!texture)
		return;
	D3D11_UNORDERED_ACCESS_VIEW_DESC viewDesc;
	viewDesc.Format = (unsigned int)format;
	viewDesc.Texture.MipSlice = 0;
	viewDesc.Texture.First = 0;
	viewDesc.Texture.Size = 0;
	if (flags & IMAGE_3D)
	{
		viewDesc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE3D;
		viewDesc.Texture.Size = depth;
	}
	else if (flags & IMAGE_ARRAY)
	{
		viewDesc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2DARRAY;
		viewDesc.Texture.Size = depth;
	}
	else
	{
		viewDesc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
	}
	rwTexture->view = nullptr;
	ComCall<int>(dx_device, DEV_CreateUnorderedAccessView, texture, &viewDesc, &rwTexture->view);
	ComCall<unsigned long>(texture, UNK_Release);
}

// 141D7F210  gfx_d3d/r_buffers.cpp
// Makes an immutable raw buffer (32-bit words) from *data with its view, and keeps it in 14A32C240. *size is rounded
// towards zero to a whole number of words. The first parameter is not used.
void sub_141D7F210(void *, const void *const *data, const int *size)
{
	const void *pixels = *data;
	void *view = nullptr;
	const int words = *size / 4;
	D3D11_BUFFER_DESC desc;
	desc.ByteWidth = (unsigned int)(words * 4);
	desc.Usage = D3D11_USAGE_IMMUTABLE;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	desc.CPUAccessFlags = 0;
	desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
	desc.StructureByteStride = 4;
	D3D11_SUBRESOURCE_DATA init;
	init.pSysMem = pixels;
	init.SysMemPitch = 0;
	init.SysMemSlicePitch = 0;
	void *buffer;
	R_CreateBufferEx(&desc, &init, &buffer, 0);
	sub_141DD34C0(buffer, &desc, MEMORY_BUFFERS);
	D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc;
	viewDesc.Format = DXGI_FORMAT_R32_TYPELESS;
	viewDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
	viewDesc.Buffer.FirstElement = 0;
	viewDesc.Buffer.NumElements = (unsigned int)words;
	viewDesc.Buffer.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;
	viewDesc.Buffer.unused = 0;
	ComCall<int>(dx_device, DEV_CreateShaderResourceView, buffer, &viewDesc, &view);
	unk_14A32C240.buffer = buffer;
	unk_14A32C240.view = view;
	unk_14A32C240.data = pixels;
	unk_14A32C240.size = words * 4;
	unk_14A32C240.rwView = nullptr;
}

// 141DC9850  gfx_d3d/r_buffers.cpp (file unknown)
// Makes six meshes' dynamic buffers (one per frame in flight), with zeroed memory for the vertices, and each frame's
// GPU fence when it is not there yet, already signalled. Running out of address space is fatal. The last parameter is
// not used.
void sub_141DC9850(GfxMeshData *meshes, int indexCount, int vertCount, int vertSize, void *)
{
	for (int i = 0; i < 6; i++)
	{
		if (!unk_148705520[i])
		{
			D3D11_QUERY_DESC desc = {};
			ComCall<int>(dx_device, DEV_CreateQuery, &desc, &unk_148705520[i]);
			sub_141D452C0(unk_148705520[i]);
		}
		sub_141DC9760(&meshes[i], indexCount, vertCount, vertSize);
		const unsigned int size = (unsigned int)(vertCount * vertSize);
		void *verts = Z_VirtualReserve(size);
		if (!verts)
			sub_1423BEAF0();
		memset(verts, 0, (size + 0xFFF) & 0xFFFFF000);
		meshes[i].vb.verts = (char *)verts;
	}
}
