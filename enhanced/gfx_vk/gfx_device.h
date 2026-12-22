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
	GFXVK_VERTEX_STREAMS = 8,
	GFXVK_VERTEX_ATTRIBUTES = 16,
};

struct GfxVkShaderBinding
{
	u32 binding;
	VkDescriptorType type;
};

struct GfxVkShader
{
	u32 id;                        // unique for the life of the process: what pipeline keys hold
	GfxVkStage stage;
	VkShaderModule module;
	VkDescriptorSetLayout setLayout;
	u32 bindingCount;
	GfxVkShaderBinding bindings[GFXVK_BINDINGS];
	u32 patchControlPoints;        // hull shaders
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
	bool dirty;
};

class GfxDevice
{
public:
	// Recording. One device records one command buffer at a time (the render thread's, or a worker's own).
	void Begin(VkCommandBuffer commands);
	void End();

	void SetRenderTargets(u32 colorCount, GfxVkImage *const *color, GfxVkImage *depth);
	void ClearColor(GfxVkImage *image, const float *rgba);
	void ClearDepthStencil(GfxVkImage *image, bool clearDepth, float depth, bool clearStencil, u8 stencil);
	void SetViewport(const int *rect, float minDepth, float maxDepth);
	void SetScissor(const int *rect);
	void SetRenderStates(const GfxVkBlendState *blend, const GfxVkDepthStencilState *depthStencil,
		const GfxVkRasterizerState *rasterizer, u8 stencilRef);
	void SetShader(GfxVkStage stage, const GfxVkShader *shader);
	void SetVertexLayout(const GfxVkVertexLayout *layout);
	void SetTopology(VkPrimitiveTopology topology);
	void SetVertexBuffer(u32 stream, VkBuffer buffer, VkDeviceSize offset, u32 stride);
	void SetIndexBuffer(VkBuffer buffer, VkDeviceSize offset, VkIndexType type);

	void SetConstants(GfxVkStage stage, u32 slot, VkBuffer buffer, VkDeviceSize offset, VkDeviceSize range);
	// Copies constants into the frame's upload ring and binds them to a slot of every stage (the game's constant
	// buffers are shared by all stages: R_SetConstantBuffer, R_FlushConstantBuffers).
	bool UploadConstants(u32 slot, const void *data, u32 size);
	void SetSampler(GfxVkStage stage, u32 slot, VkSampler sampler);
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
	bool Dispatch(u32 x, u32 y, u32 z);
	void CopyImageToBuffer(GfxVkImage *image, GfxVkBuffer *buffer);

	u32 drawCount, dispatchCount, pipelineBinds, descriptorSets, renderPasses;

private:
	bool BeginRendering();
	void EndRendering();
	bool PrepareImages(u32 firstStage, u32 stageCount);
	bool BindDescriptors(u32 firstStage, u32 stageCount, VkPipelineBindPoint bindPoint, VkPipelineLayout layout);
	bool FlushDraw();

	VkCommandBuffer cmd;
	bool rendering;
	u32 colorCount;
	GfxVkImage *color[GFXVK_MAX_COLOR_TARGETS];
	GfxVkImage *depth;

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
	u32 stencilRef;
	VkBuffer vertexBuffer[GFXVK_VERTEX_STREAMS];
	VkDeviceSize vertexOffset[GFXVK_VERTEX_STREAMS];
	VkDeviceSize vertexStride[GFXVK_VERTEX_STREAMS];
	VkBuffer indexBuffer;
	VkDeviceSize indexOffset;
	VkIndexType indexType;

	GfxVkStageBindings bindings[GFXVK_STAGES];
	bool pipelineDirty, viewportDirty, scissorDirty, stencilDirty, topologyDirty, vertexDirty, indexDirty;
	bool imagesDirty;
};

const GfxVkPipeline *GfxVkPipeline_Get(const GfxVkPipelineKey *key, const GfxVkShader *const *shaders,
	const GfxVkVertexLayout *layout, const GfxVkBlendState *blend, const GfxVkDepthStencilState *depthStencil,
	const GfxVkRasterizerState *rasterizer);
