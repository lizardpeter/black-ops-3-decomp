// What a render state binds and draws, on Vulkan: the functions of src/gfx_d3d/r_state.cpp that call the device (layer.h).
// What each does for the engine is described there; the comments here are about what differs.

#include "layer.h"

#include <string.h>

#include "universal/dvar.h"

extern const dvar_t *unk_1486BF690;

namespace gfxvk
{
static GfxViewObject *ViewAt(const void *pointer)
{
	return GfxObject_As<GfxViewObject>(*(void *const *)pointer);
}

// ---- textures and buffers ------------------------------------------------------------------------------------
static void SetSlot(char *state, unsigned int type, unsigned int slot, GfxViewObject *view)
{
	GfxVkStage stage;
	GfxContext *context = Context(state);
	if (context && StageOf(type, &stage))
		context->SetView(stage, slot, view);
}

void R_SetShaderTexture(char *state, MaterialShaderType type, unsigned int slot, const void *texture)
{
	const long long index = (long long)type * STATE_SLOTS_PER_SHADER_TYPE + slot;
	const void **textures = (const void **)(state + STATE_TEXTURES);
	if (textures[index] == texture)
		return;
	textures[index] = texture;
	((const void **)(state + STATE_BUFFERS))[index] = nullptr;
	SetSlot(state, type, slot, ViewAt(texture));
}

void R_SetBuffer(char *state, MaterialShaderType type, unsigned int slot, const void *buffer)
{
	const long long index = (long long)type * STATE_SLOTS_PER_SHADER_TYPE + slot;
	const void **buffers = (const void **)(state + STATE_BUFFERS);
	if (buffers[index] == buffer)
		return;
	buffers[index] = buffer;
	((const void **)(state + STATE_TEXTURES))[index] = nullptr;
	SetSlot(state, type, slot, ViewAt((const char *)buffer + GFX_BUFFER_SRV));
}

static void UnbindSlot(void *device, GfxVkStage stage, unsigned int slot)
{
	GfxContext *context = GfxObject_As<GfxContext>(device);
	if (context)
		context->SetView(stage, slot, nullptr);
}

void sub_141DEFC00(void *device, unsigned int slot)
{
	UnbindSlot(device, GFXVK_CS, slot);
}

void sub_141DECF50(void *device, unsigned int slot)
{
	UnbindSlot(device, GFXVK_VS, slot);
}

void sub_141DECF20(void *device, unsigned int slot)
{
	UnbindSlot(device, GFXVK_PS, slot);
}

void sub_141DEE310(char *state)
{
	if (!STATE_FIELD(state, STATE_DEVICE))
		return;
	for (unsigned int type = 0; type < SHADER_TYPES; type++)
	{
		for (unsigned int slot = 0; slot < STATE_SLOTS_PER_SHADER_TYPE; slot++)
		{
			void **buffer = (void **)(state + STATE_BUFFERS) + type * STATE_SLOTS_PER_SHADER_TYPE + slot;
			if (!*buffer)
				continue;
			SetSlot(state, type, slot, nullptr);
			*buffer = nullptr;
		}
	}
}

// The surface of a render target the state draws to: its only one, or for a target with several the one selected.
static char *TargetSurface(const char *state, unsigned long long renderTarget)
{
	char *target = (char *)gfx_renderTargetState + renderTarget * RENDER_TARGET_SIZE;
	const unsigned int surface = target[RENDER_TARGET_HAS_SURFACES] ? *(const unsigned int *)(state + STATE_TARGET_SURFACE) : 0;
	return target + (unsigned long long)surface * TARGET_SURFACE_SIZE;
}

static unsigned int TargetColorCount(unsigned int renderTarget)
{
	return *(const unsigned short *)((const char *)gfx_renderTargetState + (unsigned long long)renderTarget * RENDER_TARGET_SIZE
		+ RENDER_TARGET_COLOR_COUNT);
}

void sub_141DEE0A0(char *state, unsigned short renderTarget, unsigned char texture)
{
	void **bound = (void **)(TargetSurface(state, renderTarget) + TARGET_SURFACE_TEXTURES) + texture;
	if (!*bound)
		return;
	void **textures = (void **)(state + STATE_TEXTURES);
	for (unsigned int type = 0; type < SHADER_TYPES; type++)
	{
		for (unsigned int slot = 0; slot < STATE_SLOTS_PER_SHADER_TYPE; slot++, textures++)
		{
			if (*textures != (void *)bound)
				continue;
			*textures = nullptr;
			SetSlot(state, type, slot, nullptr);
		}
	}
}

void SetIndexBuffer(char *state, void *buffer)
{
	if (STATE_FIELD(state, STATE_INDEX_BUFFER) == buffer)
		return;
	STATE_FIELD(state, STATE_INDEX_BUFFER) = buffer;
	if (GfxContext *context = Context(state))
		context->SetIndexBuffer(GfxObject_As<GfxBufferObject>(buffer));
}

void sub_141D4A9C0(char *state)
{
	if (!state[STATE_NEEDS_RESET])
		return;
	const bool enabled = unk_1486F0DA7 != 0;
	state[STATE_NEEDS_RESET] = 0;
	if (!enabled)
		return;
	sub_141DEE880(state);
	gfxvk::sub_141DEE310(state);
	STATE_FIELD(state, STATE_INSTANCE_STREAM_BUFFER) = nullptr;
	*(unsigned long long *)(state + STATE_INSTANCE_STREAM_STRIDE) = 0;
	SetIndexBuffer(state, nullptr);
	*(unsigned int *)(state + STATE_RESET_COUNTER) = 0;
}

// ---- compute -------------------------------------------------------------------------------------------------
static unsigned int ThreadGroups(char *state, unsigned int count, unsigned int axis)
{
	if (!count)
		return 0;
	const unsigned int size = ((const unsigned int *)((char *)STATE_FIELD(state, STATE_COMPUTE_SHADER)
		+ COMPUTE_SHADER_GROUP_SIZE))[axis];
	return (count - 1 + size) / size;
}

void R_DispatchComputeShader(char *state, unsigned int x, unsigned int y, unsigned int z)
{
	x = ThreadGroups(state, x, 0);
	y = ThreadGroups(state, y, 1);
	z = ThreadGroups(state, z, 2);
	gfxvk::R_FlushConstantBuffers(state);
	if (GfxContext *context = Context(state))
		context->Dispatch(x, y, z);
}

void sub_141DED7F0(char *state, unsigned int x, unsigned int y, unsigned int z)
{
	gfxvk::R_DispatchComputeShader(state, x, y, z);
}

// Compute passes that write the same views without depending on each other. Vulkan needs no vendor's extension for it: the
// device leaves out the barriers between them.
void sub_141DC7F90(char *state)
{
	*(int *)(state + STATE_UAV_OVERLAP) = 1;
	if (Dvar_GetBool(unk_1486BF690))
	{
		struct
		{
			const void *resource;
			bool isTexture;
		} bindings[2] = {};
		for (unsigned int i = 0; i < 2; i++)
		{
			bindings[i].resource = &unk_15465FC80[i].view;
			bindings[i].isTexture = true;
		}
		gfxvk::R_SetPixelShaderUAVs(state, 6, 2, (const char *)bindings, unk_1430FACB0);
	}
	if (GfxContext *context = Context(state))
		context->device.SetOverlap(true);
}

void sub_141DC8040(char *state)
{
	*(int *)(state + STATE_UAV_OVERLAP) = 0;
	gfxvk::R_SetPixelShaderUAVs(state, 0, 0, nullptr, nullptr);
	if (GfxContext *context = Context(state))
		context->device.SetOverlap(false);
}

// ---- render states -------------------------------------------------------------------------------------------
void R_SetStateInternal(char *state, void *blendState, void *depthStencilState, void *rasterizerState,
	unsigned char stencilRef)
{
	if (STATE_FIELD(state, STATE_BLEND_STATE) == blendState && STATE_FIELD(state, STATE_DEPTH_STENCIL_STATE) == depthStencilState
		&& STATE_FIELD(state, STATE_RASTERIZER_STATE) == rasterizerState
		&& *(unsigned int *)(state + STATE_STENCIL_REF) == stencilRef)
		return;
	STATE_FIELD(state, STATE_BLEND_STATE) = blendState;
	STATE_FIELD(state, STATE_DEPTH_STENCIL_STATE) = depthStencilState;
	STATE_FIELD(state, STATE_RASTERIZER_STATE) = rasterizerState;
	*(unsigned int *)(state + STATE_STENCIL_REF) = stencilRef;
	if (GfxContext *context = Context(state))
		context->SetStates(GfxObject_As<GfxBlendObject>(blendState), GfxObject_As<GfxDepthStencilObject>(depthStencilState),
			GfxObject_As<GfxRasterizerObject>(rasterizerState), stencilRef);
}

// The three below make a state from the game's own bits, with nothing of Direct3D's in between (docs/vulkan.md has the
// bits). The device keeps one object per distinct state, so the engine's sorted lists of the ones made, and their limit of
// 64 (B0068), are not used.
static VkBlendFactor BlendFactor(unsigned int index)
{
	static const VkBlendFactor factors[12] = {
		VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_SRC_COLOR,
		VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
		VK_BLEND_FACTOR_DST_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA, VK_BLEND_FACTOR_DST_COLOR,
		VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR, VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA,
	};
	return index < 12 ? factors[index] : VK_BLEND_FACTOR_ZERO;  // P0076
}

static void BlendHalf(unsigned int bits, VkBlendFactor *source, VkBlendOp *op, VkBlendFactor *dest)
{
	static const VkBlendOp ops[8] = {VK_BLEND_OP_ADD, VK_BLEND_OP_ADD, VK_BLEND_OP_SUBTRACT, VK_BLEND_OP_REVERSE_SUBTRACT,
		VK_BLEND_OP_MIN, VK_BLEND_OP_MAX, VK_BLEND_OP_ADD, VK_BLEND_OP_ADD};
	const unsigned int operation = bits >> 4 & 7;
	*op = ops[operation];
	*source = operation ? BlendFactor(bits & 0xF) : VK_BLEND_FACTOR_ZERO;     // off: the target stays as it is
	*dest = operation ? BlendFactor(bits >> 7 & 0xF) : VK_BLEND_FACTOR_ONE;
}

void *R_HW_CreateBlendState(const GfxStateMap *stateMap)
{
	GfxVkBlendState description;
	memset(&description, 0, sizeof(description));
	for (unsigned int i = 0; i < GFXVK_MAX_COLOR_TARGETS; i++)
	{
		const unsigned int bits = stateMap->blend[stateMap->flags & 1 ? i : 0];
		VkPipelineColorBlendAttachmentState *target = &description.targets[i];
		target->blendEnable = (bits & 0x1C0) || (bits & 0xE0000);
		BlendHalf(bits >> 2, &target->srcColorBlendFactor, &target->colorBlendOp, &target->dstColorBlendFactor);
		BlendHalf(bits >> 13, &target->srcAlphaBlendFactor, &target->alphaBlendOp, &target->dstAlphaBlendFactor);
		target->colorWriteMask = bits >> 24 & 0xF;
	}
	return GfxBlendObject_Get(&description);
}

static VkStencilOpState StencilFace(unsigned int bits)
{
	// the game's operations and tests are Direct3D's numbers less one, which are Vulkan's
	VkStencilOpState face = {};
	face.passOp = (VkStencilOp)(bits >> 1 & 7);
	face.failOp = (VkStencilOp)(bits >> 4 & 7);
	face.depthFailOp = (VkStencilOp)(bits >> 7 & 7);
	face.compareOp = (VkCompareOp)(bits >> 10 & 7);
	face.compareMask = face.writeMask = 0xFF;
	return face;
}

void *R_HW_CreateDepthStencilState(const GfxStateMap *stateMap)
{
	static const VkCompareOp tests[8] = {VK_COMPARE_OP_ALWAYS, VK_COMPARE_OP_ALWAYS, VK_COMPARE_OP_GREATER, VK_COMPARE_OP_EQUAL,
		VK_COMPARE_OP_GREATER_OR_EQUAL, VK_COMPARE_OP_LESS, VK_COMPARE_OP_ALWAYS, VK_COMPARE_OP_ALWAYS};
	GfxVkDepthStencilState description;
	memset(&description, 0, sizeof(description));
	description.depthTest = (stateMap->depth & 0xE) != 0;
	description.depthWrite = stateMap->depth & 1;
	description.depthCompare = tests[stateMap->depth >> 1 & 7];
	description.stencilTest = (stateMap->stencilFront | stateMap->stencilBack) & 1;
	if (description.stencilTest)
	{
		description.front = StencilFace(stateMap->stencilFront);
		description.back = StencilFace(stateMap->stencilBack);
	}
	return GfxDepthStencilObject_Get(&description);
}

void *R_HW_CreateRasterizerState(const GfxStateMap *stateMap, unsigned char depthClip)
{
	static const VkCullModeFlags culls[4] = {VK_CULL_MODE_NONE, VK_CULL_MODE_BACK_BIT, VK_CULL_MODE_FRONT_BIT, VK_CULL_MODE_NONE};
	const unsigned int flags = stateMap->flags;
	GfxVkRasterizerState description;
	memset(&description, 0, sizeof(description));
	description.polygonMode = flags >> 5 & 1 ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
	description.cullMode = culls[flags >> 1 & 3];
	description.depthClip = depthClip != 0;
	const unsigned int bias = flags >> 3 & 3;
	if (bias == 3)
	{
		description.depthBias = -4.0f;
		description.slopeScaledDepthBias = -4.0f;
		description.depthBiasClamp = -0.1f;
	}
	else
	{
		description.depthBias = (float)(bias * 250);
		description.slopeScaledDepthBias = (float)bias * 2.0f;
		description.depthBiasClamp = (float)bias * 0.000001f;
	}
	return GfxRasterizerObject_Get(&description);
}

// ---- viewport and scissor ------------------------------------------------------------------------------------
void sub_141D4A790(void *device, const int *rect, float maxDepth, float minDepth)
{
	if (GfxContext *context = GfxObject_As<GfxContext>(device))
		context->device.SetViewport(rect, minDepth, maxDepth);
}

static void SetScissor(char *state, int x, int y, int width, int height)
{
	const int rect[4] = {x, y, width, height};
	if (GfxContext *context = Context(state))
		context->device.SetScissor(rect);
}

void sub_141DEE430(char *state)
{
	if (!*(int *)(state + STATE_SCISSOR_SET))
		return;
	*(int *)(state + STATE_SCISSOR_SET) = 0;
	SetScissor(state, 0, 0, 8192, 8192);
}

void R_FlushViewportAndScissorUnconditional(char *state)
{
	int rect[4];
	if (state[STATE_VIEWPORT_SET] == 1)
	{
		rect[0] = 0;
		rect[1] = 0;
		rect[2] = *(int *)(state + STATE_VIEWPORT_WIDTH);
		rect[3] = *(int *)(state + STATE_VIEWPORT_HEIGHT);
	}
	else
	{
		memcpy(rect, state + STATE_VIEWPORT_RECT, sizeof(rect));
	}
	int *sent = (int *)(state + STATE_VIEWPORT_SENT);
	if (memcmp(rect, sent, sizeof(rect)))
	{
		memcpy(sent, rect, sizeof(rect));
		gfxvk::sub_141D4A790(STATE_FIELD(state, STATE_DEVICE), rect, *(float *)(state + STATE_DEPTH_RANGE),
			*(float *)(state + STATE_DEPTH_RANGE + 4));
	}
	sub_141DEE500(state, rect);
	if (!*(int *)(state + STATE_SCISSOR_WANTED))
	{
		gfxvk::sub_141DEE430(state);
		return;
	}
	// the rectangle wanted, clipped to the target
	const int *wanted = (const int *)(state + STATE_SCISSOR_RECT);
	const char *surface = TargetSurface(state, *(unsigned short *)(state + STATE_RENDER_TARGET));
	int at[2], size[2];
	for (int axis = 0; axis < 2; axis++)
	{
		const int limit = ((const unsigned short *)surface)[axis];
		at[axis] = wanted[axis];
		size[axis] = wanted[axis + 2];
		if (at[axis] < 0)
		{
			size[axis] = (int)((unsigned int)size[axis] + (unsigned int)at[axis]);
			at[axis] = 0;
			if (size[axis] <= 0)
				size[axis] = 0;
		}
		if (at[axis] > limit)
		{
			at[axis] = limit;
			size[axis] = 0;
		}
		if ((int)((unsigned int)size[axis] + (unsigned int)at[axis]) > limit)
			size[axis] = limit - at[axis];
	}
	const int scissor[4] = {at[0], at[1], size[0], size[1]};
	if (*(int *)(state + STATE_SCISSOR_SET) && !memcmp(state + STATE_SCISSOR_SENT, scissor, sizeof(scissor)))
		return;
	*(int *)(state + STATE_SCISSOR_SET) = 1;
	memcpy(state + STATE_SCISSOR_SENT, scissor, sizeof(scissor));
	SetScissor(state, scissor[0], scissor[1], scissor[2], scissor[3]);
}

// ---- render targets ------------------------------------------------------------------------------------------
// Binds colour views and a depth view, with the state's read-write views when it has any; without, none stay bound.
static void SetTargets(char *state, unsigned int count, void *const *views, void *depthView, const unsigned int *initialCounts)
{
	GfxContext *context = Context(state);
	if (!context)
		return;
	GfxTargetObject *colors[GFXVK_MAX_COLOR_TARGETS];
	for (unsigned int i = 0; i < count && i < GFXVK_MAX_COLOR_TARGETS; i++)
		colors[i] = GfxObject_As<GfxTargetObject>(views[i]);
	context->SetTargets(count < GFXVK_MAX_COLOR_TARGETS ? count : (unsigned int)GFXVK_MAX_COLOR_TARGETS, colors,
		GfxObject_As<GfxTargetObject>(depthView));
	const unsigned int first = *(unsigned int *)(state + STATE_UAV_START), uavs = *(unsigned int *)(state + STATE_UAV_COUNT);
	for (unsigned int slot = 0; slot < UAV_SLOTS; slot++)
	{
		const bool used = slot >= first && slot - first < uavs;
		context->SetReadWriteView(GFXVK_PS, slot,
			used ? GfxObject_As<GfxViewObject>(STATE_FIELD(state, STATE_UAV_VIEWS + (slot - first) * 8ull)) : nullptr,
			used ? initialCounts[slot - first] : ~0u);
	}
}

bool RB_SetImageRenderTarget(char *state, const char *image)
{
	const long long index = (image - unk_150013CC0) / IMAGE_SIZE;
	if (index < 0 || index > IMAGE_COUNT - 1)
		return false;
	void *view = *(void **)(unk_150013CC0 + index * IMAGE_SIZE + IMAGE_TARGET_VIEW);
	if (!view)
		return false;
	GfxContext *context = Context(state);
	GfxTargetObject *color = GfxObject_As<GfxTargetObject>(view);
	if (context)
	{
		context->SetTargets(1, &color, nullptr);
		for (unsigned int slot = 0; slot < UAV_SLOTS; slot++)
			context->SetReadWriteView(GFXVK_PS, slot, nullptr, ~0u);
	}
	state[STATE_VIEWPORT_SET] = 1;
	*(unsigned int *)(state + STATE_VIEWPORT_WIDTH) = *(const unsigned short *)(image + IMAGE_WIDTH);
	*(unsigned int *)(state + STATE_VIEWPORT_HEIGHT) = *(const unsigned short *)(image + IMAGE_HEIGHT);
	*(unsigned short *)(state + STATE_RENDER_TARGET) = 0;
	*(unsigned int *)(state + STATE_VIEWPORT_X) = 0;
	*(unsigned long long *)(state + STATE_TARGET_COUNT) = 1;
	*(const char **)(state + STATE_TARGET_IMAGE) = image;
	state[STATE_VIEWPORT_CHANGED] = 1;
	return true;
}

static void TargetChanged(char *state, unsigned short renderTarget, unsigned int slice, unsigned int count)
{
	*(unsigned short *)(state + STATE_RENDER_TARGET) = renderTarget;
	*(unsigned int *)(state + STATE_TARGET_SLICE) = slice;
	STATE_FIELD(state, STATE_TARGET_IMAGE) = nullptr;
	*(unsigned int *)(state + STATE_VIEWPORT_X) = 0;
	*(unsigned int *)(state + STATE_TARGET_COUNT) = count;
	state[STATE_VIEWPORT_CHANGED] = 1;
}

static void SendTargetViewport(char *state, void *device)
{
	gfxvk::sub_141D4A790(device, (const int *)(state + STATE_VIEWPORT_SENT), *(float *)(state + STATE_DEPTH_RANGE),
		*(float *)(state + STATE_DEPTH_RANGE + 4));
}

void RB_SetRenderTarget(char *state, unsigned short renderTarget)
{
	const unsigned short current = *(unsigned short *)(state + STATE_RENDER_TARGET);
	if (renderTarget == current)
		return;
	state[STATE_VIEWPORT_SET] = (char)unk_142ED1490[renderTarget];
	char *surface = TargetSurface(state, renderTarget);
	*(unsigned int *)(state + STATE_VIEWPORT_WIDTH) = *(unsigned short *)surface;
	*(unsigned int *)(state + STATE_VIEWPORT_HEIGHT) = *(unsigned short *)(surface + 2);
	int *sent = (int *)(state + STATE_VIEWPORT_SENT);
	void *device = STATE_FIELD(state, STATE_DEVICE);
	if (!renderTarget)
	{
		memset(sent, 0, 16);
		if (GfxContext *context = Context(state))
		{
			context->SetTargets(0, nullptr, nullptr);
			for (unsigned int slot = 0; slot < UAV_SLOTS; slot++)
				context->SetReadWriteView(GFXVK_PS, slot, nullptr, ~0u);
		}
	}
	else
	{
		char *oldSurface = TargetSurface(state, current);
		bool bind = true;
		if (oldSurface != surface)
		{
			sent[0] = sent[1] = 0;
			sent[2] = *(unsigned short *)surface;
			sent[3] = *(unsigned short *)(surface + 2);
		}
		else if (**(void ***)(oldSurface + TARGET_SURFACE_DEPTH_VIEWS) == **(void ***)(surface + TARGET_SURFACE_DEPTH_VIEWS))
		{
			bind = false;
		}
		if (bind && device)
		{
			sub_141DEEC00(state, renderTarget);
			SetTargets(state, TargetColorCount(renderTarget), (void *const *)(surface + TARGET_SURFACE_VIEWS),
				**(void ***)(surface + TARGET_SURFACE_DEPTH_VIEWS), unk_1430FACB0);
			SendTargetViewport(state, device);
		}
	}
	TargetChanged(state, renderTarget, 0, TargetColorCount(renderTarget));
}

void RB_SetRenderTargetSlice(char *state, unsigned short renderTarget, unsigned int slice)
{
	if (renderTarget == *(unsigned short *)(state + STATE_RENDER_TARGET) && slice == *(unsigned int *)(state + STATE_TARGET_SLICE))
		return;
	state[STATE_VIEWPORT_SET] = (char)unk_142ED1490[renderTarget];
	char *surface = TargetSurface(state, renderTarget);
	*(unsigned int *)(state + STATE_VIEWPORT_WIDTH) = *(unsigned short *)surface;
	*(unsigned int *)(state + STATE_VIEWPORT_HEIGHT) = *(unsigned short *)(surface + 2);
	const int index = (int)slice >= 7 ? 7 : (int)slice <= 0 ? 0 : (int)slice;
	int *sent = (int *)(state + STATE_VIEWPORT_SENT);
	sent[0] = sent[1] = 0;
	sent[2] = *(unsigned short *)surface;
	sent[3] = *(unsigned short *)(surface + 2);
	SetTargets(state, 1, (void *const *)(surface + TARGET_SURFACE_VIEWS) + index,
		(*(void ***)(surface + TARGET_SURFACE_DEPTH_VIEWS))[slice], unk_1430FACB0);
	SendTargetViewport(state, STATE_FIELD(state, STATE_DEVICE));
	TargetChanged(state, renderTarget, slice, TargetColorCount(renderTarget));
}

void RB_SetRenderTargetCombo(char *state, const char *group)
{
	const unsigned short depthTarget = *(const unsigned short *)(group + TARGET_GROUP_DEPTH);
	const unsigned int count = *(const unsigned int *)(group + TARGET_GROUP_COUNT);
	unsigned int width = 0, height = 0;
	void *depthView = nullptr;
	if (depthTarget || count)
	{
		const char *surface = TargetSurface(state,
			depthTarget ? depthTarget : *(const unsigned short *)(group + TARGET_GROUP_COLORS));
		width = *(const unsigned short *)surface;
		height = *(const unsigned short *)(surface + 2);
		if (depthTarget)
			depthView = **(void ***)(surface + TARGET_SURFACE_DEPTH_VIEWS);
	}
	void *views[GFXVK_MAX_COLOR_TARGETS] = {};
	for (unsigned int i = 0; i < count && i < GFXVK_MAX_COLOR_TARGETS; i++)
	{
		const char *color = group + (unsigned long long)(i + 2) * 4;
		// the texture index counts from the surface's depth: 2 is its first colour
		views[i] = *(void **)(TargetSurface(state, *(const unsigned short *)color)
			+ (unsigned long long)*(const unsigned char *)(color + 2) * 8 - 8);
	}
	state[STATE_VIEWPORT_SET] = 1;
	*(unsigned int *)(state + STATE_VIEWPORT_WIDTH) = width;
	*(unsigned int *)(state + STATE_VIEWPORT_HEIGHT) = height;
	int *sent = (int *)(state + STATE_VIEWPORT_SENT);
	sent[0] = sent[1] = 0;
	sent[2] = (int)width;
	sent[3] = (int)height;
	SetTargets(state, count, views, depthView, unk_1430FACB0);
	SendTargetViewport(state, STATE_FIELD(state, STATE_DEVICE));
	TargetChanged(state, GROUP_RENDER_TARGET, 0, count);
}

void R_SetPixelShaderUAVs(char *state, unsigned int startSlot, unsigned int count, const char *bindings,
	const unsigned int *initialCounts)
{
	const unsigned int used = startSlot + count <= UAV_SLOTS ? count : 0;
	const unsigned int *counts = initialCounts ? initialCounts : unk_1487D9AC0;
	bool changed = *(unsigned int *)(state + STATE_UAV_COUNT) != used;
	*(unsigned int *)(state + STATE_UAV_COUNT) = used;
	if (used)
	{
		changed |= *(unsigned int *)(state + STATE_UAV_START) != startSlot;
		*(unsigned int *)(state + STATE_UAV_START) = startSlot;
		for (unsigned int i = 0; i < used; i++)
		{
			char *entry = state + STATE_UAV_BINDINGS + (unsigned long long)i * 16;
			const char *binding = bindings + (unsigned long long)i * 16;
			changed |= counts[i] != 0xFFFFFFFFu || *(void **)entry != *(void *const *)binding || entry[8] != binding[8];
			memcpy(entry, binding, 16);
			void **resource = *(void **const *)binding;
			STATE_FIELD(state, STATE_UAV_VIEWS + (unsigned long long)i * 8) = binding[8] ? resource[0] : resource[1];
		}
	}
	if (!changed)
		return;
	const unsigned short renderTarget = *(unsigned short *)(state + STATE_RENDER_TARGET);
	char *surface = TargetSurface(state, renderTarget);
	SetTargets(state, TargetColorCount(renderTarget), (void *const *)(surface + TARGET_SURFACE_VIEWS),
		(*(void ***)(surface + TARGET_SURFACE_DEPTH_VIEWS))[*(unsigned int *)(state + STATE_TARGET_SLICE)], counts);
}

// A clear with a viewport is drawn as a quad, as in the original: Vulkan could clear a rectangle, but the engine's
// materials decide what is written.
void R_ClearScreenInternal(char *state, unsigned char whichToClear, const float *color, float depth, unsigned char stencil,
	const int *viewport)
{
	GfxContext *context = Context(state);
	const unsigned int renderTarget = *(unsigned short *)(state + STATE_RENDER_TARGET);
	GfxRenderTarget *target = (GfxRenderTarget *)gfx_renderTargetState + renderTarget;
	GfxResolutionParts *parts = (GfxResolutionParts *)TargetSurface(state, renderTarget);
	int *scissorWanted = (int *)(state + STATE_SCISSOR_WANTED);
	char *scissor = state + STATE_SCISSOR_RECT;
	int oldScissor[4];
	const auto ClearColor = [&](void *view) {
		GfxTargetObject *object = GfxObject_As<GfxTargetObject>(view);
		if (context && object)
			context->device.ClearColor(&object->target, color);
	};
	if (whichToClear & CLEAR_COLOR1)
	{
		ClearColor(parts->colorViews[1]);
	}
	else if ((whichToClear & CLEAR_COLOR) && viewport)
	{
		int oldViewport[4];
		const int hadScissor = *scissorWanted;
		if (hadScissor)
			memcpy(oldScissor, scissor, sizeof(oldScissor));
		memcpy(oldViewport, state + STATE_VIEWPORT_RECT, sizeof(oldViewport));
		memcpy(state + STATE_CODE_CONSTANTS + CODE_CONSTANT_CLEAR_COLOR * 16, color, 16);
		(*(unsigned short *)(state + STATE_CODE_CONSTANT_VERSIONS + CODE_CONSTANT_CLEAR_COLOR * 2))++;
		*scissorWanted = 1;
		state[STATE_VIEWPORT_CHANGED] = 1;
		memcpy(scissor, viewport, sizeof(oldScissor));
		*(int *)(state + STATE_VIEWPORT_X) = 0;
		memcpy(state + STATE_VIEWPORT_RECT, viewport, sizeof(oldViewport));
		gfxvk::R_DrawQuadMesh(state, unk_1486F0B80, &unk_148704980);
		if (hadScissor)
		{
			memcpy(scissor, oldScissor, sizeof(oldScissor));
			*scissorWanted = 1;
		}
		else
		{
			gfxvk::sub_141DEE430(state);
		}
		memcpy(state + STATE_VIEWPORT_RECT, oldViewport, sizeof(oldViewport));
		*(int *)(state + STATE_VIEWPORT_X) = 0;
		state[STATE_VIEWPORT_CHANGED] = 1;
	}
	else if (whichToClear & CLEAR_COLOR)
	{
		if (target->slices > 1)
		{
			ClearColor(parts->colorViews[*(unsigned int *)(state + STATE_TARGET_SLICE)]);
		}
		else
		{
			for (unsigned int i = 0; i < target->numColorRenderTargets; i++)
				ClearColor(parts->colorViews[i]);
			target->needsInitialClear = 0;  // the original clears the colours again for this
		}
	}
	if (!(whichToClear & (CLEAR_DEPTH | CLEAR_STENCIL)))
		return;
	void *depthView = parts->depthViews[*(unsigned int *)(state + STATE_TARGET_SLICE)];
	if (!depthView)
		return;
	if (!viewport)
	{
		GfxTargetObject *object = GfxObject_As<GfxTargetObject>(depthView);
		if (context && object)
			context->device.ClearDepthStencil(&object->target, whichToClear & CLEAR_DEPTH, depth, whichToClear & CLEAR_STENCIL,
				stencil);
		return;
	}
	const int hadScissor = *scissorWanted;
	if (hadScissor)
		memcpy(oldScissor, scissor, sizeof(oldScissor));
	*scissorWanted = 1;
	state[STATE_VIEWPORT_CHANGED] = 1;
	memcpy(scissor, viewport, sizeof(oldScissor));
	gfxvk::R_DrawQuadMesh(state, unk_1486F0B78, &unk_148704980);
	if (hadScissor)
	{
		memcpy(scissor, oldScissor, sizeof(oldScissor));
		*scissorWanted = 1;
		state[STATE_VIEWPORT_CHANGED] = 1;
	}
}

// ---- vertex streams and prepared draws -----------------------------------------------------------------------
void sub_141DED680(char *state, int firstStream, int lastStream)
{
	GfxContext *context = Context(state);
	if (firstStream >= 0 && context)
	{
		for (int stream = firstStream; stream <= lastStream; stream++)
			context->SetVertexBuffer((u32)stream, GfxObject_As<GfxBufferObject>(STATE_FIELD(state, STATE_STREAM_BUFFERS + stream * 8)),
				*(const u32 *)(state + STATE_STREAM_OFFSETS + stream * 4), *(const u32 *)(state + STATE_STREAM_STRIDES + stream * 4));
	}
	void *buffer = *(void **)(*(char **)(state + STATE_FRONTEND) + FRONTEND_INSTANCE_STREAM);
	if (STATE_FIELD(state, STATE_INSTANCE_STREAM_BUFFER) != buffer || *(int *)(state + STATE_INSTANCE_STREAM_OFFSET) != 0
		|| *(int *)(state + STATE_INSTANCE_STREAM_STRIDE) != 4)
	{
		STATE_FIELD(state, STATE_INSTANCE_STREAM_BUFFER) = buffer;
		*(unsigned long long *)(state + STATE_INSTANCE_STREAM_STRIDE) = 4;  // stride 4, offset 0
		if (context)
			context->SetVertexBuffer(GFXCTX_INSTANCE_STREAM, GfxObject_As<GfxBufferObject>(buffer), 0, 4);
	}
}

static bool SetStream(char *state, int stream, void *buffer, int offset, int stride)
{
	void **buffers = (void **)(state + STATE_STREAM_BUFFERS);
	int *strides = (int *)(state + STATE_STREAM_STRIDES);
	int *offsets = (int *)(state + STATE_STREAM_OFFSETS);
	if (buffers[stream] == buffer && offsets[stream] == offset && strides[stream] == stride)
		return false;
	buffers[stream] = buffer;
	offsets[stream] = offset;
	strides[stream] = stride;
	return true;
}

void SetStreams(char *state, void *buffer0, int offset0, int stride0, void *buffer1, int stride1, void *buffer2, int stride2)
{
	const bool changed[3] = {SetStream(state, 0, buffer0, offset0, stride0), SetStream(state, 1, buffer1, 0, stride1),
		SetStream(state, 2, buffer2, 0, stride2)};
	int first = -1, last = -1;
	for (int i = 0; i < 3; i++)
	{
		if (!changed[i])
			continue;
		if (first < 0)
			first = i;
		last = i;
	}
	gfxvk::sub_141DED680(state, first, last);
}

int sub_141D45910(char *state, const GfxDrawCallList *list, unsigned int index)
{
	int drawn = 0;
	unsigned int key = 0xFFFFFFFF;
	unsigned short flags = 0, group = 0xFFFF;
	for (; index < list->count; ++index, ++drawn)
	{
		const GfxDrawCall *draw = list->draws[index];
		const unsigned int drawKey = (unsigned int)(draw->key >> 27 & 0xFFFF);
		if (key != 0xFFFFFFFF && drawKey != key)
			break;
		if (drawn && (draw->flags != flags || draw->group != group))
			break;
		flags = draw->flags;
		key = drawKey;
		group = draw->group;
		*(unsigned int *)(state + STATE_VERTEX_TYPE) = draw->vertexType;
		gfxvk::R_UpdateVertexDecl(state);

		const unsigned int objectIndex = (unsigned int)(draw->key >> 1 & 0x3FFFF);
		if ((draw->key & 1) && objectIndex)
		{
			const char *object = unk_145BC9F60 + (unsigned long long)(objectIndex - 1) * DRAW_OBJECT_SIZE;
			if (object[DRAW_OBJECT_FLAGS] & 2)
			{
				const char *textures = *(const char *const *)(object + DRAW_OBJECT_DATA) + DRAW_OBJECT_TEXTURES;
				for (unsigned int i = 0; i < 3; i++)
					gfxvk::R_SetShaderTexture(state, MTL_VERTEX_SHADER, i + 1, textures + i * 8);
			}
		}
		SetIndexBuffer(state, draw->indexBuffer);
		if (draw->streamCount <= 3)
		{
			void *buffers[3] = {};
			int strides[3] = {};
			for (unsigned int i = 0; i < draw->streamCount; i++)
			{
				buffers[i] = draw->vertexBuffers[i];
				strides[i] = draw->strides[i];
			}
			SetStreams(state, buffers[0], 0, strides[0], buffers[1], strides[1], buffers[2], strides[2]);
		}
		gfxvk::sub_141DF1D00(state);
		GfxContext *context = Context(state);
		if (!context)
			continue;
		if (flags & DRAW_CALL_INDIRECT)
		{
			GfxBufferObject *arguments = GfxObject_As<GfxBufferObject>(*draw->indirect.argumentBuffer);
			for (unsigned int i = 0; i < draw->indirect.argumentCount; ++i)
				context->DrawIndexedIndirect(arguments, (draw->indirect.firstArgument + i) * INDIRECT_ARGUMENT_SIZE);
		}
		else
		{
			context->DrawIndexed(draw->direct.indexCount, draw->direct.instanceCount, draw->direct.startIndex,
				draw->direct.baseVertex, draw->direct.startInstance);
		}
	}
	return drawn;
}
}
