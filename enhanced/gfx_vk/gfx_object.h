// gfx_vk/gfx_object.h: what the engine's device pointers point at when it draws with Vulkan.
//
// The engine keeps a pointer for each buffer, texture view, state object and shader it makes, in its own structures, and
// passes them back to the device layer. With Direct3D they are COM objects; with Vulkan they are these, in the same
// fields. Only the device layer looks inside, with one exception: code all over the renderer counts references through the
// first three methods every COM object has. So an object starts with a method table whose AddRef and Release work, and
// every other entry stops the game naming the method: a function that still speaks Direct3D has been reached.
//
// Everything is counted: a view holds its resource, and what is bound to a context is held by it, so releasing something
// while it is bound is as safe as it is in Direct3D. What Vulkan objects are inside go through the device's retire lists.
#pragma once

#include "gfx_device.h"

enum GfxObjectKind : u32
{
	GFXOBJ_CONTEXT,
	GFXOBJ_BUFFER,
	GFXOBJ_TEXTURE,
	GFXOBJ_VIEW,                   // read by shaders, or read and written
	GFXOBJ_TARGET,                 // drawn to: colour or depth-stencil
	GFXOBJ_SAMPLER,
	GFXOBJ_SHADER,
	GFXOBJ_VERTEX_LAYOUT,
	GFXOBJ_BLEND,
	GFXOBJ_DEPTH_STENCIL,
	GFXOBJ_RASTERIZER,
	GFXOBJ_QUERY,
	GFXOBJ_SWAP_CHAIN,
	GFXOBJ_DEVICE,
	GFXOBJ_READ_BACK,
};

struct GfxObject
{
	const void *const *methods;
	volatile int references;
	GfxObjectKind kind;
	GfxObject *next, *previous;    // every object there is
};

void GfxObject_AddRef(GfxObject *object);   // null is allowed
int GfxObject_Release(GfxObject *object);   // the references left

// The object behind an engine pointer, or null with an error noted when it is something else.
GfxObject *GfxObject_Check(void *pointer, GfxObjectKind kind);
template <typename T>
inline T *GfxObject_As(void *pointer)
{
	return (T *)GfxObject_Check(pointer, (GfxObjectKind)T::Kind);
}

// A buffer. One the CPU rewrites (dynamic) has several copies: discarding its contents moves on to one the GPU is done
// with, which is what Direct3D's driver does behind Map.
struct GfxBufferCopy
{
	GfxVkBuffer buffer;
	u64 usedFrame;                 // the last frame a command that reads it was recorded in, 0 for none
};

struct GfxBufferObject : GfxObject
{
	enum { Kind = GFXOBJ_BUFFER };
	u32 size;
	bool dynamic;
	u32 current, copyCount;
	GfxBufferCopy **copies;        // each stays where it is: views point into them
	volatile u32 moves;            // goes up when `current` changes
	int constantSlot;              // the engine's shared constant buffer this is, or -1
};

GfxBufferObject *GfxBufferObject_Create(u32 size, bool dynamic, const void *data);
// Where to write a dynamic buffer: its contents kept, or dropped.
void *GfxBufferObject_Map(GfxBufferObject *buffer, bool discard);
// The copy commands recorded now should use; notes that this frame uses it.
GfxVkBuffer *GfxBufferObject_Use(GfxBufferObject *buffer);

struct GfxTextureObject : GfxObject
{
	enum { Kind = GFXOBJ_TEXTURE };
	GfxVkImage image;
};
GfxTextureObject *GfxTextureObject_Create(const GfxVkImageParms *parms, const GfxVkPixels *pixels);

// What a shader reads or writes a resource through.
struct GfxViewObject : GfxObject
{
	enum { Kind = GFXOBJ_VIEW };
	GfxObject *resource;           // held
	GfxVkView view;                // for a buffer, of its current copy when last looked
	VkFormat texels;               // a buffer view's texel format, or VK_FORMAT_UNDEFINED
	u32 moves;                     // the buffer's when `view` was made
	GfxVkBuffer counter;           // hidden counter of a read-write view, when it has one
	VkImageSubresourceRange range; // an image view's part of the image, and its format
	VkFormat format;
};
GfxViewObject *GfxViewObject_CreateImage(GfxTextureObject *texture, VkFormat format, VkImageViewType type,
	VkImageAspectFlags aspect, u32 firstMip, u32 mipCount, u32 firstLayer, u32 layerCount,
	VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT, VkComponentMapping components = {});
GfxViewObject *GfxViewObject_CreateBuffer(GfxBufferObject *buffer, VkFormat texels, VkDeviceSize offset, VkDeviceSize range,
	bool counter);
// The view as bound now; a dynamic buffer's moves with its buffer.
const GfxVkView *GfxViewObject_Use(GfxViewObject *view);

struct GfxTargetObject : GfxObject
{
	enum { Kind = GFXOBJ_TARGET };
	GfxTextureObject *texture;     // held
	GfxVkTarget target;
};
GfxTargetObject *GfxTargetObject_Create(GfxTextureObject *texture, VkFormat format, u32 mip, u32 firstLayer, u32 layerCount);

struct GfxSamplerObject : GfxObject
{
	enum { Kind = GFXOBJ_SAMPLER };
	VkSampler sampler;
};
GfxSamplerObject *GfxSamplerObject_Create(const VkSamplerCreateInfo *info);

struct GfxShaderObject : GfxObject
{
	enum { Kind = GFXOBJ_SHADER };
	GfxVkShader *shader;
};
// The same bytecode gives the same shader, however often it is loaded: the engine loads its shaders again with every map,
// and pipelines are found by the shaders' identities. Kept until shutdown.
GfxShaderObject *GfxShaderObject_Get(GfxVkStage stage, const void *bytecode, u32 length);

struct GfxVertexLayoutObject : GfxObject
{
	enum { Kind = GFXOBJ_VERTEX_LAYOUT };
	const GfxVkVertexLayout *state;
};

// One per description, however often it is asked for, kept until shutdown.
GfxVertexLayoutObject *GfxVertexLayoutObject_Get(const GfxVkVertexLayout *description);
struct GfxBlendObject : GfxObject
{
	enum { Kind = GFXOBJ_BLEND };
	const GfxVkBlendState *state;
};
struct GfxDepthStencilObject : GfxObject
{
	enum { Kind = GFXOBJ_DEPTH_STENCIL };
	const GfxVkDepthStencilState *state;
};
struct GfxRasterizerObject : GfxObject
{
	enum { Kind = GFXOBJ_RASTERIZER };
	const GfxVkRasterizerState *state;
};

// A point in the GPU's work, for the CPU to ask whether it has been passed (Direct3D's event queries); and, for an occlusion
// query, how many pixels drawn between its beginning and there passed the depth test.
struct GfxQueryObject : GfxObject
{
	enum { Kind = GFXOBJ_QUERY };
	VkQueryPool pool;              // of one; null for an event
	volatile u64 point;            // GfxVk_Point when it was last ended, 0 before
};
GfxQueryObject *GfxQueryObject_Create(bool occlusion = false);

// What dx_swapChain points at: the engine asks whether there is one. The swap chain itself is the device's (GfxVkSwapChain).
struct GfxSwapChainObject : GfxObject
{
	enum { Kind = GFXOBJ_SWAP_CHAIN };
};
GfxSwapChainObject *GfxSwapChainObject_Create();

// What dx_device points at, for the same reason. The device itself is gfxVk.
struct GfxDeviceObject : GfxObject
{
	enum { Kind = GFXOBJ_DEVICE };
};
GfxDeviceObject *GfxDeviceObject_Create();

// A picture on its way back to the CPU (Direct3D's staging textures): memory the GPU copies an image of four bytes a texel to.
struct GfxReadBackObject : GfxObject
{
	enum { Kind = GFXOBJ_READ_BACK };
	GfxVkBuffer buffer;            // zero until it is copied to, and a row larger than the picture
	u32 width, height, rowPitch;
	volatile u64 point;            // GfxVk_Point when it was last copied to, 0 before
};
GfxReadBackObject *GfxReadBackObject_Create(u32 width, u32 height);

GfxBlendObject *GfxBlendObject_Get(const GfxVkBlendState *description);
GfxDepthStencilObject *GfxDepthStencilObject_Get(const GfxVkDepthStencilState *description);
GfxRasterizerObject *GfxRasterizerObject_Get(const GfxVkRasterizerState *description);
// After the GPU is idle: the shared ones (shaders, layouts, states), and whatever the engine never releases.
void GfxObjects_Shutdown();
