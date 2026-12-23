// Textures and render targets as they are made, on Vulkan: functions of r_image.cpp, r_code_image.cpp, r_buffers.cpp,
// r_rendertarget_pc.cpp and cinematic_mp4.cpp (layer.h).
//
// The engine keeps a texture by its shader view, which holds it. Two things differ from Direct3D's rules. A texture made in a
// typeless format, for views that each name their own, is an image whose views may differ in format; and depth is read
// through the depth format itself, so its "readable" formats only say which part of it is read.

#include "layer.h"

#include <string.h>

#include "gfx_d3d/r_code_image_bodies.h"
#include "gfx_d3d/r_image_bodies.h"
#include "gfx_d3d/r_resource_desc.h"
#include "gfx_d3d/r_startup.h"
#include "gfx_format.h"
#include "qcommon/qcommon.h"
#include "universal/sys_critsect.h"

namespace gfxvk
{
static_assert(sizeof(GfxVkPixels) == sizeof(D3D11_SUBRESOURCE_DATA) && offsetof(GfxVkPixels, rowPitch) == 8,
	"the engine's tables of pixels are read as they are");

static u32 FullMipCount(u32 width, u32 height, u32 depth)
{
	u32 largest = width > height ? width : height, count = 1;
	if (depth > largest)
		largest = depth;
	while (largest >>= 1)
		count++;
	return count;
}

static VkFormatFeatureFlags FeaturesOf(VkFormat format)
{
	VkFormatProperties properties;
	vk.GetPhysicalDeviceFormatProperties(gfxVk.gpu, format, &properties);
	return properties.optimalTilingFeatures;
}

// `volumeDepth` 0: a 2D texture or an array of them. `views`: the formats its views will have, when that is known.
static GfxTextureObject *CreateTexture(const D3D11_TEXTURE2D_DESC *desc, u32 volumeDepth, const D3D11_SUBRESOURCE_DATA *init,
	const VkFormat *views = nullptr, u32 viewCount = 0)
{
	GfxVkImageParms parms = {};
	parms.format = GfxVkFormat_FromDxgi(desc->Format);
	if (desc->BindFlags & D3D11_BIND_DEPTH_STENCIL)
	{
		if (desc->Format == DXGI_FORMAT_R32_TYPELESS)
			parms.format = VK_FORMAT_D32_SFLOAT;
		else if (desc->Format == DXGI_FORMAT_R16_TYPELESS)
			parms.format = VK_FORMAT_D16_UNORM;
	}
	if (parms.format == VK_FORMAT_D24_UNORM_S8_UINT)
		parms.format = gfxVk.depth24Stencil8;
	if (parms.format == VK_FORMAT_UNDEFINED)
	{
		GfxVk_SetError("a texture in a format Vulkan doesn't have", (int)desc->Format);
		return nullptr;
	}
	parms.width = desc->Width;
	parms.height = desc->Height;
	parms.depth = volumeDepth ? volumeDepth : 1;
	parms.volume = volumeDepth != 0;
	parms.mipLevels = desc->MipLevels ? desc->MipLevels : FullMipCount(desc->Width, desc->Height, parms.depth);
	parms.arrayLayers = desc->ArraySize;
	parms.samples = (VkSampleCountFlagBits)desc->SampleCount;
	parms.cube = desc->MiscFlags & D3D11_RESOURCE_MISC_TEXTURECUBE;
	const bool isDepth = parms.format == VK_FORMAT_D16_UNORM || parms.format == VK_FORMAT_D32_SFLOAT ||
		parms.format == VK_FORMAT_D24_UNORM_S8_UINT || parms.format == VK_FORMAT_D32_SFLOAT_S8_UINT;
	parms.mutableFormat = !isDepth && GfxVkFormat_IsTypeless(desc->Format);
	parms.viewFormats = views;
	parms.viewFormatCount = viewCount;
	parms.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	if (desc->BindFlags & D3D11_BIND_SHADER_RESOURCE)
		parms.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
	if (desc->BindFlags & D3D11_BIND_RENDER_TARGET)
		parms.usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
	if (desc->BindFlags & D3D11_BIND_DEPTH_STENCIL)
		parms.usage |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
	// The engine asks for read-write on every target it makes, depth included; what can't be is noticed when a view is made
	if ((desc->BindFlags & D3D11_BIND_UNORDERED_ACCESS) && (FeaturesOf(parms.format) & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT))
		parms.usage |= VK_IMAGE_USAGE_STORAGE_BIT;
	return GfxTextureObject_Create(&parms, (const GfxVkPixels *)init);
}

static VkFormat ViewFormat(const GfxTextureObject *texture, int format)
{
	if ((texture->image.aspect & VK_IMAGE_ASPECT_DEPTH_BIT) || format == DXGI_FORMAT_UNKNOWN)
		return texture->image.format;
	return GfxVkFormat_FromDxgi((u32)format);
}

// A shader view of every mip level of some slices.
static void *ShaderView(GfxTextureObject *texture, int format, VkImageViewType type, u32 firstLayer, u32 layerCount)
{
	return GfxViewObject_CreateImage(texture, ViewFormat(texture, format), type, GfxVkFormat_ReadAspect(&texture->image, (u32)format),
		0, texture->image.mipLevels, firstLayer, layerCount, VK_IMAGE_USAGE_SAMPLED_BIT, GfxVkFormat_Components((u32)format));
}

// A read-write view of the first mip level.
static void *ReadWriteView(GfxTextureObject *texture, int format, VkImageViewType type, u32 layerCount)
{
	if (!(texture->image.usage & VK_IMAGE_USAGE_STORAGE_BIT))
	{
		GfxVk_SetError("a read-write view of a texture that can't have one, format", format);
		return nullptr;
	}
	return GfxViewObject_CreateImage(texture, ViewFormat(texture, format), type, texture->image.aspect, 0, 1, 0, layerCount,
		VK_IMAGE_USAGE_STORAGE_BIT);
}

static GfxTextureObject *TextureOf(void *view)
{
	GfxViewObject *object = GfxObject_As<GfxViewObject>(view);
	return object ? (GfxTextureObject *)GfxObject_Check(object->resource, GFXOBJ_TEXTURE) : nullptr;
}

static GfxTextureObject *CreateOrError(const char *what, const D3D11_TEXTURE2D_DESC *desc, u32 volumeDepth,
	const D3D11_SUBRESOURCE_DATA *init, const VkFormat *views = nullptr, u32 viewCount = 0)
{
	GfxTextureObject *texture = CreateTexture(desc, volumeDepth, init, views, viewCount);
	if (!texture)
		Com_Error_("", 0, ERR_DROP, "%s failed : %s\n", what, gfxVk.error);
	return texture;
}

// ---- r_image.cpp ---------------------------------------------------------------------------------------------
void R_CreateTexture2DEx(const D3D11_TEXTURE2D_DESC *desc, const D3D11_SUBRESOURCE_DATA *init, void **texture, int)
{
	*texture = CreateOrError("R_CreateTexture2DEx", desc, 0, init);
}

static D3D11_TEXTURE2D_DESC Describe(u32 width, u32 height, u32 levelCount, u32 arraySize, int format, u32 bindFlags)
{
	D3D11_TEXTURE2D_DESC desc = {};
	desc.Width = width;
	desc.Height = height;
	desc.MipLevels = levelCount;
	desc.ArraySize = arraySize;
	desc.Format = (unsigned int)format;
	desc.SampleCount = 1;
	desc.BindFlags = bindFlags;
	return desc;
}

bool sub_141DA50E0(GfxImage *image)
{
	if (!image->fallbackPixels)
		return false;
	u32 width = (u32)image->width >> (image->fallbackLevel & 31), height = (u32)image->height >> (image->fallbackLevel & 31);
	if (!width)
		width = 1;
	if (!height)
		height = 1;
	const D3D11_TEXTURE2D_DESC desc = Describe(width, height, 1, 1, image->format, D3D11_BIND_SHADER_RESOURCE);
	const D3D11_SUBRESOURCE_DATA init = {image->fallbackPixels, (unsigned int)sub_141DA6B30(image->format, width, 1, 1),
		(unsigned int)sub_141DA6B30(image->format, width, height, 1)};
	GfxTextureObject *texture = CreateOrError("R_CreateTexture2DEx", &desc, 0, &init);
	if (!texture)
		return false;
	image->fallbackTexture = ShaderView(texture, image->format, VK_IMAGE_VIEW_TYPE_2D, 0, 1);
	sub_141DD3220(image->fallbackTexture, &desc, MEMORY_TEXTURES);
	GfxObject_Release(texture);
	return true;
}

static int ReadableFormat(int format)
{
	switch (format)
	{
	case DXGI_FORMAT_D32_FLOAT:
		return DXGI_FORMAT_R32_FLOAT;
	case DXGI_FORMAT_D16_UNORM:
		return DXGI_FORMAT_R16_UNORM;
	case DXGI_FORMAT_D24_UNORM_S8_UINT:
		return DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
	case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
		return DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
	case DXGI_FORMAT_R8G8B8A8_TYPELESS:
		return DXGI_FORMAT_R8G8B8A8_UNORM;
	default:
		return format;
	}
}

static bool IsDepthFormat(int format)
{
	return format == DXGI_FORMAT_D32_FLOAT_S8X24_UINT || format == DXGI_FORMAT_D32_FLOAT || format == DXGI_FORMAT_D24_UNORM_S8_UINT;
}

void *sub_141DA5840(int width, int height, unsigned int arraySize, unsigned int levelCount, unsigned int flags, int format,
	const D3D11_SUBRESOURCE_DATA *init)
{
	D3D11_TEXTURE2D_DESC desc = Describe((u32)width, (u32)height, levelCount, arraySize, sub_141DA55F0(format, flags),
		D3D11_BIND_SHADER_RESOURCE);
	if (flags & IMAGE_RENDER_TARGET)
		desc.BindFlags |= (IsDepthFormat(format) ? D3D11_BIND_DEPTH_STENCIL : D3D11_BIND_RENDER_TARGET)
			| D3D11_BIND_UNORDERED_ACCESS;
	if (flags & IMAGE_READ_WRITE)
		desc.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;
	if (flags & IMAGE_DYNAMIC)
	{
		desc.Usage = D3D11_USAGE_DYNAMIC;
		desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	}
	GfxTextureObject *texture = CreateOrError("R_CreateTexture2DEx", &desc, 0, init);
	if (!texture)
		return nullptr;
	if (format == DXGI_FORMAT_R10G10B10A2_TYPELESS)
		desc.Format = DXGI_FORMAT_R10G10B10A2_UNORM;
	void *view = ShaderView(texture, ReadableFormat(format), arraySize == 1 ? VK_IMAGE_VIEW_TYPE_2D : VK_IMAGE_VIEW_TYPE_2D_ARRAY,
		0, arraySize);
	sub_141DD3220(view, &desc, MEMORY_TEXTURES);
	GfxObject_Release(texture);
	return view;
}

// Puts copies of an image's mip levels into its successor. Between textures only shaders read, that can go ahead of the frame
// being recorded, from any thread, which is how streaming works; anything else has to follow what the frame did to them.
static void CopyLevels(GfxTextureObject *to, u32 toLevel, GfxTextureObject *from, u32 fromLevel, u32 count)
{
	const VkImageUsageFlags written = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT
		| VK_IMAGE_USAGE_STORAGE_BIT;
	GfxContext *context = GfxObject_As<GfxContext>(dx_context);
	if (((to->image.usage | from->image.usage) & written) && context && context->device.Commands())
		context->device.CopyLevels(&to->image, toLevel, &from->image, fromLevel, count);
	else
		GfxVkImage_LoadLevels(&to->image, toLevel, &from->image, fromLevel, count);
}

void Image_Create2DTextureArray(GfxImage *image, unsigned int width, unsigned int height, unsigned int arraySize,
	unsigned int levelCount, unsigned int flags, int format, const D3D11_SUBRESOURCE_DATA *init)
{
	if (!(flags & IMAGE_KEEP_HEADER))
	{
		image->width = (unsigned short)width;
		image->height = (unsigned short)height;
		image->depth = (unsigned short)arraySize;
		image->mapType = MAPTYPE_2D;
	}
	GfxTextureObject *old = nullptr;
	if (image->texture)
	{
		old = TextureOf(image->texture);
		GfxObject_AddRef(old);
		sub_141DD3730(image->texture, MEMORY_TEXTURES);
		GfxObject_Release((GfxObject *)image->texture);
	}
	image->texture = gfxvk::sub_141DA5840((int)width, (int)height, arraySize, levelCount, flags, format, init);
	GfxTextureObject *texture = TextureOf(image->texture);
	if (old && texture)
	{
		const u32 oldCount = old->image.mipLevels, count = oldCount < levelCount ? oldCount : levelCount;
		if (count)
			CopyLevels(texture, levelCount - count, old, oldCount - count, count);
	}
	GfxObject_Release(old);
}

void Image_Create3DTexture(GfxImage *image, unsigned int width, unsigned int height, unsigned int depth, unsigned int levelCount,
	unsigned int flags, int format, const D3D11_SUBRESOURCE_DATA *init)
{
	if (!(flags & IMAGE_KEEP_HEADER))
	{
		image->width = (unsigned short)width;
		image->height = (unsigned short)height;
		image->depth = (unsigned short)depth;
		image->mapType = MAPTYPE_3D;
	}
	D3D11_TEXTURE3D_DESC desc = {};
	desc.Width = width;
	desc.Height = height;
	desc.Depth = depth;
	desc.MipLevels = levelCount;
	desc.Format = (unsigned int)(flags & IMAGE_TYPELESS ? sub_141DA69E0(format) : format);
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | (flags & IMAGE_READ_WRITE ? D3D11_BIND_UNORDERED_ACCESS : 0);
	if (flags & IMAGE_DYNAMIC)
	{
		desc.Usage = D3D11_USAGE_DYNAMIC;
		desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	}
	const D3D11_TEXTURE2D_DESC flat = Describe(width, height, levelCount, 1, (int)desc.Format, desc.BindFlags);
	GfxTextureObject *texture = CreateOrError("R_CreateTexture3DEx", &flat, depth, init);
	if (!texture)
	{
		image->texture = nullptr;
		return;
	}
	image->texture = ShaderView(texture, format, VK_IMAGE_VIEW_TYPE_3D, 0, 1);
	sub_141DD3340(image->texture, &desc);
	GfxObject_Release(texture);
}

static void CreateCube(GfxImage *image, u32 size, u32 levelCount, u32 cubeCount, unsigned int flags, int format, int textureFormat,
	VkImageViewType type, const D3D11_SUBRESOURCE_DATA *init)
{
	D3D11_TEXTURE2D_DESC desc = Describe(size, size, levelCount, cubeCount * CUBE_FACES, textureFormat,
		D3D11_BIND_SHADER_RESOURCE | (flags & IMAGE_READ_WRITE ? D3D11_BIND_UNORDERED_ACCESS : 0));
	desc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
	GfxTextureObject *texture = CreateOrError("R_CreateTexture2DEx", &desc, 0, init);
	if (!texture)
	{
		image->texture = nullptr;
		return;
	}
	image->texture = ShaderView(texture, format, type, 0, desc.ArraySize);
	sub_141DD3220(image->texture, &desc, MEMORY_TEXTURES);
	GfxObject_Release(texture);
}

void Image_CreateCubeTexture(GfxImage *image, unsigned int size, unsigned int levelCount, unsigned int flags, int format,
	const D3D11_SUBRESOURCE_DATA *init)
{
	image->width = image->height = (unsigned short)size;
	image->depth = 1;
	image->mapType = MAPTYPE_CUBE;
	CreateCube(image, size, levelCount, 1, flags, format, flags & IMAGE_TYPELESS ? sub_141DA69E0(format) : format,
		VK_IMAGE_VIEW_TYPE_CUBE, init);
}

void Image_CreateCubeTextureArray(GfxImage *image, unsigned int size, unsigned int levelCount, unsigned int cubeCount,
	unsigned int flags, int format, const D3D11_SUBRESOURCE_DATA *init)
{
	if (!(flags & IMAGE_KEEP_HEADER))
	{
		image->width = image->height = (unsigned short)size;
		image->depth = (unsigned short)cubeCount;
		image->mapType = MAPTYPE_CUBE_ARRAY;
	}
	const bool isDepth = format == DXGI_FORMAT_D16_UNORM;
	CreateCube(image, size, levelCount, cubeCount, flags, isDepth ? (int)DXGI_FORMAT_R16_UNORM : format,
		isDepth ? (int)DXGI_FORMAT_R16_TYPELESS : flags & IMAGE_TYPELESS ? sub_141DA69E0(format) : format,
		VK_IMAGE_VIEW_TYPE_CUBE_ARRAY, init);
}

enum
{
	IMAGE_MAX_SUBRESOURCES = 0x4000,
};

// The pixels come level by level, in each level face by face, then slice by slice; the table wants them by slice, face, level.
void sub_141DA6290(GfxImage *image)
{
	const u32 sliceCount = image->mapType == MAPTYPE_2D_ARRAY || image->mapType == MAPTYPE_CUBE_ARRAY ? image->depth : 1;
	const u32 faceCount = image->mapType == MAPTYPE_CUBE || image->mapType == MAPTYPE_CUBE_ARRAY ? CUBE_FACES : 1;
	const u32 depth = image->mapType == MAPTYPE_3D ? image->depth : 1;
	const u32 levelCount = image->levelCount;
	const int format = image->format;
	if (sliceCount * faceCount * levelCount > IMAGE_MAX_SUBRESOURCES)  // B0111: the original writes past its table
	{
		Com_Error_("", 0, ERR_DROP, "%s failed : %s\n", "R_CreateTexture2DEx", "too many slices");
		return;
	}
	D3D11_SUBRESOURCE_DATA init[IMAGE_MAX_SUBRESOURCES];
	const unsigned char *pixels = image->pixels;
	for (u32 level = 0; level < levelCount; level++)
	{
		const u32 width = image->width >> (level & 31) ? image->width >> (level & 31) : 1;
		const u32 height = image->height >> (level & 31) ? image->height >> (level & 31) : 1;
		const u32 levelDepth = depth >> (level & 31) ? depth >> (level & 31) : 1;
		const D3D11_SUBRESOURCE_DATA shape = {nullptr, (unsigned int)sub_141DA6B30(format, width, 1, 1),
			(unsigned int)sub_141DA6B30(format, width, height, 1)};
		const u32 size = (u32)sub_141DA6B30(format, width, height, levelDepth);
		for (u32 face = 0; face < faceCount; face++)
		{
			for (u32 slice = 0; slice < sliceCount; slice++, pixels += size)
			{
				D3D11_SUBRESOURCE_DATA *at = &init[(slice * faceCount + face) * levelCount + level];
				*at = shape;
				at->pSysMem = pixels;
			}
		}
	}
	switch (image->mapType)
	{
	case MAPTYPE_2D:
	case MAPTYPE_2D_ARRAY:
		gfxvk::Image_Create2DTextureArray(image, image->width, image->height, sliceCount, levelCount, 0, format, init);
		break;
	case MAPTYPE_3D:
		gfxvk::Image_Create3DTexture(image, image->width, image->height, image->depth, levelCount, 0, format, init);
		break;
	case MAPTYPE_CUBE:
		gfxvk::Image_CreateCubeTexture(image, image->width, levelCount, 0, format, init);
		break;
	case MAPTYPE_CUBE_ARRAY:
		gfxvk::Image_CreateCubeTextureArray(image, image->width, levelCount, image->depth, 0, format, init);
		break;
	}
}

void sub_141DEBAB0(void **view, const void *pixels, int width, int height, int rowPitch, int format)
{
	if (!pixels)
		return;
	D3D11_TEXTURE2D_DESC desc = Describe((u32)width, (u32)height, 1, 1, format, D3D11_BIND_SHADER_RESOURCE);
	desc.Usage = D3D11_USAGE_IMMUTABLE;
	const D3D11_SUBRESOURCE_DATA init = {pixels, (unsigned int)rowPitch, 0};
	GfxTextureObject *texture = CreateTexture(&desc, 0, &init);
	*view = texture ? ShaderView(texture, format, VK_IMAGE_VIEW_TYPE_2D, 0, 1) : nullptr;
	sub_141DD3220(*view, &desc, MEMORY_TEXTURES);
	GfxObject_Release(texture);
}

// ---- r_buffers.cpp -------------------------------------------------------------------------------------------
void R_CreateRWTexture(GfxImage *image, GfxRWTexture *rwTexture, unsigned int width, unsigned int height, unsigned int depth,
	int levelCount, unsigned int flags, int format, const char *name)
{
	if (!image || !rwTexture)
		return;
	if (image->texture)
	{
		sub_141DD3730(image->texture, MEMORY_TEXTURES);
		GfxObject_Release((GfxObject *)image->texture);
	}
	GfxObject_Release((GfxObject *)rwTexture->view);
	rwTexture->view = nullptr;
	memset(image, 0, sizeof(*image));
	const unsigned char levels = (unsigned char)(levelCount <= 1 ? 1 : levelCount);
	image->name = name;
	if (levels <= 1)
		flags |= IMAGE_NO_MIPMAPS;
	image->levelCount = levels;
	Image_Setup(image, width, height, depth, levels, flags | IMAGE_READ_WRITE, format);
	GfxTextureObject *texture = TextureOf(image->texture);
	if (!texture)
		return;
	if (flags & IMAGE_3D)
		rwTexture->view = ReadWriteView(texture, format, VK_IMAGE_VIEW_TYPE_3D, 1);
	else if (flags & IMAGE_ARRAY)
		rwTexture->view = ReadWriteView(texture, format, VK_IMAGE_VIEW_TYPE_2D_ARRAY, depth);
	else
		rwTexture->view = ReadWriteView(texture, format, VK_IMAGE_VIEW_TYPE_2D, 1);
}

void *LevelWriteView(void *view, int format, u32 level)
{
	GfxTextureObject *texture = TextureOf(view);
	if (!texture)
		return nullptr;
	return GfxViewObject_CreateImage(texture, ViewFormat(texture, format), VK_IMAGE_VIEW_TYPE_2D, texture->image.aspect, level, 1, 0, 1,
		VK_IMAGE_USAGE_STORAGE_BIT);
}

// ---- textures that change while the game runs ---------------------------------------------------------------
// A level that is missing from the old texture and isn't the size of the new one is left alone, as Direct3D leaves it (B0121).
void sub_141D6F000(GfxImage *image, int step, void *view, void *newLevel)
{
	if (!image->streaming)
		return;
	void *old = image->texture;
	image->texture = nullptr;
	if (step == -1)
	{
		image->useFallback = image->fallbackTexture != nullptr;
	}
	else
	{
		GfxTextureObject *from = old ? TextureOf(old) : nullptr, *to = TextureOf(view);
		image->texture = view;
		const u32 oldCount = from ? from->image.mipLevels : 0, count = to ? to->image.mipLevels : 0;
		const u32 kept = oldCount < count ? oldCount : count;
		if (kept)
			CopyLevels(to, count - kept, from, oldCount - kept, kept);
		GfxTextureObject *level = newLevel ? GfxObject_As<GfxTextureObject>(newLevel) : nullptr;
		for (u32 i = 0; level && step && i < count - kept; i++)
		{
			const VkExtent3D size = GfxVkImage_LevelExtent(&to->image, i);
			if (size.width == level->image.extent.width && size.height == level->image.extent.height)
				CopyLevels(to, i, level, 0, 1);
		}
		image->useFallback = 0;
	}
	if (old)
		sub_141DA5310(old, 1);
	GfxObject_Release((GfxObject *)newLevel);
}

void sub_141D6F310(const GfxStreamedCubes *streamed, unsigned char loaded)
{
	GfxImage *image = streamed->image;
	void *old = image->texture;
	image->texture = nullptr;
	if (loaded)
	{
		const int first = cubes::FirstLevel(image);
		const u32 levelCount = (u32)(image->levelCount - first);
		if (image->depth * CUBE_FACES * levelCount > IMAGE_MAX_SUBRESOURCES)  // B0111: the original writes past its table
		{
			Com_Error_("", 0, ERR_DROP, "%s failed : %s\n", "R_CreateTexture2DEx", "too many slices");
			return;
		}
		D3D11_SUBRESOURCE_DATA init[IMAGE_MAX_SUBRESOURCES];
		cubes::Describe(image, first, init);
		gfxvk::Image_CreateCubeTextureArray(image, cubes::LevelSize(image, first), levelCount, image->depth, IMAGE_KEEP_HEADER,
			image->format, init);
	}
	if (old)
	{
		sub_141DD3730(old, MEMORY_TEXTURES);
		GfxObject_Release((GfxObject *)old);
	}
}

// Both are textures only shaders read, so this goes to the GPU ahead of the frame, like a load.
void sub_141DA7180(void *, GfxImage *image, int x, int y, int firstSlice, GfxImage *from, int firstLevel, int, int, int, int width,
	int height, int sliceCount, int levelCount)
{
	GfxTextureObject *to = image ? TextureOf(image->texture) : nullptr, *source = from ? TextureOf(from->texture) : nullptr;
	if (!to || !source || sliceCount <= 0)
		return;
	width >>= firstLevel;
	height >>= firstLevel;
	VkImageCopy parts[16];
	u32 count = 0;
	for (int level = 0; level < levelCount && width >= 4 && height >= 4 && count < 16; level++)
	{
		VkImageCopy *part = &parts[count++];
		*part = {};
		part->srcSubresource = {source->image.aspect, (u32)(level + firstLevel), 0, (u32)sliceCount};
		part->dstSubresource = {to->image.aspect, (u32)level, (u32)firstSlice, (u32)sliceCount};
		part->dstOffset = {x, y, 0};
		part->extent = {(u32)width, (u32)height, 1};
		x >>= 1;
		y >>= 1;
		width >>= 1;
		height >>= 1;
	}
	if (count)
		GfxVkImage_LoadParts(&to->image, &source->image, count, parts);
}

// Grows a part to hold another it overlaps: a copy's parts may not write the same texels.
static bool Join(D3D11_BOX *part, const D3D11_BOX *other)
{
	if (other->left >= part->right || part->left >= other->right || other->top >= part->bottom || part->top >= other->bottom)
		return false;
	part->left = other->left < part->left ? other->left : part->left;
	part->top = other->top < part->top ? other->top : part->top;
	part->right = other->right > part->right ? other->right : part->right;
	part->bottom = other->bottom > part->bottom ? other->bottom : part->bottom;
	return true;
}

// Only what changed goes to the GPU, through the frame's upload memory (the original copies the whole cache first, B0120).
void sub_141D9C510()
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_GLYPHS_CHANGED, SCOPED_CRITSECT_NORMAL);
	GfxContext *context = GfxObject_As<GfxContext>(dx_context);
	GfxTextureObject *texture = unk_150446E7C > 0 ? TextureOf(unk_1486EFAE8->texture) : nullptr;
	if (context && texture)
	{
		D3D11_BOX parts[GLYPHS_CHANGED_MAX];
		u32 count = 0;
		for (int i = 0; i < unk_150446E7C && i < GLYPHS_CHANGED_MAX; i++)
		{
			D3D11_BOX part = unk_150446E90[i];
			part.right = part.right < GLYPH_TEXTURE_SIZE ? part.right : GLYPH_TEXTURE_SIZE;
			part.bottom = part.bottom < GLYPH_TEXTURE_SIZE ? part.bottom : GLYPH_TEXTURE_SIZE;
			if (part.left >= part.right || part.top >= part.bottom)
				continue;
			for (u32 j = 0; j < count; j++)
			{
				if (Join(&part, &parts[j]))
				{
					parts[j] = parts[--count];
					j = ~0u;  // it has grown: the ones before may overlap it now
				}
			}
			parts[count++] = part;
		}
		VkBufferImageCopy copies[GLYPHS_CHANGED_MAX];
		VkDeviceSize size = 0;
		for (u32 i = 0; i < count; i++)
		{
			copies[i] = {};
			copies[i].bufferOffset = size;
			copies[i].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
			copies[i].imageOffset = {(int)parts[i].left, (int)parts[i].top, 0};
			copies[i].imageExtent = {parts[i].right - parts[i].left, parts[i].bottom - parts[i].top, 1};
			size += (VkDeviceSize)copies[i].imageExtent.width * copies[i].imageExtent.height;
		}
		GfxVkUpload upload;
		if (count && GfxVkUpload_Alloc(size, 4, &upload))
		{
			char *to = (char *)upload.data;
			for (u32 i = 0; i < count; i++)
			{
				copies[i].bufferOffset += upload.offset;
				const u32 width = copies[i].imageExtent.width;
				for (u32 y = parts[i].top; y < parts[i].bottom; y++, to += width)
					memcpy(to, unk_150042D60 + y * GLYPH_TEXTURE_SIZE + parts[i].left, width);
			}
			context->device.WriteImage(&texture->image, upload.buffer, count, copies);
		}
		unk_150446E7C = 0;
	}
	ScopedCriticalSection_Destruct(&lock);
}

// ---- r_code_image.cpp ------------------------------------------------------------------------------------------
struct VulkanCodeImage
{
	static void MakeTargetView(GfxCodeImage *codeImage, int format, bool wanted)
	{
		GfxTextureObject *texture = wanted && codeImage->image.texture ? TextureOf(codeImage->image.texture) : nullptr;
		codeImage->targetView = texture ? GfxTargetObject_Create(texture, ViewFormat(texture, format), 0, 0, 1) : nullptr;
	}
};

GfxCodeImage *R_CodeImage_Create(unsigned int width, unsigned int height, int format, unsigned int flags, const char *name)
{
	return codeimage::Create<VulkanCodeImage>(width, height, format, flags, name);
}

// ---- cinematic_mp4.cpp -----------------------------------------------------------------------------------------
// There are no staging textures: a frame's pixels go through the memory loads use.
void sub_141363B90(Mp4Image *image, unsigned int width, unsigned int height, int format, int usage)
{
	image->image.width = (unsigned short)width;
	image->image.height = (unsigned short)height;
	image->image.format = format;
	image->image.name = "Mp4Image";
	image->image.depth = 1;
	image->image.alignment = 16;
	if (usage == D3D11_USAGE_STAGING)
	{
		image->texture = nullptr;
		return;
	}
	const D3D11_TEXTURE2D_DESC desc = Describe(width, height, 1, 1, format, D3D11_BIND_SHADER_RESOURCE);
	GfxTextureObject *texture = CreateOrError("R_CreateTexture2DEx", &desc, 0, nullptr);
	image->texture = texture;
	image->image.texture = texture ? ShaderView(texture, format, VK_IMAGE_VIEW_TYPE_2D, 0, 1) : nullptr;
	sub_141DD3220(image->image.texture, &desc, MEMORY_TEXTURES);
}

// Goes to the GPU ahead of the frame being recorded, from whichever thread plays the film: a texture is written before the
// first frame that shows its picture, and not again until that picture is done with.
void sub_141364C90(const Mp4Image *, Mp4Image *image, const char *pixels, size_t rowBytes, unsigned long long rows)
{
	GfxTextureObject *texture = GfxObject_As<GfxTextureObject>(image->texture);
	if (!texture || rows < texture->image.extent.height ||
		rowBytes < (size_t)texture->image.extent.width * GfxVkFormat_Block(texture->image.format).bytes)
		return;
	const GfxVkPixels source = {pixels, (u32)rowBytes, 0};
	GfxVkImage_Load(&texture->image, &source);
}

// ---- r_rendertarget_pc.cpp -----------------------------------------------------------------------------------
static bool WritesAsUint(const GfxRenderTarget *target, int format)
{
	return format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ||
		(format == DXGI_FORMAT_R10G10B10A2_UNORM && (target->flags & RENDER_TARGET_UINT_WRITES));
}

void sub_141DD2200(GfxRenderTarget *target, unsigned char part, unsigned int resolution)
{
	GfxResolutionParts *parts = &target->resolutions[resolution];
	const int format = part == RT_DEPTH ? target->depthFormat : (&target->colorFormat[0])[(int)part - RT_COLOR0];
	const u32 slices = target->slices;
	int viewFormat = ReadableFormat(format), stencilFormat = DXGI_FORMAT_UNKNOWN, textureFormat = format;
	u32 bindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_DEPTH_STENCIL;
	VkFormat views[3];
	u32 viewCount = 0;
	switch (format)
	{
	case DXGI_FORMAT_D32_FLOAT:
		textureFormat = DXGI_FORMAT_R32_TYPELESS;
		break;
	case DXGI_FORMAT_D16_UNORM:
		textureFormat = DXGI_FORMAT_R16_TYPELESS;
		break;
	case DXGI_FORMAT_D24_UNORM_S8_UINT:
		textureFormat = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
		stencilFormat = DXGI_FORMAT_X24_TYPELESS_G8_UINT;
		break;
	case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
		textureFormat = DXGI_FORMAT_R32G8X24_TYPELESS;
		stencilFormat = DXGI_FORMAT_X32_TYPELESS_G8X24_UINT;
		break;
	default:
		viewFormat = format;
		bindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET | D3D11_BIND_UNORDERED_ACCESS;
		if (format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)
			textureFormat = DXGI_FORMAT_R8G8B8A8_TYPELESS;
		else if (format == DXGI_FORMAT_R10G10B10A2_UNORM)
			textureFormat = DXGI_FORMAT_R10G10B10A2_TYPELESS;
		if (textureFormat != format)
		{
			views[viewCount++] = GfxVkFormat_FromDxgi((u32)textureFormat);
			if (GfxVkFormat_FromDxgi((u32)format) != views[0])
				views[viewCount++] = GfxVkFormat_FromDxgi((u32)format);
			if (WritesAsUint(target, format))
				views[viewCount++] = VK_FORMAT_R32_UINT;
		}
		break;
	}
	D3D11_TEXTURE2D_DESC desc = Describe(parts->width, parts->height, 1, slices, textureFormat, bindFlags);
	desc.MiscFlags = target->isCube ? D3D11_RESOURCE_MISC_TEXTURECUBE : 0;
	GfxTextureObject *texture = CreateOrError("R_CreateTexture2DEx", &desc, 0, nullptr, views, viewCount);
	if (!texture)
		return;
	const VkImageViewType type = target->isCube ? (slices == 1 ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_CUBE_ARRAY)
		: slices == 1 ? VK_IMAGE_VIEW_TYPE_2D : VK_IMAGE_VIEW_TYPE_2D_ARRAY;
	parts->textures[part] = ShaderView(texture, viewFormat, type, 0, slices);
	sub_141DD3220(parts->textures[part], &desc, MEMORY_RENDER_TARGETS);
	if (part == RT_DEPTH && stencilFormat != DXGI_FORMAT_UNKNOWN)
		parts->textures[RT_STENCIL] = ShaderView(texture, stencilFormat, type, 0, slices);
	if (part == RT_DEPTH && slices > 1)
	{
		const u32 each = target->isCube ? (u32)CUBE_FACES : 1;
		for (u32 i = 0; i < slices / each; i++)
			parts->sliceTextures[RT_DEPTH][i] = ShaderView(texture, viewFormat, type, i * each, each);
	}
	GfxObject_Release(texture);
}

static void *TargetView(GfxTextureObject *texture, VkFormat format, u32 slice)
{
	return GfxTargetObject_Create(texture, format, 0, slice, 1);
}

void sub_141DD24F0(GfxRenderTarget *target, int color, unsigned int resolution)
{
	const unsigned char part = (unsigned char)(color + RT_COLOR0);
	gfxvk::sub_141DD2200(target, part, resolution);
	const int format = target->colorFormat[color];
	const VkFormat drawn = GfxVkFormat_FromDxgi((u32)format);
	GfxResolutionParts *parts = &target->resolutions[resolution];
	GfxTextureObject *texture = TextureOf(parts->textures[part]);
	if (!texture)
		return;
	if (target->slices >= 2 && target->slices <= 7 && color == 0)
		for (u32 i = 0; i < target->slices; i++)
			parts->colorViews[i] = TargetView(texture, drawn, i);
	else
		parts->colorViews[color] = TargetView(texture, drawn, 0);
	parts->rwTextures[part] = ReadWriteView(texture, WritesAsUint(target, format) ? (int)DXGI_FORMAT_R32_UINT : format,
		target->slices == 1 ? VK_IMAGE_VIEW_TYPE_2D : VK_IMAGE_VIEW_TYPE_2D_ARRAY, target->slices);
}

void sub_141DD26A0(GfxRenderTarget *target, unsigned int resolution)
{
	gfxvk::sub_141DD2200(target, RT_DEPTH, resolution);
	GfxResolutionParts *parts = &target->resolutions[resolution];
	GfxTextureObject *texture = TextureOf(parts->textures[RT_DEPTH]);
	for (u32 i = 0; texture && i < target->slices; i++)
		parts->depthViews[i] = TargetView(texture, texture->image.format, i);
}

// The back buffer is an image of our own, copied to the swap chain's when the frame is presented: the engine keeps one view of
// it for good, reads it, and draws to it whether or not the window has an image to give.
void sub_141DD27B0(GfxRenderTarget *target)
{
	GfxResolutionParts *parts = &target->resolutions[0];
	target->isCube = 0;
	target->slices = 1;
	target->baseWidth = parts->width = (unsigned short)vidConfig_displayWidth;
	target->baseHeight = parts->height = (unsigned short)vidConfig_displayHeight;
	target->colorFormat[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
	target->depthFormat = DXGI_FORMAT_R24G8_TYPELESS;
	GfxObject_Release((GfxObject *)dx_backBuffer);
	const D3D11_TEXTURE2D_DESC desc = Describe((u32)vidConfig_displayWidth, (u32)vidConfig_displayHeight, 1, 1,
		DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET);
	GfxTextureObject *backBuffer = CreateTexture(&desc, 0, nullptr);
	dx_backBuffer = backBuffer;
	if (!parts->depthViews)
	{
		for (u32 i = 0; i < RESOLUTION_COUNT; i++)
		{
			target->resolutions[i].depthViews = &target->resolutions[i].depthView;
			target->resolutions[i].depthView = nullptr;
			target->resolutions[i].depthViewCount = 1;
		}
	}
	if (backBuffer)
	{
		parts->textures[RT_COLOR0] = ShaderView(backBuffer, DXGI_FORMAT_UNKNOWN, VK_IMAGE_VIEW_TYPE_2D, 0, 1);
		parts->colorViews[0] = TargetView(backBuffer, backBuffer->image.format, 0);
	}
	sub_141DD3220(parts->textures[RT_COLOR0], &desc, MEMORY_RENDER_TARGETS);
	target->numColorRenderTargets = 1;
	if (unk_143B1F343)
		return;
	const D3D11_TEXTURE2D_DESC depthDesc = Describe(desc.Width, desc.Height, 1, 1, DXGI_FORMAT_R24G8_TYPELESS,
		D3D11_BIND_DEPTH_STENCIL);
	GfxTextureObject *depth = CreateOrError("R_CreateTexture2DEx", &depthDesc, 0, nullptr);
	if (!depth)
		return;
	parts->depthViews[0] = TargetView(depth, depth->image.format, 0);
	sub_141DD3220(parts->depthViews[0], &depthDesc, MEMORY_RENDER_TARGETS);
	GfxObject_Release(depth);
}
}
