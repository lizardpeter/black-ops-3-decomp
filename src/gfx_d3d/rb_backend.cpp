// A frame on the render thread: its 3D scenes, its 2D, and its end. Most of the original names are unknown; source path assumed
// from the engine lineage (IW's rb_backend.cpp draws the frame on the render thread). docs/late-latch.md, "The path", step 7.

#include "gfx_d3d/rb_backend.h"

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/rb_backend_bodies.h"
#include "gfx_d3d/rb_draw3d.h"

#define T7_SOURCE "gfx_d3d/rb_backend.cpp"
#include <t7_static.h>

static void RB_DrawScene(char *frontEnd, char *viewInfo)
{
	if (dword_1486BEEA0)
	{
		RB_StandardDrawCommands(gfxCmdBufSourceState, frontEnd, viewInfo);
		return;
	}
	sub_141DF1770(gfxCmdBufSourceState, frontEnd, *(void **)(viewInfo + VIEW_INFO_INPUT));
	RB_SetRenderTarget(gfxCmdBufSourceState, word_1486F0DA4);
}

// 141D46D30  gfx_d3d/rb_backend.cpp
// Draws the frame's last scene, and the one before it as well when the last asks for that (+0xB24C8): during play
// through RB_StandardDrawCommands, before the renderer is up by setting up the source state and the first technique only.
void sub_141D46D30()
{
	char *frontEnd = backEndData;
	if (!*(int *)(frontEnd + FRONTEND_SCENE_COUNT))
		return;
	unsigned int last = *(unsigned int *)(frontEnd + FRONTEND_LAST_SCENE);
	char *viewInfo = *(char **)(frontEnd + FRONTEND_SCENES) + (unsigned long long)last * VIEW_INFO_SIZE;
	if (!*(char *)(viewInfo + VIEW_INFO_DRAW_PREVIOUS))
	{
		RB_DrawScene(frontEnd, viewInfo);
		return;
	}
	long long index = (int)last;
	long long first = (int)(last - 1);
	if (index < first)
		return;
	long long offset = index * VIEW_INFO_SIZE;
	for (long long count = index - first + 1; count; count--, offset -= VIEW_INFO_SIZE)
		RB_DrawScene(frontEnd, *(char **)(frontEnd + FRONTEND_SCENES) + offset);
}

struct Direct3DDevice
{
	static void SetScissor(char *state, const int *rect)
	{
		const int sides[4] = {rect[0], rect[1], rect[0] + rect[2], rect[1] + rect[3]};
		ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_RSSetScissorRects, 1u, sides);
	}
	static void UnbindIndexBuffer(char *state)
	{
		ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_IASetIndexBuffer, (void *)nullptr, (unsigned int)DXGI_FORMAT_R16_UINT, 0u);
	}
	static void UnbindPixelShader(char *state)
	{
		ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_PSSetShader, (void *)nullptr, (void *)nullptr, 0u);
	}
	static void UnbindVertexShader(char *state)
	{
		ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_VSSetShader, (void *)nullptr, (void *)nullptr, 0u);
	}
	static void UnbindInputLayout(char *state)
	{
		ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_IASetInputLayout, (void *)nullptr);
	}
	static void CopyCapture(void *targetView)
	{
		void *texture;
		ComCall<void>(targetView, VIEW_GetResource, &texture);
		ComCall<void>(dx_context, CTX_CopyResource, unk_14D818670, texture);
		ComCall<unsigned long>(texture, UNK_Release);
	}
	static void SetBlend(char *state, void *blendState)
	{
		ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_OMSetBlendState, blendState, (const float *)nullptr, 0xFFFFFFFFu);
	}
	static void SetDepthStencil(char *state, void *depthStencilState, unsigned char stencilRef)
	{
		ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_OMSetDepthStencilState, depthStencilState, (unsigned int)stencilRef);
	}
};

// 141E0A690  gfx_d3d (file unknown)
// Draws the parts of a frame's 2D that go to a texture first: clears each part's rectangle with a margin of two texels, then
// runs the part's commands with the viewport and scissor on it.
void sub_141E0A690(char *state, const char *commands, const char *parts, int which, unsigned short renderTarget)
{
	backend::DrawParts<Direct3DDevice>(state, commands, parts, which, renderTarget);
}

// 141D46E40  gfx_d3d/rb_backend.cpp
// The frame's 2D over its scenes: the scenes' own, the parts that go to a texture first, then the rest to the frame's target
// at the display's size. Nothing is left bound for vertices and indices; the frame's fence comes last, 2D or not.
void sub_141D46E40()
{
	backend::DrawFrontend2D<Direct3DDevice>();
}

// 141D469A0  gfx_d3d/rb_backend.cpp
// Finishes a frame and presents it: a copy drawn for the video capture when it is on, a filter over the frame when one is
// chosen, small textures packed again when that is asked for; after presenting, the capture is told and the gamma table is set
// when it is due.
void sub_141D469A0(void *, unsigned int flags, void *)
{
	backend::FinishFrame<Direct3DDevice>(flags);
}

// 141D52690  gfx_d3d/rb_draw_cmds.cpp
// For the menus' masks: what the material in use draws goes to the stencil buffer (`write`: colour is left alone and the
// reference written everywhere), or is kept to where the buffer holds at least the reference. False with neither, when nothing
// is set. The state isn't told what was set, so its callers clear what it remembers when they are done. Name from the PS4
// builds.
bool RB_SetUIStencilState(char *state, unsigned char write, unsigned char stencilRef)
{
	return backend::SetUIStencilState<Direct3DDevice>(state, write, stencilRef);
}

// 1414E03E0  database/db_registry.cpp (file assumed from its neighbours)
// Called before a zone's assets are freed (1414DE130, 1414E0180): waits for the render thread, a loading screen it may be
// drawing by itself included, and takes the vertex buffers, the shaders and the input layout it drew with last off the
// device, since they may be the zone's.
void sub_1414E03E0()
{
	backend::UnbindAssets<Direct3DDevice>();
}
