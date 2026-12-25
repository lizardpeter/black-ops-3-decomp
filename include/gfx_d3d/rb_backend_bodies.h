// gfx_d3d/rb_backend_bodies.h (reconstructed): the 2D part of a frame and its end. File name descriptive.
//
// The bodies of 141E0A690, 141D46E40, 141D469A0, 141D52690 and 1414E03E0, with the calls to the device in a class, `Device`: Direct3D's in
// src/gfx_d3d/rb_backend.cpp, Vulkan's in enhanced/gfx_vk/layer_backend.cpp. What a Device has:
//
//   static void SetScissor(char *state, const int *rect);               x, y, width, height
//   static void UnbindIndexBuffer(char *state);
//   static void CopyCapture(void *targetView);                          the finished frame, to where the video capture reads it
//   static void SetBlend(char *state, void *blendState);
//   static void SetDepthStencil(char *state, void *depthStencilState, unsigned char stencilRef);
//   static void UnbindPixelShader(char *state);  UnbindVertexShader, UnbindInputLayout
#pragma once

#include <string.h>
#include <windows.h>

#include "gfx_d3d/r_cmdbuf.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/r_fence.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_present.h"
#include "gfx_d3d/r_rendercmds.h"
#include "gfx_d3d/r_rendertarget.h"
#include "gfx_d3d/r_state.h"
#include "gfx_d3d/rb_backend.h"
#include "gfx_d3d/rb_shade.h"
#include "universal/dvar.h"
#include "universal/sys_critsect.h"
#include "universal/sys_thread.h"

void sub_141DCAC80();  // gfx_d3d/r_rendercmds.cpp

// A frame's 2D is drawn in parts, each of which can go to a rectangle of a texture first, to be drawn from there: up to 126
// rectangles in the frontend's data and in each scene's. Names descriptive.
enum
{
	UI_PART_MAX = 128,
	UI_PARTS_WIDTH = 0x1628,           // ints: neither is 0 when there is anything to draw
	UI_PARTS_HEIGHT = 0x162C,

	RT_UI_PARTS = 0x13,
	RT_LAST_PASS = 0x6D,               // what a finished frame is drawn to while it is captured
	RT_COPY_FOR_FILTER = 4,

	CODE_CONSTANT_7 = 7,
	CODE_CONSTANT_A9 = 0xA9,
	CODE_TEXTURE_LAST_PASS = 8,
	CODE_TEXTURE_FILTER_SOURCE = 0x1A,
	CODE_TEXTURE_UI_PARTS = 0x22,
	CODE_TEXTURE_29 = 0x29,
	CODE_TEXTURE_CONTROL_SIZE = 12,

	FRONTEND_2D_FLAGS = 0xF9510,       // 2: it has commands; 0x32: anything for 141D46E40
	FRONTEND_2D_COMMANDS_FOR_PARTS = 0xF9350,
	FRONTEND_2D_COMMANDS = 0xF9358,
	FRONTEND_2D_PARTS = 0xF7D18,
	FRONTEND_FENCE = 0xF6398,

	STATE_INPUT_FRONTEND = 0x1D58,
	PACKED_TEXTURE_KINDS = 4,
};

extern bool unk_143141908;             // parts are drawn to textures at all; the other is set while they are
extern bool unk_143141909;
extern const char *unk_1486EFB40;      // materials
extern const char *unk_1486EFDA8;
extern const char *unk_1486F01C0;
extern const char *unk_1486F01C8;
extern void *unk_1486EFAD0;            // images: code texture 0x29 is the first, or the second when there is no first
extern void *unk_1486EFA88;
extern const dvar_t *unk_1486BF6F8;    // 1 or 2: a filter over the finished frame, one material each
extern const int unk_142F2DE60[PACKED_TEXTURE_KINDS];  // formats
extern bool unk_154896E7B;             // small textures are to be packed again
extern int unk_14A333F50;              // the video capture is on
extern bool unk_14A333F79;             // the display's gamma is to be set
extern unsigned int gfx_resolutionInUse;  // 1484B2AE0: of the targets that have several
extern void *unk_14D818670;            // ID3D11Texture2D: staging, the video capture's
extern HANDLE unk_14D818680;           // says that it has a frame

int sub_141E0A340(const char *parts, int *indices, int which);  // the parts to clear in the texture
int sub_141E0A0D0(const char *parts, int *indices, int which);  // the parts to draw there
void sub_141E0A030(char *state, const char *parts);
void sub_141D50380(char *state);                                // the scenes' own 2D
void sub_141D50790(char *state, const char *material, unsigned short renderTarget);  // adds a triangle over all of a target
void sub_141D50D80(char *state, const char *material, float x, float y, float width, float height, float s0, float t0, float s1,
	float t1, unsigned int color);                              // adds a rectangle
void sub_141D59AE0(char *state, const void *commands, int part);  // runs 2D commands, of one part or (-1) of none
void sub_141D4FC30(char *state);
void sub_141E08180(void *unused, int format, int kind);

namespace backend
{
inline int TessIndexCount()
{
	return *(const int *)(tess + TESS_INDEX_COUNT);
}

inline void SetCodeImage(char *state, int index, void *image)
{
	*(void **)(state + STATE_CODE_IMAGES + index * 8) = image;
	*(void **)(state + STATE_CODE_TEXTURES + index * 8) = nullptr;
	char *control = state + STATE_CODE_IMAGE_TARGETS + index * CODE_TEXTURE_CONTROL_SIZE;
	control[0] = 0;
	*(int *)(control + 8) = -1;
}

// A code texture as a render target's first colour
inline void SetCodeTarget(char *state, int index, unsigned short renderTarget)
{
	char *control = state + STATE_CODE_IMAGE_TARGETS + index * CODE_TEXTURE_CONTROL_SIZE;
	control[0] = 1;
	*(unsigned short *)(control + 2) = renderTarget;
	control[4] = RT_COLOR0;
	*(int *)(control + 8) = -1;
	*(void **)(state + STATE_CODE_IMAGES + index * 8) = nullptr;
	*(void **)(state + STATE_CODE_TEXTURES + index * 8) = nullptr;
}

inline void *ImageForUI()
{
	return unk_1486EFAD0 ? unk_1486EFAD0 : unk_1486EFA88;
}

inline void SetViewport(char *state, int x, int y, int width, int height)
{
	*(int *)(state + STATE_VIEWPORT_X) = 0;
	state[STATE_VIEWPORT_CHANGED] = 1;
	int *rect = (int *)(state + STATE_VIEWPORT_RECT);
	rect[0] = x;
	rect[1] = y;
	rect[2] = width;
	rect[3] = height;
}

inline void SetConstantIfNew(char *state, unsigned int index, float x, float y, float z, float w)
{
	float *constant = (float *)(state + STATE_CODE_CONSTANTS + index * 16ull);
	if (constant[0] == x && constant[1] == y && constant[2] == z && constant[3] == w)
		return;
	constant[0] = x;
	constant[1] = y;
	constant[2] = z;
	constant[3] = w;
	++*(unsigned short *)(state + STATE_CODE_CONSTANT_VERSIONS + index * 2ull);
}

template <typename Device>
void DrawParts(char *state, const char *commands, const char *parts, int which, unsigned short renderTarget)  // 141E0A690
{
	static const int everything[4] = {0, 0, 0x2000, 0x2000};
	if (*(const int *)(parts + UI_PARTS_WIDTH) < 1 || *(const int *)(parts + UI_PARTS_HEIGHT) < 1 || !commands)
		return;
	int cleared[UI_PART_MAX], drawn[UI_PART_MAX];
	const int clearedCount = sub_141E0A340(parts, cleared, which);
	const int drawnCount = sub_141E0A0D0(parts, drawn, which);
	if (!clearedCount)
		return;
	unk_143141909 = true;
	if (!unk_143141908)
	{
		unk_143141909 = false;
		return;
	}
	RB_SetRenderTarget(state, renderTarget);
	const GfxRenderTarget *target = (const GfxRenderTarget *)gfx_renderTargetState + renderTarget;
	SetViewport(state, 0, 0, target->baseWidth, target->baseHeight);
	Device::SetScissor(state, everything);
	RB_Set2D(state);
	if (state[STATE_VIEWPORT_CHANGED])
		R_FlushViewportAndScissorUnconditional(state);
	for (int i = 0; i < clearedCount; i++)
	{
		// two texels more on every side, as far as the target goes
		const int *rect = (const int *)parts + cleared[i] * 4;
		const int left = rect[0] - 2 > 0 ? rect[0] - 2 : 0;
		const int top = rect[1] - 2 > 0 ? rect[1] - 2 : 0;
		int width = rect[2] + (rect[0] < 2 ? rect[0] : 2) + 2;
		int height = rect[3] + (rect[1] < 2 ? rect[1] : 2) + 2;
		if (width >= target->baseWidth - left)
			width = target->baseWidth - left;
		if (height >= target->baseHeight - top)
			height = target->baseHeight - top;
		sub_141D50D80(state, unk_1486EFB40, (float)left, (float)top, (float)width, (float)height, 0.0f, 0.0f, 1.0f, 1.0f, 0);
	}
	if (TessIndexCount())
		RB_EndTessSurface(state);
	for (int i = 0; i < drawnCount; i++)
	{
		const int *rect = (const int *)parts + drawn[i] * 4;
		SetCodeImage(state, CODE_TEXTURE_29, ImageForUI());
		*(int *)(state + STATE_SCISSOR_SET) = 1;
		Device::SetScissor(state, rect);
		SetViewport(state, rect[0], rect[1], rect[2], rect[3]);
		RB_Set2D(state);
		sub_141D59AE0(state, commands, drawn[i]);
	}
	*(int *)(state + STATE_SCISSOR_SET) = 0;
	Device::SetScissor(state, everything);
	unk_143141909 = false;
}

template <typename Device>
void DrawFrontend2D()  // 141D46E40
{
	char *state = gfxCmdBufSourceState;
	if (*(const unsigned char *)(backEndData + FRONTEND_2D_FLAGS) & 0x32)
	{
		if (*(const int *)(backEndData + FRONTEND_SCENE_COUNT))
			sub_141D50380(state);
		sub_141DF1770(state, backEndData, unk_1484B11A0);
		*(char **)(state + STATE_INPUT_FRONTEND) = backEndData;
		sub_141E0A690(state, *(const char *const *)(backEndData + FRONTEND_2D_COMMANDS_FOR_PARTS), backEndData + FRONTEND_2D_PARTS, 0,
			RT_UI_PARTS);
		RB_SetRenderTarget(state, word_1486F0DA4);
		int *rect = (int *)(state + STATE_VIEWPORT_RECT);
		rect[0] = 0;
		rect[1] = 0;
		rect[2] = vidConfig_displayWidth;
		rect[3] = vidConfig_displayHeight;
		SetConstantIfNew(state, CODE_CONSTANT_A9, 1.0f, 0.0f, 1.0f, 1.0f);
		SetConstantIfNew(state, CODE_CONSTANT_7, 1.0f, 1.0f, 0.0f, 0.0f);
		SetCodeImage(state, CODE_TEXTURE_29, ImageForUI());
		SetCodeTarget(state, CODE_TEXTURE_UI_PARTS, RT_UI_PARTS);
		const char *frontEnd = backEndData;
		sub_141E0A030(state, frontEnd + FRONTEND_2D_PARTS);
		if (*(const unsigned char *)(frontEnd + FRONTEND_2D_FLAGS) & 2)
		{
			if (const void *commands = *(const void *const *)(frontEnd + FRONTEND_2D_COMMANDS))
				sub_141D59AE0(state, commands, -1);
			sub_141D4FC30(state);
		}
		if (TessIndexCount())
			RB_EndTessSurface(state);
		if (*(void **)(state + STATE_INDEX_BUFFER))
		{
			*(void **)(state + STATE_INDEX_BUFFER) = nullptr;
			Device::UnbindIndexBuffer(state);
		}
		sub_141D45120(state, nullptr, 0, 0, nullptr, 0, 0, nullptr, 0, 0);
	}
	sub_141393620(*(void **)(state + STATE_DEVICE), (void **)(backEndData + FRONTEND_FENCE));
}

// Before a zone's assets go: the render thread stops, and nothing of theirs stays bound for vertices or as a shader.
template <typename Device>
void UnbindAssets()  // 1414E03E0
{
	int nesting = 0;
	if (Sys_IsMainThread())
	{
		nesting = dx_remoteScreenUpdateNesting;
		while (dx_remoteScreenUpdateNesting)
			R_EndRemoteScreenUpdate();
	}
	sub_141DCAC80();
	{
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
		char *state = gfxCmdBufSourceState;
		if (dx_device)
			sub_141D45120(state, nullptr, 0, 0, nullptr, 0, 0, nullptr, 0, 0);
		if (*(void **)(state + STATE_PIXEL_SHADER))
			Device::UnbindPixelShader(state);
		*(void **)(state + STATE_PIXEL_SHADER) = nullptr;
		if (*(void **)(state + STATE_VERTEX_SHADER))
			Device::UnbindVertexShader(state);
		*(void **)(state + STATE_VERTEX_SHADER) = nullptr;
		if (*(void **)(state + STATE_INPUT_LAYOUT))
		{
			Device::UnbindInputLayout(state);
			*(void **)(state + STATE_INPUT_LAYOUT) = nullptr;
		}
		ScopedCriticalSection_Destruct(&lock);
	}
	if (Sys_IsMainThread())
		for (; nesting; nesting--)
			R_BeginRemoteScreenUpdate();
}

template <typename Device>
void FinishFrame(unsigned int flags)  // 141D469A0
{
	if (!(flags & 2))
		return;
	char *state = gfxCmdBufSourceState;
	if (unk_14A333F50)
	{
		// nothing the state remembers as set is
		memset(state + STATE_BLEND_STATE, 0, 3 * sizeof(void *));
		*(int *)(state + STATE_STENCIL_REF) = 0;
		memset(state + STATE_PIXEL_SHADER, 0, 7 * sizeof(void *));
		*(int *)(state + STATE_PIPELINE_TYPE) = 0;
		*(void **)(state + STATE_INPUT_LAYOUT) = nullptr;
		RB_SetRenderTarget(state, RT_LAST_PASS);
		RB_Set2D(state);
		SetCodeTarget(state, CODE_TEXTURE_LAST_PASS, word_1486F0DA4);
		sub_141D50790(state, unk_1486EFDA8, RT_LAST_PASS);
		if (TessIndexCount())
			RB_EndTessSurface(state);
	}
	const int filter = Dvar_GetInt(unk_1486BF6F8);
	if (filter)
	{
		RB_SetRenderTarget(state, word_1486F0DA4);
		SetViewport(state, 0, 0, *(int *)(state + STATE_VIEWPORT_WIDTH), *(int *)(state + STATE_VIEWPORT_HEIGHT));
		RB_Set2D(state);
		sub_141D457F0(state, word_1486F0DA4, RT_COLOR0, RT_COPY_FOR_FILTER, RT_COLOR0);
		SetCodeTarget(state, CODE_TEXTURE_FILTER_SOURCE, RT_COPY_FOR_FILTER);
		if (filter == 1)
			sub_141D50790(state, unk_1486F01C0, word_1486F0DA4);
		else if (filter == 2)
			sub_141D50790(state, unk_1486F01C8, word_1486F0DA4);
		RB_EndTessSurface(state);
	}
	if (unk_154896E7B)
	{
		for (int kind = 0; kind < PACKED_TEXTURE_KINDS; kind++)
			sub_141E08180(nullptr, unk_142F2DE60[kind], kind);
		unk_154896E7B = false;
	}
	sub_141D46720();
	if (unk_14A333F50)
	{
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
		const GfxRenderTarget *target = (const GfxRenderTarget *)gfx_renderTargetState + RT_LAST_PASS;
		Device::CopyCapture(target->resolutions[target->isSceneSized ? gfx_resolutionInUse : 0].colorViews[0]);
		ScopedCriticalSection_Destruct(&lock);
		SetEvent(unk_14D818680);
	}
	if (!unk_14A333F79 && (!r_ignorehwgamma || !OfSessionMode(r_ignorehwgamma)->modified))
		return;
	unk_14A333F79 = false;
	const_cast<dvar_t *>(OfSessionMode(r_ignorehwgamma))->modified = false;
	if (!Dvar_GetBool(r_ignorehwgamma))
		sub_141D46220();
}

// The bits of GfxStateMap::blend[0] that say which channels are written, and what a mask does with the stencil buffer
enum : unsigned int
{
	BLEND_WRITE_MASK = 0x0F000000,
	STENCIL_SETTINGS = 0x1FFF,             // on, three operations and the test, but not the mask
	STENCIL_MASK_DRAW = 0x1D25,            // on; pass, fail and depth-fail: replace; the test: always
	STENCIL_MASK_USE = 0x0C01,             // on; nothing is changed; the test: the reference is less or equal
};

template <typename Device>
bool SetUIStencilState(char *state, unsigned char write, unsigned char stencilRef)  // 141D52690
{
	if (!write && !stencilRef)
		return false;
	const char *techniqueSet = *(const char *const *)(*(const char *const *)(state + STATE_MATERIAL) + MATERIAL_TECHNIQUE_SET);
	const char *technique = *(const char *const *)(techniqueSet + TECHNIQUE_SET_TECHNIQUES +
		*(const unsigned char *)(state + STATE_TECHNIQUE_TYPE) * 8ull);
	GfxStateMap stateMap;
	memcpy(&stateMap, *(const void *const *)(technique + TECHNIQUE_STATE_MAP), sizeof(stateMap));
	stateMap.blend[0] &= ~BLEND_WRITE_MASK;
	stateMap.stencilRef = stencilRef;
	const unsigned int stencil = write ? STENCIL_MASK_DRAW : STENCIL_MASK_USE;
	stateMap.stencilFront = (stateMap.stencilFront & ~STENCIL_SETTINGS) | stencil;
	stateMap.stencilBack = (stateMap.stencilBack & ~STENCIL_SETTINGS) | stencil;
	if (write)
	{
		void *blendState = R_HW_CreateBlendState(&stateMap);
		if (*(void **)(state + STATE_BLEND_STATE) != blendState)
			Device::SetBlend(state, blendState);
	}
	void *depthStencilState = R_HW_CreateDepthStencilState(&stateMap);
	if (*(void **)(state + STATE_DEPTH_STENCIL_STATE) != depthStencilState || *(unsigned int *)(state + STATE_STENCIL_REF) != stencilRef)
		Device::SetDepthStencil(state, depthStencilState, stencilRef);
	return true;
}
}
