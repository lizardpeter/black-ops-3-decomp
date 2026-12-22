// The render states: getting one ready to draw with, for the render thread and for a worker with a command list of its own,
// and running what a worker recorded. The original's names and source file are not known.

#include "gfx_d3d/r_cmdbuf.h"

#include <string.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_rendertarget.h"
#include "gfx_d3d/r_state.h"
#include "gfx_d3d/rb_backend.h"
#include "universal/dvar.h"
#include "universal/sys_critsect.h"

extern const bool s_constantBufferUsed[12] __asm__("t7s@gfx_d3d/r_init.cpp@@s_constantBufferUsed");
extern const unsigned int s_constantBufferSize[12] __asm__("t7s@gfx_d3d/r_init.cpp@@s_constantBufferSize");

enum
{
	CODE_CONSTANT_COUNT = 0xD5,
	CONST_COLOR_MAP = 0xC6,        // the constants that replace the material's maps with plain values (r_colorMap, ...)
	CONST_ALPHA_MAP = 0xC7,
	CONST_NORMAL_MAP = 0xC8,
	CONST_SPECULAR_MAP = 0xC9,
	CONST_GLOSS_MAP = 0xCA,
	CONST_OCCLUSION_MAP = 0xCB,
	CONST_CC = 0xCC,
	CONSTANT_CACHE_SIZE = 0x29C0,
};

static float *Constant(char *state, unsigned int index)
{
	return (float *)(state + STATE_CODE_CONSTANTS + index * 16ull);
}

static void SetConstant(char *state, unsigned int index, float x, float y, float z, float w)
{
	float *constant = Constant(state, index);
	constant[0] = x;
	constant[1] = y;
	constant[2] = z;
	constant[3] = w;
	++*(unsigned short *)(state + STATE_CODE_CONSTANT_VERSIONS + index * 2ull);
}

// 141DF0CF0  gfx_d3d (file unknown)
// Makes a render state, whose memory is zeroed and whose device is set, ready to draw: where each constant buffer's copy and
// cache lie in it, the frontend data's buffers, no sampler known on any stage, and nothing bound on the device: no state
// objects, no geometry, hull or domain shader, no targets, a scissor of 8192 x 8192. With the render thread's own input
// (1484B11A0) the code constants start out as values nothing matches; with a scene's, as made at version 1.
void sub_141DF0CF0(char *state, char *frontEnd, const void *input)
{
	if (input == unk_1484B11A0)
	{
		for (unsigned int i = 0; i < CODE_CONSTANT_COUNT; i++)
		{
			float *constant = Constant(state, i);
			constant[0] = constant[1] = constant[2] = 3.4028235e38f;
			constant[3] = 0.0f;
		}
	}
	else
	{
		for (unsigned int i = 0; i < CODE_CONSTANT_COUNT; i++)
			*(unsigned short *)(state + STATE_CODE_CONSTANT_VERSIONS + i * 2ull) = 1;
		memset(state + STATE_CONSTANT_CACHE_MEMORY, 0, CONSTANT_CACHE_SIZE);
	}
	for (unsigned int i = CONST_COLOR_MAP; i <= CONST_OCCLUSION_MAP; i++)
		SetConstant(state, i, 0.0f, 0.0f, 0.0f, 0.0f);
	unsigned int at = 0;
	for (unsigned int i = 0; i < 12; i++)
	{
		if (!s_constantBufferUsed[i])
		{
			*(void **)(state + STATE_CONSTANT_BUFFER_CACHE + i * 8) = nullptr;
			*(void **)(state + STATE_CONSTANT_DATA + i * 8) = nullptr;
			continue;
		}
		*(void **)(state + STATE_CONSTANT_BUFFER_CACHE + i * 8) = state + STATE_CONSTANT_CACHE_MEMORY + (at >> 2) * 8ull;
		*(void **)(state + STATE_CONSTANT_DATA + i * 8) = state + STATE_CONSTANT_MEMORY + at;
		state[STATE_CONSTANT_DIRTY + i] = 1;
		at += s_constantBufferSize[i];
	}
	*(char **)(state + STATE_FRONTEND) = frontEnd;
	*(int *)(state + STATE_UNKNOWN_566C) = 2;
	((float *)(state + STATE_DEPTH_RANGE))[0] = 1.0f;
	((float *)(state + STATE_DEPTH_RANGE))[1] = 0.0f;
	void *device = *(void **)(state + STATE_DEVICE);
	if (device)
	{
		sub_141D4A790(device, (const int *)(state + STATE_VIEWPORT_SENT), 1.0f, 0.0f);
		device = *(void **)(state + STATE_DEVICE);
	}
	const char *view = frontEnd ? *(const char **)(frontEnd + FRONTEND_VIEW) : nullptr;
	state[STATE_DRAW_METHOD_TYPE] = view ? view[VIEW_DRAW_METHOD_TYPE] : 0;
	if (frontEnd)
	{
		// the buffers the shaders read by code: from the frontend's frame data, and two made at start-up
		static const struct { unsigned int buffer, field; } buffers[] = {
			{6, 0xF9548}, {7, 0xF9530}, {8, 0xF9568}, {10, 0xF9580}, {15, 0x96380}, {16, 0xF9558}, {24, 0xF9618}};
		for (const auto &b : buffers)
			*(void **)(state + STATE_CODE_BUFFERS + b.buffer * 8) = *(void **)(frontEnd + b.field);
		*(void **)(state + STATE_CODE_BUFFERS + 9 * 8) = &unk_14A32C210;
		*(void **)(state + STATE_CODE_BUFFERS + 25 * 8) = &unk_14A32C240;
	}
	for (int type = 0; type < SHADER_TYPES; type++)
	{
		if (type == MTL_PIXEL_SHADER)
			sub_141DF0B10(device);
		else if (type == MTL_VERTEX_SHADER)
			sub_141DF0BB0(device);
		else if (type == MTL_DOMAIN_SHADER)
			sub_141DF0C50(device);
		else if (type == MTL_COMPUTE_SHADER)
			sub_141DF1F00(device);
		memset(state + STATE_SAMPLERS + type * 0x20, 0x12, 0x20);
	}
	const int scissor[4] = {0, 0, 0x2000, 0x2000};
	ComCall<void>(device, CTX_RSSetScissorRects, 1u, scissor);
	ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_OMSetBlendState, (void *)nullptr, (const float *)nullptr, 0xFFFFFFFFu);
	ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_OMSetDepthStencilState, (void *)nullptr, 0u);
	ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_RSSetState, (void *)nullptr);
	ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_GSSetShader, (void *)nullptr, (void *)nullptr, 0u);
	ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_HSSetShader, (void *)nullptr, (void *)nullptr, 0u);
	ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_DSSetShader, (void *)nullptr, (void *)nullptr, 0u);
	ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_OMSetRenderTargets, 0u, (void *)nullptr, (void *)nullptr);
	Dvar_GetInt(unk_1486BEF30);
}

// 141DF1770  gfx_d3d (file unknown)
// Starts the render state afresh for a frame or a view, keeping its device: whatever textures, buffers and read-write views
// it had bound are unbound, everything is zeroed, and the input's constants and images are copied in.
void sub_141DF1770(char *state, char *frontEnd, void *input)
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	sub_141DEE880(state);
	sub_141DEE310(state);
	void *device = *(void **)(state + STATE_DEVICE);
	memset(state, 0, STATE_DEVICE);
	memset(state + STATE_DEVICE + 8, 0, STATE_SIZE - STATE_DEVICE - 8);
	*(void **)(state + STATE_DEVICE) = device;
	memcpy(state + STATE_INPUT, input, STATE_INPUT_SIZE);
	sub_141DF0CF0(state, frontEnd, input);
	ScopedCriticalSection_Destruct(&lock);
}

// A constant from one of the tables of plain values, by a dvar
static void SetMapConstant(char *state, unsigned int index, const float (*values)[4], const dvar_t *dvar)
{
	const float *value = values[Dvar_GetInt(dvar)];
	SetConstant(state, index, value[0], value[1], value[2], value[3]);
}

// 141DF13F0  gfx_d3d (file unknown)
// Makes a worker's render state in the memory given, for one view: it draws with the worker's own context. What the render
// thread's state has bound is unbound first, since the worker may write what it reads. The dvars that replace a material's
// maps by plain values are applied. Returns the state.
char *sub_141DF13F0(char *state, char *viewInfo, void *const *context)
{
	memset(state, 0, STATE_SIZE);
	state[STATE_IS_WORKER] = 1;
	*(void **)(state + STATE_DEVICE) = *context;
	sub_141DAB1C0(*(void **)(state + STATE_DEVICE));
	ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_IASetPrimitiveTopology, 4u);
	memcpy(state + STATE_INPUT, *(void **)(viewInfo + VIEW_INFO_INPUT), STATE_INPUT_SIZE);
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	sub_141DEE880(gfxCmdBufSourceState);
	sub_141DEE310(gfxCmdBufSourceState);
	ScopedCriticalSection_Destruct(&lock);
	const char *input = *(const char **)(viewInfo + VIEW_INFO_INPUT);
	sub_141DF0CF0(state, *(char **)(input + INPUT_FRONTEND), input);
	state[STATE_DRAW_METHOD_TYPE] = viewInfo[VIEW_DRAW_METHOD_TYPE];
	SetMapConstant(state, CONST_COLOR_MAP, unk_142ED16A0, r_colorMap);
	SetMapConstant(state, CONST_ALPHA_MAP, unk_142ED1580, r_alphaMap);
	SetConstant(state, CONST_NORMAL_MAP, 0.0f, 0.0f, 0.0f, Dvar_GetFloat(r_normalMap));
	SetMapConstant(state, CONST_SPECULAR_MAP, unk_142ED15C0, r_specularMap);
	SetMapConstant(state, CONST_GLOSS_MAP, unk_142ED15F0, r_glossMap);
	SetMapConstant(state, CONST_OCCLUSION_MAP, unk_142ED1660, r_occlusionMap);
	SetConstant(state, CONST_CC, 0.0f, 0.0f, 0.0f, (float)Dvar_GetInt(unk_1486BF030));
	return state;
}

// 141D4AA40  gfx_d3d (file unknown)
// Runs what a worker recorded, on the immediate context, and lets go of it. The immediate context's own bindings are put back
// after it, but the render state is marked to unbind everything before it draws again. The first parameter is not used.
void sub_141D4AA40(void *, const GfxWorkerJob *job, char *state)
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	if (!state[STATE_NEEDS_RESET])
		state[STATE_NEEDS_RESET] = 1;
	ComCall<void>(dx_context, CTX_ExecuteCommandList, *job->commandList, 1);
	ComCall<unsigned long>(*job->commandList, UNK_Release);
	*job->commandList = nullptr;
	ScopedCriticalSection_Destruct(&lock);
}

// The size of a target in use
static GfxResolutionParts *PartsInUse(const char *state, unsigned short renderTarget)
{
	GfxRenderTarget *target = (GfxRenderTarget *)gfx_renderTargetState + renderTarget;
	return &target->resolutions[target->isSceneSized ? *(const unsigned int *)(state + STATE_TARGET_SURFACE) : 0];
}

// 141D457F0  gfx_d3d (file unknown)
// Copies one target's colour or depth over a part of another, whole. A part that is neither (the stencil) has no source, and
// the call then faults releasing it.
void sub_141D457F0(char *state, unsigned short from, unsigned char fromPart, unsigned short to, unsigned char toPart)
{
	void *source = nullptr;
	void *dest = nullptr;
	const GfxResolutionParts *fromParts = PartsInUse(state, from);
	if ((unsigned char)(fromPart - RT_COLOR0) < RENDER_TARGET_COLOR_MAX)
		ComCall<void>(fromParts->colorViews[fromPart - RT_COLOR0], VIEW_GetResource, &source);
	else if (fromPart == RT_DEPTH)
		ComCall<void>(fromParts->depthViews[0], VIEW_GetResource, &source);
	ComCall<void>(PartsInUse(state, to)->textures[toPart], VIEW_GetResource, &dest);
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT,
	                                *(void **)(state + STATE_DEVICE) != dx_context ? SCOPED_CRITSECT_DISABLED : SCOPED_CRITSECT_NORMAL);
	ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_CopyResource, dest, source);
	ComCall<unsigned long>(dest, UNK_Release);
	ComCall<unsigned long>(source, UNK_Release);
	ScopedCriticalSection_Destruct(&lock);
}
