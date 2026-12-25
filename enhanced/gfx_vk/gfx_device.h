// gfx_vk/gfx_device.h: the device the renderer draws with, on Vulkan.
//
// In the original, a GfxCmdBufState draws through the device at its +0x40B8: an ID3D11DeviceContext on PC, and
// Treyarch's own GfxDevice class (over Sony's Gnm) in the PS4 builds, with the renderer's device-layer functions
// (R_SetShaderTexture, R_SetConstantBuffer, R_DrawIndexedPrimitive, ...) written against it. This is that device for
// Vulkan: the same operations the device-layer functions perform, recorded straight into a Vulkan command buffer.
// The enhanced versions of the device-layer functions call it in place of Direct3D (docs/vulkan.md, "The seam").
//
// It keeps what Direct3D kept for the game and Vulkan does not: what is bound. State changes only mark what
// changed; a draw or dispatch builds what it needs from the marks (a pipeline looked up by the state in force,
// descriptor sets for the stages whose bindings changed, the render pass when the targets changed).
#pragma once

#include "vk_device.h"

enum GfxVkStage : u32
{
	GFXVK_VS,
	GFXVK_PS,
	GFXVK_GS,
	GFXVK_HS,
	GFXVK_DS,
	GFXVK_GRAPHICS_STAGES,
	GFXVK_CS = GFXVK_GRAPHICS_STAGES,
	GFXVK_STAGES,
};

// Where a shader's registers live in its stage's descriptor set. A graphics stage's set number is its GfxVkStage;
// a compute shader uses set 0. The shader conversion (docs/vulkan.md, "Shaders") writes its SPIR-V to this.
enum
{
	GFXVK_CONSTANT_SLOTS = 16,     // b0-b15 -> bindings 0-15, uniform buffers
	GFXVK_SAMPLER_SLOTS = 16,      // s0-s15 -> bindings 16-31
	GFXVK_RESOURCE_SLOTS = 64,     // t0-t63 -> bindings 32-95: sampled images, read-only storage buffers
	GFXVK_UNORDERED_SLOTS = 8,     // u0-u7  -> bindings 96-103: storage images and buffers
	GFXVK_BINDING_SAMPLER = 16,
	GFXVK_BINDING_RESOURCE = 32,
	GFXVK_BINDING_UNORDERED = 96,
	GFXVK_BINDING_COUNTER = 104,   // the hidden counter of u0-u7 -> bindings 104-111
	GFXVK_BINDINGS = 112,
	// a buffer the shader declares with a texel format is a texel buffer in its t or u binding
	GFXVK_VERTEX_STREAMS = 4,      // the engine's streams 0-2, and its stream 15 (per instance) as 3
	GFXVK_VERTEX_ATTRIBUTES = 16,
};

enum { GFXVK_CONSTANTS_ALL = 0xFFFF };

// The constant buffers the engine gives new contents for almost every draw (its shared ones, 1, 3 and 8): a descriptor set gets
// their place as it is bound, so that it isn't made again for each. Every GPU allows 8 of these in a pipeline, which this is.
inline bool GfxVkConstants_AreDynamic(GfxVkStage stage, u32 slot)
{
	const u32 slots = stage == GFXVK_VS || stage == GFXVK_PS || stage == GFXVK_CS ? 1u << 1 | 1u << 3 | 1u << 8
		: stage == GFXVK_DS || stage == GFXVK_GS ? 1u << 1 : 0;
	return slots >> slot & 1;
}

struct GfxVkShaderBinding
{
	u32 binding;
	VkDescriptorType type;
};

struct GfxVkShader
{
	u32 id;                        // unique for the life of the process: what pipeline keys hold
	GfxVkStage stage;
	bool writes;                   // it has read-write resources
	VkShaderModule module;
	VkDescriptorSetLayout setLayout;
	u32 bindingCount;
	GfxVkShaderBinding bindings[GFXVK_BINDINGS];
	u32 patchControlPoints;        // hull shaders
	// How much of the constant buffer in each slot it can read, in bytes: 0 none, GFXVK_CONSTANTS_ALL as much as there is.
	u16 constantSizes[GFXVK_CONSTANT_SLOTS];
	VkPipelineLayout computeLayout;  // compute shaders: made with the shader
	VkPipeline computePipeline;
};

struct GfxVkBlendState
{
	u32 id;
	bool alphaToCoverage;
	VkPipelineColorBlendAttachmentState targets[GFXVK_MAX_COLOR_TARGETS];
};

struct GfxVkDepthStencilState
{
	u32 id;
	bool depthTest, depthWrite, stencilTest;
	VkCompareOp depthCompare;
	VkStencilOpState front, back;  // the reference is set per draw
};

struct GfxVkRasterizerState
{
	u32 id;
	VkPolygonMode polygonMode;
	VkCullModeFlags cullMode;
	bool frontCounterClockwise;
	bool depthClip;                // false: depth clamp
	float depthBias, depthBiasClamp, slopeScaledDepthBias;
};

struct GfxVkVertexLayout
{
	u32 id;
	u32 attributeCount;
	VkVertexInputAttributeDescription attributes[GFXVK_VERTEX_ATTRIBUTES];
	u32 streamCount;
	VkVertexInputRate streamRate[GFXVK_VERTEX_STREAMS];
};

GfxVkShader *GfxVkShader_Create(GfxVkStage stage, const u32 *spirv, u32 wordCount,
	const GfxVkShaderBinding *bindings, u32 bindingCount, u32 patchControlPoints);
void GfxVkShader_Destroy(GfxVkShader *shader);  // not while a queued frame uses it
// The state objects are made once from a description (id ignored) and live until shutdown, as the game's do.
const GfxVkBlendState *GfxVkBlendState_Create(const GfxVkBlendState *description);
const GfxVkDepthStencilState *GfxVkDepthStencilState_Create(const GfxVkDepthStencilState *description);
const GfxVkRasterizerState *GfxVkRasterizerState_Create(const GfxVkRasterizerState *description);
const GfxVkVertexLayout *GfxVkVertexLayout_Create(const GfxVkVertexLayout *description);
void GfxVkPipelines_Shutdown();
u32 GfxVkPipelines_Count();

struct GfxVkPipelineKey
{
	u32 shaders[GFXVK_GRAPHICS_STAGES];
	u32 vertexLayout, blend, depthStencil, rasterizer;
	u32 topologyClass;             // VkPrimitiveTopology of the class; the exact topology is set per draw
	u32 patchControlPoints;
	u32 colorCount;
	u32 colorFormats[GFXVK_MAX_COLOR_TARGETS];
	u32 depthFormat;
	u32 samples;
};

struct GfxVkPipeline
{
	GfxVkPipelineKey key;
	VkPipeline pipeline;
	VkPipelineLayout layout;
};

struct GfxVkStageBindings
{
	VkBuffer constantBuffer[GFXVK_CONSTANT_SLOTS];
	VkDeviceSize constantOffset[GFXVK_CONSTANT_SLOTS];
	VkDeviceSize constantRange[GFXVK_CONSTANT_SLOTS];
	VkSampler samplers[GFXVK_SAMPLER_SLOTS];
	GfxVkView resources[GFXVK_RESOURCE_SLOTS];
	GfxVkView unordered[GFXVK_UNORDERED_SLOTS];
	VkDescriptorSet set;           // made of these, for the stage's shader
	VkDeviceSize written[GFXVK_CONSTANT_SLOTS];  // the ranges it has of the dynamic constant buffers
	bool dirty;                    // it has to be made again
	bool rebind;                   // it only has to be bound again
};

// What a colour or depth-stencil slot draws to: one mip level and some slices of an image, in the view's own format (which
// can be the sRGB one of an image that is read as plain).
struct GfxVkTarget
{
	GfxVkImage *image;
	VkImageView view;
	VkFormat format;
	u32 width, height;             // the mip level's
	u32 layerCount;
};

class GfxDevice
{
public:
	// Recording. One device records one command buffer at a time (the render thread's, or a worker's own).
	void Begin(VkCommandBuffer commands);
	// The next frame's commands, or more of this one's, with everything that was set and bound still so, as a Direct3D
	// context keeps it.
	void Continue(VkCommandBuffer commands, bool sameFrame = false);
	void End();

	// Whole images, or views of them. A target may be null.
	void SetRenderTargets(u32 colorCount, GfxVkImage *const *color, GfxVkImage *depth);
	void SetRenderTargets(u32 colorCount, const GfxVkTarget *color, const GfxVkTarget *depth);
	void ClearColor(GfxVkImage *image, const float *rgba);
	void ClearColor(const GfxVkTarget *target, const float *rgba);
	void ClearDepthStencil(GfxVkImage *image, bool clearDepth, float depth, bool clearStencil, u8 stencil);
	void ClearDepthStencil(const GfxVkTarget *target, bool clearDepth, float depth, bool clearStencil, u8 stencil);
	void SetViewport(const int *rect, float minDepth, float maxDepth);
	void SetScissor(const int *rect);
	void SetRenderStates(const GfxVkBlendState *blend, const GfxVkDepthStencilState *depthStencil,
		const GfxVkRasterizerState *rasterizer, u8 stencilRef);
	void SetBlend(const GfxVkBlendState *blend) { SetRenderStates(blend, depthStencil, rasterizer, stencilRef); }
	void SetDepthStencil(const GfxVkDepthStencilState *state, u8 ref) { SetRenderStates(blend, state, rasterizer, ref); }
	void SetShader(GfxVkStage stage, const GfxVkShader *shader);
	void SetVertexLayout(const GfxVkVertexLayout *layout);
	void SetTopology(VkPrimitiveTopology topology);
	void SetVertexBuffer(u32 stream, VkBuffer buffer, VkDeviceSize offset, u32 stride);
	void SetIndexBuffer(VkBuffer buffer, VkDeviceSize offset, VkIndexType type);

	void SetConstants(GfxVkStage stage, u32 slot, VkBuffer buffer, VkDeviceSize offset, VkDeviceSize range);
	// Copies constants into the frame's upload ring and binds them to a slot of every stage (the game's constant
	// buffers are shared by all stages: R_SetConstantBuffer, R_FlushConstantBuffers).
	bool UploadConstants(u32 slot, const void *data, u32 size);
	// How much of the buffer in a slot the stage's shader reads (GfxVkShader::constantSizes)
	u32 ConstantsRead(GfxVkStage stage, u32 slot) const { return shaders[stage] ? shaders[stage]->constantSizes[slot] : 0; }
	void SetSampler(GfxVkStage stage, u32 slot, VkSampler sampler);
	// Everything a slot can hold, at once; null empties it. A buffer's view can carry both a range and texels: the
	// shader's declaration decides which is used.
	void SetResource(GfxVkStage stage, u32 slot, const GfxVkView *view);
	void SetUnordered(GfxVkStage stage, u32 slot, const GfxVkView *view);
	void SetCounter(GfxVkBuffer *counter, u32 value);
	// While set, dispatches and draws that write the same resources are not made to wait for each other (the engine
	// says when that is safe: 141DC7F90, 141DC8040).
	bool SetOverlap(bool overlapping);  // returns what it was
	void SetTexture(GfxVkStage stage, u32 slot, GfxVkImage *image, VkImageView view);
	void SetBuffer(GfxVkStage stage, u32 slot, GfxVkBuffer *buffer, VkDeviceSize offset, VkDeviceSize range);
	// The same slots for a buffer the shader declares with a texel format.
	void SetTypedBuffer(GfxVkStage stage, u32 slot, VkBufferView view);
	void SetUnorderedTypedBuffer(GfxVkStage stage, u32 slot, VkBufferView view);
	// The counter of the read-write buffer in a slot; setting the slot's buffer unbinds it.
	void SetUnorderedCounter(GfxVkStage stage, u32 slot, GfxVkBuffer *counter);
	void SetUnorderedTexture(GfxVkStage stage, u32 slot, GfxVkImage *image, VkImageView view);
	void SetUnorderedBuffer(GfxVkStage stage, u32 slot, GfxVkBuffer *buffer, VkDeviceSize offset,
		VkDeviceSize range);

	bool Draw(u32 vertexCount, u32 instanceCount, u32 firstVertex, u32 firstInstance);
	bool DrawIndexed(u32 indexCount, u32 instanceCount, u32 firstIndex, int vertexOffset, u32 firstInstance);
	// Arguments as Direct3D's and Vulkan's agree: index count, instance count, first index, vertex offset, first instance.
	bool DrawIndexedIndirect(VkBuffer arguments, VkDeviceSize offset);
	bool Dispatch(u32 x, u32 y, u32 z);
	bool DispatchIndirect(VkBuffer arguments, VkDeviceSize offset);  // three counts of groups, as both APIs have them
	// What a shader could write, set to a value without one, in order with the shaders around it.
	void ClearUnordered(GfxVkImage *image, const VkImageSubresourceRange *range, const VkClearColorValue *value);
	void ClearUnordered(GfxVkBuffer *buffer, VkDeviceSize offset, VkDeviceSize size, u32 value);
	void CopyImageToBuffer(GfxVkImage *image, GfxVkBuffer *buffer);
	void CopyImage(GfxVkImage *to, GfxVkImage *from);  // all of it, to one of the same shape
	void CopyLevels(GfxVkImage *to, u32 toLevel, GfxVkImage *from, u32 fromLevel, u32 count);  // of the first slice
	void WriteImage(GfxVkImage *to, VkBuffer from, u32 count, const VkBufferImageCopy *parts);  // parts that don't overlap
	// Counts the pixels of draws from here on that pass the depth test. One at a time; ends with the commands at the latest.
	void BeginOcclusion(VkQueryPool query);
	void EndOcclusion();
	// For commands recorded beside the device's own: ends the pass in progress first (the next draw resumes it).
	void EndPass() { EndRendering(); }
	VkCommandBuffer Commands() const { return cmd; }

	u32 drawCount, dispatchCount, pipelineBinds, descriptorSets, renderPasses;
	GfxVkStageBindings bindings[GFXVK_STAGES];

private:
	bool BeginRendering();
	void EndRendering();
	void WaitForWrites();
	bool PrepareIndexed();
	bool PrepareDispatch();
	void WaitForAllWrites();
	void WaitForTransfer();
	void ClearView(const GfxVkTarget *target, VkImageAspectFlags aspects, const VkClearValue *value);
	bool PrepareImages(u32 firstStage, u32 stageCount);
	bool BindDescriptors(u32 firstStage, u32 stageCount, VkPipelineBindPoint bindPoint, VkPipelineLayout layout);
	bool FlushDraw();

	VkCommandBuffer cmd;
	bool rendering;
	VkQueryPool occlusion;         // being counted, or null
	u32 colorCount;
	GfxVkTarget color[GFXVK_MAX_COLOR_TARGETS];
	GfxVkTarget depth;             // no image: none

	const GfxVkShader *shaders[GFXVK_STAGES];
	const GfxVkVertexLayout *vertexLayout;
	const GfxVkBlendState *blend;
	const GfxVkDepthStencilState *depthStencil;
	const GfxVkRasterizerState *rasterizer;
	VkPrimitiveTopology topology;
	const GfxVkPipeline *pipeline;
	VkPipeline boundPipeline;
	VkPipelineLayout boundLayout;

	VkViewport viewport;
	VkRect2D scissor;
	bool viewportEmpty;            // nothing is drawn: Vulkan has no viewport without an area
	u32 stencilRef;
	VkBuffer vertexBuffer[GFXVK_VERTEX_STREAMS];
	VkDeviceSize vertexOffset[GFXVK_VERTEX_STREAMS];
	VkDeviceSize vertexStride[GFXVK_VERTEX_STREAMS];
	VkBuffer indexBuffer;
	VkDeviceSize indexOffset;
	VkIndexType indexType;

	bool pipelineDirty, viewportDirty, scissorDirty, stencilDirty, topologyDirty, vertexDirty, indexDirty;
	bool imagesDirty;
	bool shaderWrites;             // a dispatch or draw since the last barrier may have written resources
	bool overlap;
};

const GfxVkPipeline *GfxVkPipeline_Get(const GfxVkPipelineKey *key, const GfxVkShader *const *shaders,
	const GfxVkVertexLayout *layout, const GfxVkBlendState *blend, const GfxVkDepthStencilState *depthStencil,
	const GfxVkRasterizerState *rasterizer);
