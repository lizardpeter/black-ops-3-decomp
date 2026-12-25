// The objects behind the engine's device pointers (gfx_object.h).

#include "gfx_object.h"

#include <string.h>

#include "disk_cache.h"
#include "dxbc_convert.h"
#include "gfx_context.h"
#include "gfx_format.h"
#include "vk_platform.h"

// ---- the method table --------------------------------------------------------------------------------------
enum
{
	METHOD_COUNT = 128,            // more than any Direct3D 11 interface the renderer uses
};

static int QueryInterface(GfxObject *, const void *, void **out)
{
	if (out)
		*out = nullptr;
	return (int)0x80004002;        // E_NOINTERFACE
}

static unsigned int AddRef(GfxObject *object)
{
	return (unsigned int)__atomic_add_fetch(&object->references, 1, __ATOMIC_RELAXED);
}

static unsigned int Release(GfxObject *object)
{
	return (unsigned int)GfxObject_Release(object);
}

template <u32 Slot>
static void NotOurs(GfxObject *object)
{
	GfxVk_SetError("a Direct3D method was called on a Vulkan object of kind", (int)object->kind);
	GfxVk_SetError("the method", (int)Slot);
	__builtin_trap();
}

template <u32... Slots>
struct MethodList
{
	typedef void (*Method)();
	static const Method methods[sizeof...(Slots)];
};
template <u32... Slots>
const typename MethodList<Slots...>::Method MethodList<Slots...>::methods[sizeof...(Slots)] = {
	Slots == 0 ? (Method)QueryInterface : Slots == 1 ? (Method)AddRef : Slots == 2 ? (Method)Release
		: (Method)NotOurs<Slots>...};

template <u32 Count, u32... Slots>
struct MakeMethods : MakeMethods<Count - 1, Count - 1, Slots...>
{
};
template <u32... Slots>
struct MakeMethods<0, Slots...>
{
	typedef MethodList<Slots...> List;
};
#define s_methods ((const void *const *)MakeMethods<METHOD_COUNT>::List::methods)

// Every object there is, for the end: the engine leaves some to the process's, which Direct3D doesn't mind.
static GfxObject *s_objects;
static volatile bool s_objectsLock;

struct ObjectsLock
{
	ObjectsLock()
	{
		while (__atomic_test_and_set(&s_objectsLock, __ATOMIC_ACQUIRE))
			;
	}
	~ObjectsLock()
	{
		__atomic_clear(&s_objectsLock, __ATOMIC_RELEASE);
	}
};

static void AddObject(GfxObject *object)
{
	ObjectsLock lock;
	object->next = s_objects;
	object->previous = nullptr;
	if (s_objects)
		s_objects->previous = object;
	s_objects = object;
}

static void RemoveObject(GfxObject *object)
{
	ObjectsLock lock;
	if (object->next)
		object->next->previous = object->previous;
	(object->previous ? object->previous->next : s_objects) = object->next;
}

template <typename T>
static T *NewObject()
{
	T *object = (T *)GfxVkPlatform_Alloc(sizeof(T));
	if (!object)
	{
		GfxVk_SetError("out of memory", 0);
		return nullptr;
	}
	object->methods = s_methods;
	object->references = 1;
	object->kind = (GfxObjectKind)T::Kind;
	AddObject(object);
	return object;
}

GfxContext *GfxContext_Create()
{
	return NewObject<GfxContext>();
}

GfxQueryObject *GfxQueryObject_Create(bool occlusion)
{
	VkQueryPool pool = VK_NULL_HANDLE;
	if (occlusion)
	{
		VkQueryPoolCreateInfo info = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
		info.queryType = VK_QUERY_TYPE_OCCLUSION;
		info.queryCount = 1;
		const VkResult result = vk.CreateQueryPool(gfxVk.device, &info, nullptr, &pool);
		if (result != VK_SUCCESS)
		{
			GfxVk_SetError("vkCreateQueryPool", result);
			return nullptr;
		}
	}
	GfxQueryObject *object = NewObject<GfxQueryObject>();
	if (object)
		object->pool = pool;
	else
		GfxVkQueries_Destroy(pool);
	return object;
}

GfxSwapChainObject *GfxSwapChainObject_Create()
{
	return NewObject<GfxSwapChainObject>();
}

GfxDeviceObject *GfxDeviceObject_Create()
{
	return NewObject<GfxDeviceObject>();
}

// Reading memory the CPU doesn't cache is many times slower, so cached memory is asked for when the buffer can be in it.
static bool CreateReadBackBuffer(GfxVkBuffer *buffer, VkDeviceSize size)
{
	VkBufferCreateInfo info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
	info.size = size;
	info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	VkResult result = vk.CreateBuffer(gfxVk.device, &info, nullptr, &buffer->buffer);
	if (result != VK_SUCCESS)
	{
		GfxVk_SetError("vkCreateBuffer", result);
		return false;
	}
	VkMemoryRequirements requirements;
	vk.GetBufferMemoryRequirements(gfxVk.device, buffer->buffer, &requirements);
	const VkMemoryPropertyFlags wanted = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
	VkMemoryPropertyFlags properties = wanted;
	for (u32 i = 0; i < gfxVk.memory.memoryTypeCount; i++)
		if ((requirements.memoryTypeBits >> i & 1)
			&& (~gfxVk.memory.memoryTypes[i].propertyFlags & (wanted | VK_MEMORY_PROPERTY_HOST_CACHED_BIT)) == 0)
			properties = wanted | VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
	if (!GfxVkMemory_Alloc(&requirements, properties, &buffer->allocation))
		return false;
	result = vk.BindBufferMemory(gfxVk.device, buffer->buffer, buffer->allocation.memory, buffer->allocation.offset);
	if (result != VK_SUCCESS)
	{
		GfxVk_SetError("vkBindBufferMemory", result);
		return false;
	}
	buffer->size = size;
	buffer->usage = info.usage;
	return true;
}

GfxReadBackObject *GfxReadBackObject_Create(u32 width, u32 height)
{
	GfxReadBackObject *object = NewObject<GfxReadBackObject>();
	if (!object)
		return nullptr;
	object->width = width;
	object->height = height;
	object->rowPitch = width * 4;
	const VkDeviceSize size = ((VkDeviceSize)height + 2) * object->rowPitch + 4;
	if (!CreateReadBackBuffer(&object->buffer, size))
	{
		GfxObject_Release(object);
		return nullptr;
	}
	memset(object->buffer.allocation.mapped, 0, size);
	return object;
}

GfxObject *GfxObject_Check(void *pointer, GfxObjectKind kind)
{
	GfxObject *object = (GfxObject *)pointer;
	if (!object)
		return nullptr;
	if (object->methods != s_methods || object->kind != kind)
	{
		GfxVk_SetError("an object that isn't what the renderer expects", (int)kind);
		return nullptr;
	}
	return object;
}

void GfxObject_AddRef(GfxObject *object)
{
	if (object)
		AddRef(object);
}

static void DestroyBuffers(GfxBufferObject *buffer)
{
	for (u32 i = 0; i < buffer->copyCount; i++)
	{
		GfxVkBuffer_Destroy(&buffer->copies[i]->buffer);
		GfxVkPlatform_Free(buffer->copies[i]);
	}
	GfxVkPlatform_Free(buffer->copies);
}

static void Destroy(GfxObject *object)
{
	switch (object->kind)
	{
	case GFXOBJ_BUFFER:
		DestroyBuffers((GfxBufferObject *)object);
		break;
	case GFXOBJ_TEXTURE:
		GfxVkImage_Destroy(&((GfxTextureObject *)object)->image);
		break;
	case GFXOBJ_VIEW:
	{
		GfxViewObject *view = (GfxViewObject *)object;
		GfxVkViews_Destroy(view->view.imageView, view->view.bufferView);
		GfxVkBuffer_Destroy(&view->counter);
		GfxObject_Release(view->resource);
		break;
	}
	case GFXOBJ_TARGET:
	{
		GfxTargetObject *target = (GfxTargetObject *)object;
		GfxVkViews_Destroy(target->target.view, VK_NULL_HANDLE);
		GfxObject_Release(target->texture);
		break;
	}
	case GFXOBJ_CONTEXT:
		((GfxContext *)object)->ReleaseAll();
		break;
	case GFXOBJ_QUERY:
		GfxVkQueries_Destroy(((GfxQueryObject *)object)->pool);
		break;
	case GFXOBJ_READ_BACK:
		GfxVkBuffer_Destroy(&((GfxReadBackObject *)object)->buffer);
		break;
	case GFXOBJ_SWAP_CHAIN:
	case GFXOBJ_DEVICE:
		break;
	case GFXOBJ_SAMPLER:           // the engine keeps one per sampler state until its end, when the GPU is idle
		vk.DestroySampler(gfxVk.device, ((GfxSamplerObject *)object)->sampler, nullptr);
		break;
	case GFXOBJ_SHADER:            // the lists below hold a reference to each of the others
	case GFXOBJ_VERTEX_LAYOUT:
	case GFXOBJ_BLEND:
	case GFXOBJ_DEPTH_STENCIL:
	case GFXOBJ_RASTERIZER:
		return;
	}
	RemoveObject(object);
	object->methods = nullptr;
	GfxVkPlatform_Free(object);
}

int GfxObject_Release(GfxObject *object)
{
	if (!object)
		return 0;
	const int left = __atomic_sub_fetch(&object->references, 1, __ATOMIC_ACQ_REL);
	if (left == 0)
		Destroy(object);
	return left;
}

// ---- buffers -----------------------------------------------------------------------------------------------
static bool AddCopy(GfxBufferObject *buffer)
{
	GfxBufferCopy *copy = (GfxBufferCopy *)GfxVkPlatform_Alloc(sizeof(GfxBufferCopy));
	GfxBufferCopy **grown = (GfxBufferCopy **)GfxVkPlatform_Realloc(buffer->copies, (buffer->copyCount + 1) * sizeof(copy));
	if (grown)
		buffer->copies = grown;
	if (!copy || !grown)
	{
		GfxVkPlatform_Free(copy);
		GfxVk_SetError("out of memory", 0);
		return false;
	}
	// the engine says what a buffer is for when it makes it, but binds some to more; desktop drivers place buffers the same
	// whatever they are for
	const VkBufferUsageFlags usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT
		| VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT
		| VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT
		| VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	if (!GfxVkBuffer_Create(&copy->buffer, (buffer->size + 3) & ~3u, usage, buffer->dynamic ? GFXVK_MEMORY_UPLOAD : GFXVK_MEMORY_GPU))
	{
		GfxVkPlatform_Free(copy);
		return false;
	}
	if (buffer->dynamic)
		memset(copy->buffer.allocation.mapped, 0, buffer->size);
	buffer->copies[buffer->copyCount++] = copy;
	return true;
}

GfxBufferObject *GfxBufferObject_Create(u32 size, bool dynamic, const void *data)
{
	GfxBufferObject *buffer = NewObject<GfxBufferObject>();
	if (!buffer)
		return nullptr;
	buffer->size = size ? size : 4;
	buffer->dynamic = dynamic;
	buffer->constantSlot = -1;
	bool ok = AddCopy(buffer);
	if (ok && !dynamic)
		ok = GfxVkBuffer_Load(&buffer->copies[0]->buffer, data, buffer->size);
	else if (ok && data)
		memcpy(buffer->copies[0]->buffer.allocation.mapped, data, size);
	if (!ok)
	{
		GfxObject_Release(buffer);
		return nullptr;
	}
	return buffer;
}

static bool Idle(const GfxBufferCopy *copy)
{
	return !copy->usedFrame || copy->usedFrame + GFXVK_FRAMES <= gfxVk.frameNumber;
}

void *GfxBufferObject_Map(GfxBufferObject *buffer, bool discard)
{
	if (!buffer->dynamic)
	{
		GfxVk_SetError("writing to a buffer that isn't dynamic", 0);
		return nullptr;
	}
	if (discard && !Idle(buffer->copies[buffer->current]))
	{
		u32 next = 0;
		while (next < buffer->copyCount && !Idle(buffer->copies[next]))
			next++;
		if (next == buffer->copyCount && !AddCopy(buffer))
			return nullptr;
		buffer->current = next;
		__atomic_add_fetch(&buffer->moves, 1, __ATOMIC_RELEASE);
	}
	return buffer->copies[buffer->current]->buffer.allocation.mapped;
}

GfxVkBuffer *GfxBufferObject_Use(GfxBufferObject *buffer)
{
	GfxBufferCopy *copy = buffer->copies[buffer->current];
	copy->usedFrame = gfxVk.frameNumber;
	return &copy->buffer;
}

// ---- textures ----------------------------------------------------------------------------------------------
GfxTextureObject *GfxTextureObject_Create(const GfxVkImageParms *parms, const GfxVkPixels *pixels)
{
	GfxTextureObject *texture = NewObject<GfxTextureObject>();
	if (!texture)
		return nullptr;
	if (!GfxVkImage_Create(&texture->image, parms) || !GfxVkImage_Load(&texture->image, pixels))
	{
		GfxObject_Release(texture);
		return nullptr;
	}
	return texture;
}

// ---- views -------------------------------------------------------------------------------------------------
static VkImageView ImageView(const GfxVkImage *image, VkFormat format, VkImageViewType type, VkImageAspectFlags aspect,
	u32 firstMip, u32 mipCount, u32 firstLayer, u32 layerCount, VkImageUsageFlags usage, VkComponentMapping components)
{
	VkImageViewUsageCreateInfo use = {VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO};
	use.usage = usage;
	VkImageViewCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
	info.pNext = &use;
	info.components = components;
	info.image = image->image;
	info.viewType = type;
	info.format = format;
	info.subresourceRange = {aspect, firstMip, mipCount, firstLayer, layerCount};
	VkImageView view = VK_NULL_HANDLE;
	const VkResult result = vk.CreateImageView(gfxVk.device, &info, nullptr, &view);
	if (result != VK_SUCCESS)
		GfxVk_SetError("vkCreateImageView", result);
	return view;
}

GfxViewObject *GfxViewObject_CreateImage(GfxTextureObject *texture, VkFormat format, VkImageViewType type,
	VkImageAspectFlags aspect, u32 firstMip, u32 mipCount, u32 firstLayer, u32 layerCount, VkImageUsageFlags usage,
	VkComponentMapping components)
{
	GfxViewObject *view = NewObject<GfxViewObject>();
	if (!view)
		return nullptr;
	view->resource = texture;
	GfxObject_AddRef(texture);
	view->view.image = &texture->image;
	view->range = {aspect, firstMip, mipCount, firstLayer, layerCount};
	view->format = format;
	view->view.imageView = ImageView(&texture->image, format, type, aspect, firstMip, mipCount, firstLayer, layerCount,
		usage, components);
	if (!view->view.imageView)
	{
		GfxObject_Release(view);
		return nullptr;
	}
	return view;
}

// Points a buffer's view at the copy in use.
static bool FollowBuffer(GfxViewObject *view)
{
	GfxBufferObject *buffer = (GfxBufferObject *)view->resource;
	view->moves = __atomic_load_n(&buffer->moves, __ATOMIC_ACQUIRE);
	view->view.buffer = &buffer->copies[buffer->current]->buffer;
	if (view->texels == VK_FORMAT_UNDEFINED)
		return true;
	GfxVkViews_Destroy(VK_NULL_HANDLE, view->view.bufferView);
	view->view.bufferView = GfxVkBuffer_CreateView(view->view.buffer, view->texels, view->view.offset, view->view.range);
	return view->view.bufferView != VK_NULL_HANDLE;
}

GfxViewObject *GfxViewObject_CreateBuffer(GfxBufferObject *buffer, VkFormat texels, VkDeviceSize offset, VkDeviceSize range,
	bool counter)
{
	GfxViewObject *view = NewObject<GfxViewObject>();
	if (!view)
		return nullptr;
	view->resource = buffer;
	GfxObject_AddRef(buffer);
	view->texels = texels;
	view->view.offset = offset;
	view->view.range = range;
	bool ok = FollowBuffer(view);
	if (ok && counter)
	{
		static const u32 zero = 0;
		ok = GfxVkBuffer_Create(&view->counter, 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, GFXVK_MEMORY_GPU)
			&& GfxVkBuffer_Load(&view->counter, &zero, 4);
		view->view.counter = &view->counter;
	}
	if (!ok)
	{
		GfxObject_Release(view);
		return nullptr;
	}
	return view;
}

const GfxVkView *GfxViewObject_Use(GfxViewObject *view)
{
	if (view->resource->kind == GFXOBJ_BUFFER)
	{
		GfxBufferObject *buffer = (GfxBufferObject *)view->resource;
		if (buffer->dynamic && view->moves != __atomic_load_n(&buffer->moves, __ATOMIC_ACQUIRE))
			FollowBuffer(view);
		GfxBufferObject_Use(buffer);
	}
	return &view->view;
}

GfxTargetObject *GfxTargetObject_Create(GfxTextureObject *texture, VkFormat format, u32 mip, u32 firstLayer, u32 layerCount)
{
	GfxTargetObject *target = NewObject<GfxTargetObject>();
	if (!target)
		return nullptr;
	target->texture = texture;
	GfxObject_AddRef(texture);
	const VkExtent3D extent = GfxVkImage_LevelExtent(&texture->image, mip);
	target->target = {&texture->image, ImageView(&texture->image, format,
		layerCount > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D, texture->image.aspect, mip, 1, firstLayer,
		layerCount, texture->image.aspect & VK_IMAGE_ASPECT_COLOR_BIT ? VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT
		: VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, {}), format, extent.width, extent.height, layerCount};
	if (!target->target.view)
	{
		GfxObject_Release(target);
		return nullptr;
	}
	return target;
}

// ---- samplers, shaders, layouts, states --------------------------------------------------------------------
GfxSamplerObject *GfxSamplerObject_Create(const VkSamplerCreateInfo *info)
{
	GfxSamplerObject *sampler = NewObject<GfxSamplerObject>();
	if (sampler)
		sampler->sampler = GfxVkSampler_Create(info);
	return sampler && sampler->sampler ? sampler : nullptr;
}

struct ShaderEntry
{
	u8 hash[16];                   // the container's own, over its contents
	u32 length;
	GfxVkStage stage;
	GfxShaderObject *object;
};
static ShaderEntry *s_shaders;
static u32 s_shaderCount, s_shaderCapacity;
static volatile char s_shaderLock;

static GfxShaderObject *MakeShader(GfxVkStage stage, const void *bytecode, u32 length)
{
	DxbcShader converted;
	const GfxVkShaderKey key = GfxVkDiskCache_Key(bytecode, length);
	const bool kept = GfxVkDiskCache_LoadShader(&key, &converted);
	if (!kept && !Dxbc_Convert(bytecode, length, &converted))
	{
		GfxVk_SetError(converted.error, (int)converted.errorDetail);
		return nullptr;
	}
	GfxVkShader *shader = nullptr;
	if (converted.stage == stage)
		shader = GfxVkShader_Create(stage, converted.spirv, converted.wordCount, converted.bindings, converted.bindingCount, 0);
	else
		GfxVk_SetError("a shader for another stage", (int)converted.stage);
	if (shader)
	{
		u16 sizes[GFXVK_CONSTANT_SLOTS];
		Dxbc_ConstantSizes(bytecode, length, sizes);
		for (u32 slot = 0; slot < GFXVK_CONSTANT_SLOTS; slot++)
			if (shader->constantSizes[slot] && sizes[slot])
				shader->constantSizes[slot] = sizes[slot];
	}
	if (shader && !kept)
		GfxVkDiskCache_KeepShader(&key, &converted);  // takes the words
	else
		GfxVkPlatform_Free(converted.spirv);
	GfxShaderObject *object = shader ? NewObject<GfxShaderObject>() : nullptr;
	if (object)
		object->shader = shader;
	return object;
}

GfxShaderObject *GfxShaderObject_Get(GfxVkStage stage, const void *bytecode, u32 length)
{
	if (!bytecode || length < 20)
		return nullptr;
	const u8 *hash = (const u8 *)bytecode + 4;
	while (__atomic_test_and_set(&s_shaderLock, __ATOMIC_ACQUIRE))
		;
	GfxShaderObject *found = nullptr;
	for (u32 i = 0; i < s_shaderCount && !found; i++)
	{
		const ShaderEntry *entry = &s_shaders[i];
		if (entry->length == length && entry->stage == stage && !memcmp(entry->hash, hash, sizeof(entry->hash)))
			found = entry->object;
	}
	if (!found && s_shaderCount == s_shaderCapacity)
	{
		const u32 larger = s_shaderCapacity ? s_shaderCapacity * 2 : 1024;
		ShaderEntry *grown = (ShaderEntry *)GfxVkPlatform_Realloc(s_shaders, larger * sizeof(ShaderEntry));
		if (grown)
			s_shaders = grown, s_shaderCapacity = larger;
	}
	if (!found && s_shaderCount < s_shaderCapacity)
	{
		found = MakeShader(stage, bytecode, length);
		if (found)
		{
			ShaderEntry *entry = &s_shaders[s_shaderCount++];
			memcpy(entry->hash, hash, sizeof(entry->hash));
			entry->length = length;
			entry->stage = stage;
			entry->object = found;
		}
	}
	if (found)
		GfxObject_AddRef(found);  // the list keeps its own reference
	__atomic_clear(&s_shaderLock, __ATOMIC_RELEASE);
	return found;
}

template <typename Object, typename State>
struct StateList
{
	Object **objects;
	u32 count, capacity;
	volatile char lock;

	Object *Get(const State *description, const State *(*create)(const State *))
	{
		while (__atomic_test_and_set(&lock, __ATOMIC_ACQUIRE))
			;
		Object *found = nullptr;
		for (u32 i = 0; i < count && !found; i++)
		{
			State known = *objects[i]->state;
			known.id = description->id;
			if (!memcmp(&known, description, sizeof(State)))
				found = objects[i];
		}
		if (!found && count == capacity)
		{
			const u32 larger = capacity ? capacity * 2 : 64;
			Object **grown = (Object **)GfxVkPlatform_Realloc(objects, larger * sizeof(Object *));
			if (grown)
				objects = grown, capacity = larger;
		}
		if (!found && count < capacity)
		{
			const State *state = create(description);
			found = state ? NewObject<Object>() : nullptr;
			if (found)
			{
				found->state = state;
				objects[count++] = found;
			}
		}
		if (found)
			GfxObject_AddRef(found);  // the list's own reference keeps it
		__atomic_clear(&lock, __ATOMIC_RELEASE);
		return found;
	}
	void Free()
	{
		for (u32 i = 0; i < count; i++)
		{
			GfxVkPlatform_Free((void *)objects[i]->state);
			RemoveObject(objects[i]);
			GfxVkPlatform_Free(objects[i]);
		}
		GfxVkPlatform_Free(objects);
		objects = nullptr;
		count = capacity = 0;
	}
};
static StateList<GfxVertexLayoutObject, GfxVkVertexLayout> s_layouts;
static StateList<GfxBlendObject, GfxVkBlendState> s_blends;
static StateList<GfxDepthStencilObject, GfxVkDepthStencilState> s_depthStencils;
static StateList<GfxRasterizerObject, GfxVkRasterizerState> s_rasterizers;

GfxVertexLayoutObject *GfxVertexLayoutObject_Get(const GfxVkVertexLayout *description)
{
	return s_layouts.Get(description, GfxVkVertexLayout_Create);
}

GfxBlendObject *GfxBlendObject_Get(const GfxVkBlendState *description)
{
	return s_blends.Get(description, GfxVkBlendState_Create);
}

GfxDepthStencilObject *GfxDepthStencilObject_Get(const GfxVkDepthStencilState *description)
{
	return s_depthStencils.Get(description, GfxVkDepthStencilState_Create);
}

GfxRasterizerObject *GfxRasterizerObject_Get(const GfxVkRasterizerState *description)
{
	return s_rasterizers.Get(description, GfxVkRasterizerState_Create);
}

// What is left when the shared ones are gone, without regard to who still points at whom.
static void DestroyTheRest()
{
	while (GfxObject *object = s_objects)
	{
		if (object->kind == GFXOBJ_BUFFER)
			DestroyBuffers((GfxBufferObject *)object);
		else if (object->kind == GFXOBJ_TEXTURE)
			GfxVkImage_Destroy(&((GfxTextureObject *)object)->image);
		else if (object->kind == GFXOBJ_VIEW)
		{
			GfxVkViews_Destroy(((GfxViewObject *)object)->view.imageView, ((GfxViewObject *)object)->view.bufferView);
			GfxVkBuffer_Destroy(&((GfxViewObject *)object)->counter);
		}
		else if (object->kind == GFXOBJ_TARGET)
			GfxVkViews_Destroy(((GfxTargetObject *)object)->target.view, VK_NULL_HANDLE);
		else if (object->kind == GFXOBJ_QUERY)
			GfxVkQueries_Destroy(((GfxQueryObject *)object)->pool);
		else if (object->kind == GFXOBJ_SAMPLER)
			vk.DestroySampler(gfxVk.device, ((GfxSamplerObject *)object)->sampler, nullptr);
		s_objects = object->next;
		GfxVkPlatform_Free(object);
	}
}

void GfxObjects_Shutdown()
{
	for (u32 i = 0; i < s_shaderCount; i++)
	{
		GfxVkShader_Destroy(s_shaders[i].object->shader);
		RemoveObject(s_shaders[i].object);
		GfxVkPlatform_Free(s_shaders[i].object);
	}
	GfxVkPlatform_Free(s_shaders);
	s_shaders = nullptr;
	s_shaderCount = s_shaderCapacity = 0;
	s_layouts.Free();
	s_blends.Free();
	s_depthStencils.Free();
	s_rasterizers.Free();
	DestroyTheRest();
}
