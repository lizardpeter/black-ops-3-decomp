// The surface list walkers. Names and depth-only options from the PS4 builds' gfx_d3d/rb_backend.cpp.

#include "gfx_d3d/r_draw_lit.h"
#include "gfx_d3d/r_drawcall_bodies.h"
#include "gfx_d3d/rb_draw3d_bodies.h"

// 141E0A030
// Six sets of UI3D texture coordinates. A scene without the UI backend uses a small corner of the image.
void sub_141E0A030(char *state, const char *parts)
{
	for (int i = 0; i < 6; ++i)
	{
		if (parts)
		{
			const float *rect = (const float *)(parts + 0x7E0 + 16 * i);
			compute::SetConstant(state, 0xB1 + i, rect[0], rect[1], rect[2], rect[3]);
		}
		else
			compute::SetConstant(state, 0xB1 + i, 0.0f, 0.0f, 0.01f, 0.01f);
	}
}

static void SetSurfaceTime(char *state, const GfxDrawSurfListInfo *list)
{
	const bool temporal = list->view ? !list->view[draw3d::VI_TO_IMAGE] : list->cameraView != 0;
	R_SetGameTime(state, temporal, *(const float *)(state + draw3d::STATE_VIEW_TIME + 4));
	R_SetSubpixelOffset(state, temporal);
}

// 141D45FA0
void R_DrawSurfs(char *state, const GfxDrawSurfListInfo *list)
{
	R_Set3D(state);
	if (state[STATE_VIEWPORT_CHANGED])
		R_FlushViewportAndScissorUnconditional(state);
	SetSurfaceTime(state, list);
	const unsigned int count = list->count;
	sub_141E0A030(state, list->view ? list->view + draw3d::VI_2D_PARTS : nullptr);
	for (unsigned int index = 0; index != count;)
		index += sub_141D45D40(state, const_cast<GfxDrawSurfListInfo *>(list), index);
}

// 141D46060
// Missing techniques skip a single draw. The stencil pass uses the ordinary rasterizer regardless of the other options.
void R_DrawSurfsDepthOnly(char *state, const GfxDrawSurfListInfo *list, bool reverseCullMode, bool disableDepthClipping, bool setStencil)
{
	R_Set3D(state);
	if (state[STATE_VIEWPORT_CHANGED])
		R_FlushViewportAndScissorUnconditional(state);
	sub_141E0A030(state, list->view ? list->view + draw3d::VI_2D_PARTS : nullptr);
	SetSurfaceTime(state, list);

	const GfxDrawCall *const *draws = list->draws;
	for (unsigned int index = 0; index != list->count;)
	{
		const unsigned char type = list->techniqueType;
		const char *material = drawcall::MaterialOf(draws[index]);
		const char *technique = drawcall::TechniqueOf(material, type);
		if (!technique)
		{
			++index;
			continue;
		}
		const auto *map = *(const GfxStateMap *const *)(technique + TECHNIQUE_STATE_MAP);
		void *rasterizer = map->rasterizerState;
		if (!setStencil)
		{
			if (reverseCullMode)
				rasterizer = map->secondRasterizerState;
			else if (disableDepthClipping)
				rasterizer = map->depthClipDisabledRasterizerState;
		}
		R_SetStateInternal(state, map->blendState, setStencil ? map->decalDepthStencilState : map->depthStencilState, rasterizer, map->stencilRef);
		const char *method = technique + TECHNIQUE_DRAW_METHODS;
		*(const char **)(state + STATE_MATERIAL) = material;
		state[STATE_TECHNIQUE_TYPE] = type;
		*(const char **)(state + STATE_TECHNIQUE) = technique;
		*(const char **)(state + STATE_PIPELINE) = method;
		R_SetShaderPipeline(state, method);
		R_SetupDrawMethodArgs(state, *(const unsigned char *)(method + PIPELINE_ARGUMENT_COUNT),
		                      *(const MaterialShaderArgument *const *)(method + PIPELINE_ARGUMENTS));
		index += sub_141D45910(state, list, index);
	}
}
