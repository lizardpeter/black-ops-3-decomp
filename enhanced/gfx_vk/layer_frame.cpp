// The frame on Vulkan: getting a render state ready, how far the GPU has got, and the picture going to the window. Functions of
// r_cmdbuf.cpp, r_fence.cpp, r_buffers.cpp, r_present.cpp and r_init.cpp (layer.h).
//
// The immediate context (dx_context) always has a frame open: presenting sends it off and opens the next one. So whatever
// the engine records, whenever it does, has somewhere to go.

#include "layer.h"
#include "renderer_choice.h"

#include <string.h>

#include "gfx_d3d/r_cmdbuf.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/r_fence.h"
#include "gfx_d3d/r_present.h"
#include "gfx_d3d/r_state.h"
#include "gfx_d3d/rb_backend.h"
#include "qcommon/qcommon.h"
#include "universal/dvar.h"

extern const bool s_constantBufferUsed[12] __asm__("t7s@gfx_d3d/r_init.cpp@@s_constantBufferUsed");
extern const unsigned int s_constantBufferSize[12] __asm__("t7s@gfx_d3d/r_init.cpp@@s_constantBufferSize");

namespace gfxvk
{
// ---- r_cmdbuf.cpp --------------------------------------------------------------------------------------------
enum
{
	CODE_CONSTANT_COUNT = 0xD5,
	CONST_COLOR_MAP = 0xC6,
	CONST_OCCLUSION_MAP = 0xCB,
	CONSTANT_CACHE_SIZE = 0x29C0,
};

// The state's own fields, as the original sets them; then nothing bound on the device but the shaders a draw always sets.
void sub_141DF0CF0(char *state, char *frontEnd, const void *input)
{
	float *constants = (float *)(state + STATE_CODE_CONSTANTS);
	unsigned short *versions = (unsigned short *)(state + STATE_CODE_CONSTANT_VERSIONS);
	if (input == unk_1484B11A0)
	{
		for (unsigned int i = 0; i < CODE_CONSTANT_COUNT; i++)
		{
			constants[i * 4] = constants[i * 4 + 1] = constants[i * 4 + 2] = 3.4028235e38f;
			constants[i * 4 + 3] = 0.0f;
		}
	}
	else
	{
		for (unsigned int i = 0; i < CODE_CONSTANT_COUNT; i++)
			versions[i] = 1;
		memset(state + STATE_CONSTANT_CACHE_MEMORY, 0, CONSTANT_CACHE_SIZE);
	}
	for (unsigned int i = CONST_COLOR_MAP; i <= CONST_OCCLUSION_MAP; i++)
	{
		memset(constants + i * 4, 0, 16);
		versions[i]++;
	}
	unsigned int at = 0;
	for (unsigned int i = 0; i < 12; i++)
	{
		const bool used = s_constantBufferUsed[i];
		STATE_FIELD(state, STATE_CONSTANT_BUFFER_CACHE + i * 8) = used ? state + STATE_CONSTANT_CACHE_MEMORY + (at >> 2) * 8ull : nullptr;
		STATE_FIELD(state, STATE_CONSTANT_DATA + i * 8) = used ? state + STATE_CONSTANT_MEMORY + at : nullptr;
		if (!used)
			continue;
		state[STATE_CONSTANT_DIRTY + i] = 1;
		at += s_constantBufferSize[i];
	}
	STATE_FIELD(state, STATE_FRONTEND) = frontEnd;
	*(int *)(state + STATE_UNKNOWN_566C) = 2;
	((float *)(state + STATE_DEPTH_RANGE))[0] = 1.0f;
	((float *)(state + STATE_DEPTH_RANGE))[1] = 0.0f;
	const char *view = frontEnd ? *(const char **)(frontEnd + FRONTEND_VIEW) : nullptr;
	state[STATE_DRAW_METHOD_TYPE] = view ? view[VIEW_DRAW_METHOD_TYPE] : 0;
	if (frontEnd)
	{
		static const struct { unsigned int buffer, field; } buffers[] = {
			{6, 0xF9548}, {7, 0xF9530}, {8, 0xF9568}, {10, 0xF9580}, {15, 0x96380}, {16, 0xF9558}, {24, 0xF9618}};
		for (const auto &b : buffers)
			STATE_FIELD(state, STATE_CODE_BUFFERS + b.buffer * 8) = *(void **)(frontEnd + b.field);
		STATE_FIELD(state, STATE_CODE_BUFFERS + 9 * 8) = &unk_14A32C210;
		STATE_FIELD(state, STATE_CODE_BUFFERS + 25 * 8) = &unk_14A32C240;
	}
	void *device = STATE_FIELD(state, STATE_DEVICE);
	gfxvk::sub_141DF0B10(device);
	gfxvk::sub_141DF0BB0(device);
	gfxvk::sub_141DF0C50(device);
	gfxvk::sub_141DF1F00(device);
	memset(state + STATE_SAMPLERS, 0x12, SHADER_TYPES * 0x20);
	GfxContext *context = Context(state);
	if (!context)
		return;
	context->device.SetViewport((const int *)(state + STATE_VIEWPORT_SENT), 0.0f, 1.0f);
	static const int everything[4] = {0, 0, 0x2000, 0x2000};
	context->device.SetScissor(everything);
	context->SetStates(nullptr, nullptr, nullptr, 0);
	context->SetShader(GFXVK_GS, nullptr);
	context->SetShader(GFXVK_HS, nullptr);
	context->SetShader(GFXVK_DS, nullptr);
	context->SetTargetsOnly(0, nullptr, nullptr);
}

static GfxResolutionParts *PartsInUse(const char *state, unsigned short renderTarget)
{
	GfxRenderTarget *target = (GfxRenderTarget *)gfx_renderTargetState + renderTarget;
	return &target->resolutions[target->isSceneSized ? *(const unsigned int *)(state + STATE_TARGET_SURFACE) : 0];
}

// Without a source (the original faults) nothing is copied.
void sub_141D457F0(char *state, unsigned short from, unsigned char fromPart, unsigned short to, unsigned char toPart)
{
	const GfxResolutionParts *fromParts = PartsInUse(state, from);
	GfxTargetObject *source = nullptr;
	if ((unsigned char)(fromPart - RT_COLOR0) < RENDER_TARGET_COLOR_MAX)
		source = GfxObject_As<GfxTargetObject>(fromParts->colorViews[fromPart - RT_COLOR0]);
	else if (fromPart == RT_DEPTH)
		source = GfxObject_As<GfxTargetObject>(fromParts->depthViews[0]);
	GfxViewObject *dest = GfxObject_As<GfxViewObject>(PartsInUse(state, to)->textures[toPart]);
	GfxTextureObject *destTexture = dest ? (GfxTextureObject *)GfxObject_Check(dest->resource, GFXOBJ_TEXTURE) : nullptr;
	GfxContext *context = Context(state);
	if (context && source && destTexture)
		context->device.CopyImage(&destTexture->image, &source->texture->image);
}

// ---- how far the GPU has got: r_fence.cpp, r_buffers.cpp -------------------------------------------------------
static void EndQuery(void *query)
{
	GfxQueryObject *object = GfxObject_As<GfxQueryObject>(query);
	if (!object)
		return;
	if (object->pool)
		if (GfxContext *context = GfxObject_As<GfxContext>(dx_context))
			context->device.EndOcclusion();
	__atomic_store_n(&object->point, GfxVk_Point(), __ATOMIC_RELEASE);
}

// Asking about something the GPU hasn't been sent yet sends it, as Direct3D does; only the thread that records can. For any
// other the end of the frame does it, and the answer until then is "not yet".
static bool Passed(void *query)
{
	GfxQueryObject *object = GfxObject_As<GfxQueryObject>(query);
	if (!object)
		return true;  // nothing to wait for
	const u64 point = __atomic_load_n(&object->point, __ATOMIC_ACQUIRE);
	if (!GfxVk_PointSent(point) && gfxVk.recording && gfxVk.recordingThread == GfxVkPlatform_ThreadId())
		if (GfxContext *context = GfxObject_As<GfxContext>(dx_context))
			context->Submit();
	return GfxVk_PointReached(point) || gfxVk.lost;
}

void sub_141D452C0(void *query)
{
	EndQuery(query);
}

int sub_141D45380(void *query, void *data, unsigned int size)
{
	if (!Passed(query))
		return 1;  // S_FALSE
	unsigned long long answer = 1;  // an event's: a BOOL
	const GfxQueryObject *object = GfxObject_As<GfxQueryObject>(query);
	if (object && object->pool)
	{
		if (!object->point || gfxVk.lost)
			return (int)0x887A0001;  // DXGI_ERROR_INVALID_CALL: nothing was asked, or nobody is left to answer
		const VkResult result = vk.GetQueryPoolResults(gfxVk.device, object->pool, 0, 1, sizeof(answer), &answer, sizeof(answer),
			VK_QUERY_RESULT_64_BIT);
		if (result != VK_SUCCESS)
			return (int)0x887A0001;
	}
	if (data)
		memcpy(data, &answer, size < sizeof(answer) ? size : sizeof(answer));
	return 0;
}

void sub_141393620(void *, void **fence)
{
	*fence = unk_1486F0F18[unk_1486F0F58];
	unk_1486F0F58 = (unk_1486F0F58 + 1) & (GPU_FENCE_COUNT - 1);
	EndQuery(*fence);
}

int sub_141361CA0(void *, void *const *fence)
{
	return !Passed(*fence);
}

void sub_141DC9850(GfxMeshData *meshes, int indexCount, int vertCount, int vertSize, void *)
{
	for (int i = 0; i < 6; i++)
	{
		if (!unk_148705520[i])
			unk_148705520[i] = GfxQueryObject_Create();  // passed until it is first ended
		sub_141DC9760(&meshes[i], indexCount, vertCount, vertSize);
		const unsigned int size = (unsigned int)(vertCount * vertSize);
		void *verts = Z_VirtualReserve(size);
		if (!verts)
			sub_1423BEAF0();
		memset(verts, 0, (size + 0xFFF) & 0xFFFFF000);
		meshes[i].vb.verts = (char *)verts;
	}
}

// ---- r_present.cpp ---------------------------------------------------------------------------------------------
// Presented by the thread that finished the frame, as P0019 does with Direct3D. Several GPUs and 3D Vision are not carried over.
void sub_141D46720()
{
	GfxContext *context = GfxObject_As<GfxContext>(dx_context);
	if (!context)
		return;
	context->EndFrame(dx_swapChain ? GfxObject_As<GfxTextureObject>(dx_backBuffer) : nullptr, Dvar_GetBool(r_vsync));
	context->BeginFrame();
	dx_stereoActivated = false;
	if (dx_swapChain && !gfxVk.lost)
		GfxVk_StartIsGood();
	if (gfxVk.lost)
		Com_Error_("", 0, ERR_DROP, "Vulkan error: %s", gfxVk.error);
}

// ---- r_init.cpp ------------------------------------------------------------------------------------------------
// The monitor's gamma curve: only exclusive fullscreen changes it, which Vulkan's window never enters.
void sub_141D46220()
{
}

// The window's size changed: every target is made again at the new size. The swap chain follows at the next present.
void sub_141DAD0C0()
{
	if (!dx_windowHwnd || !dx_swapChain)
		return;
	GfxRenderTarget *targets = (GfxRenderTarget *)gfx_renderTargetState;
	sub_141DD3730(targets[RENDER_TARGET_BACK_BUFFER].resolutions[0].depthViews[0], MEMORY_RENDER_TARGETS);
	for (unsigned int i = 0; i < RENDER_TARGET_COUNT; i++)
	{
		GfxRenderTarget *target = &targets[i];
		if (target->fromImage || (target->flags & RENDER_TARGET_KEEP))
			continue;
		for (unsigned int resolution = 0; resolution < RESOLUTION_COUNT; resolution++)
			R_ShutDownSingleRenderTargetPart(target, resolution);
		memset(&target->numColorRenderTargets, 0, 0x60);
	}
	sub_141DCA670();
	GfxObject_Release((GfxObject *)dx_backBuffer);
	dx_backBuffer = nullptr;
	GfxWindowParms wndParms;
	sub_141DABB90(&wndParms);
	const bool sizeChanged = wndParms.displayWidth != vidConfig_displayWidth ||
	                         wndParms.displayHeight != vidConfig_displayHeight;
	R_StoreWindowSettings(&wndParms);
	MSG msg;
	while (PeekMessageA(&msg, nullptr, 0, 0, PM_NOREMOVE))
	{
		if (!GetMessageA(&msg, nullptr, 0, 0))
			SetEvent(sys_quitEvent);
		TranslateMessage(&msg);
		DispatchMessageA(&msg);
	}
	gfxVk.swap.stale = true;
	sub_141DCDA90(vidConfig_sceneWidth, vidConfig_sceneHeight, vidConfig_displayWidth, vidConfig_displayHeight, true, false);
	sub_141DB5010();
	sub_141DEBFA0();
	if (dx_videoChangeCallback)
		dx_videoChangeCallback(sizeChanged);
}
}
