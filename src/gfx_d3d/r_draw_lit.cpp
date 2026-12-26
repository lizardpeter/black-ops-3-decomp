// Drawing a view's lists. The names of the draw functions and callbacks come from PS4 gfx_d3d/r_draw_lit.cpp.

#include "gfx_d3d/r_draw_lit.h"
#include "gfx_d3d/rb_antialias_bodies.h"
#include "gfx_d3d/rb_lighting_bodies.h"
#include "gfx_d3d/rb_ssao.h"

// 141D4A810
// The world gets 63/64 of the depth range. The viewmodel gets the rest. Mode 2 uses all of it.
void sub_141D4A810(char *state, int mode)
{
	int &current = *(int *)(state + STATE_UNKNOWN_566C);
	if (current == mode)
		return;
	current = mode;
	float *range = (float *)(state + STATE_DEPTH_RANGE);
	range[0] = mode == 0 ? 0.984375f : 1.0f;
	range[1] = mode == 1 ? 0.984375f : 0.0f;
	if (void *device = *(void **)(state + STATE_DEVICE))
		sub_141D4A790(device, (const int *)(state + STATE_VIEWPORT_SENT), range[0], range[1]);
}

// 141DF18A0
// The shader constant is an integer mask in all four lanes (the bit pattern of 1, not the float 1.0).
void sub_141DF18A0(char *state, int one, int viewmodel, int cameraMode)
{
	*(int *)(state + lighting::STATE_22BC) = one;
	if (viewmodel != *(const int *)(state + SOURCE_VIEW_MODEL_MODE))
	{
		++*(unsigned short *)(state + STATE_MATRIX_VERSIONS + 2);
		++*(unsigned short *)(state + STATE_MATRIX_VERSIONS + 4);
		*(int *)(state + SOURCE_VIEW_MODEL_MODE) = viewmodel;
	}
	sub_141D4A810(state, viewmodel);
	int *mask = (int *)(state + STATE_CODE_CONSTANTS + lighting::STATE_CODE_CONSTANT_D4 * 16);
	mask[0] = mask[1] = mask[2] = mask[3] = viewmodel == 1;
	++*(unsigned short *)(state + STATE_CODE_CONSTANT_VERSIONS + lighting::STATE_CODE_CONSTANT_D4 * 2);
	*(int *)(state + SOURCE_CAMERA_MODE) = cameraMode;
}

static GfxDrawSurfListInfo *DrawList(const char *viewInfo, int type)
{
	return draw3d::View<GfxDrawSurfListInfo *>(viewInfo, draw3d::VI_DRAW_LISTS) + type;
}

// 141D8F970
void RB_SetSonarCodeImages(char *state, const char *viewInfo)
{
	if (DrawList(viewInfo, DRAWLIST_SONAR)->drawSurfCount)
	{
		const unsigned short sonar = draw3d::View<unsigned short>(viewInfo, 0xB0E64);
		compute::SetCodeTargetPart(state, 42, sonar, RT_COLOR0);
		compute::SetCodeTargetPart(state, 43, sonar, RT_DEPTH);
		compute::SetCodeTargetPart(state, 19, draw3d::View<unsigned short>(viewInfo, draw3d::VI_SCENE_COPY2_TARGET), RT_DEPTH);
	}
	else
	{
		compute::SetCodeSource(state, 42, unk_1486EFA98, nullptr);
		compute::SetCodeSource(state, 43, unk_1486EFA98, nullptr);
		compute::SetCodeSource(state, 19, unk_1486EFA98, nullptr);
	}
}

void sub_141D8D9B0(unsigned long long *begin, unsigned long long *end);

static void SortSurfs(const GfxDrawSurfListInfo *list)
{
	unsigned long long *begin = const_cast<unsigned long long *>(list->drawSurfs);
	sub_141D8D9B0(begin, begin + (int)list->drawSurfCount);
}

// 141D8FAA0
void R_DrawGBufferCallback(const int *which, char *state, const char *viewInfo, void *drawList)
{
	const int type = *which;
	RB_SetRenderTarget(state, draw3d::View<unsigned short>(viewInfo, draw3d::VI_TARGET_DD4));
	R_SetDrawListCodeTextures(state, viewInfo, false, 0, 0);
	if (type == 1 || type == 4 || type == 5)
		compute::SetCodeTargetPart(state, 79, draw3d::View<unsigned short>(viewInfo, lighting::VI_RESOLVED_NORMAL_TARGET), RT_COLOR0);
	if (draw3d::View<const char *>(viewInfo, 0x400)[0x1D30])
	{
		const int offset = *(const int *)(state + SOURCE_CAMERA_MODE) == 1 ? 0xB2720 : 0xB2718;
		R_SetConstantBuffer(state, 7, draw3d::View<const void *>(viewInfo, offset));
	}
	R_DrawSurfs(state, (const GfxDrawSurfListInfo *)drawList);
}

// 141D8FDE0
void R_DrawSonarCallback(const int *, char *state, const char *viewInfo, void *drawList)
{
	RB_SetRenderTarget(state, draw3d::View<unsigned short>(viewInfo, 0xB0E64));
	R_DrawSurfs(state, (const GfxDrawSurfListInfo *)drawList);
}

// 141D8FF50
void R_DrawTransCallback(const int *which, char *state, const char *viewInfo, void *drawList)
{
	const auto *list = (const GfxDrawSurfListInfo *)drawList;
	const bool oit = draw3d::View<char>(viewInfo, draw3d::VI_HAS_OIT) && *which == DRAWLIST_OIT;
	unsigned short target = draw3d::View<unsigned short>(viewInfo, draw3d::VI_SCENE_TARGET);
	if (oit)
	{
		sub_141DC7F90(state);
		target = draw3d::View<unsigned short>(viewInfo, 0xB0DBC);
	}
	RB_SetRenderTarget(state, target);
	R_SetDrawListCodeTextures(state, viewInfo, true, list->needResolve, list->needDepthResolve);
	const char *data = *(const char *const *)(state + STATE_FRONTEND);
	*(const void **)(state + STATE_CODE_BUFFERS + 11 * 8) = *(const void *const *)(data + 0x8A350);
	R_DrawSurfs(state, list);
	if (oit)
		sub_141DC8040(state);
}

// 141D90170
void R_DrawViewModelTransCallback(const int *which, char *state, const char *viewInfo, void *drawList)
{
	const auto *list = (const GfxDrawSurfListInfo *)drawList;
	const int type = *which;
	SortSurfs(list);
	if (type == DRAWLIST_VIEWMODEL_TRANS)
		RB_SetRenderTarget(state, draw3d::View<unsigned short>(viewInfo, draw3d::VI_SCENE_TARGET));
	else if (type == DRAWLIST_VIEWMODEL_TRANS + 1)
	{
		antialias::TargetGroup group = {};
		group.depth = draw3d::View<unsigned short>(viewInfo, draw3d::VI_SCENE_TARGET);
		group.Add(draw3d::View<unsigned short>(viewInfo, 0xB0DBE));
		RB_SetRenderTargetCombo(state, (const char *)&group);
		backend::SetConstantIfNew(state, 7, 1.0f, 1.0f, 0.0f, 1.0f);
	}
	R_SetDrawListCodeTextures(state, viewInfo, true, list->needResolve, list->needDepthResolve);
	R_DrawSurfs(state, list);
}

static void DrawLitSurfs(char *state, const char *viewInfo, void *drawList, int target, int depthMode, bool resolve)
{
	const auto *list = (const GfxDrawSurfListInfo *)drawList;
	RB_SetRenderTarget(state, draw3d::View<unsigned short>(viewInfo, target));
	sub_141D4A810(state, depthMode);
	R_SetDrawListCodeTextures(state, viewInfo, resolve, resolve ? list->needResolve : 0, resolve ? list->needDepthResolve : 0);
	R_DrawSurfs(state, list);
}

// 141D90660
void sub_141D90660(const int *, char *state, const char *viewInfo, void *drawList)
{
	DrawLitSurfs(state, viewInfo, drawList, draw3d::VI_SCENE_TARGET, 0, false);
}

// 141D90700
void sub_141D90700(const int *, char *state, const char *viewInfo, void *drawList)
{
	DrawLitSurfs(state, viewInfo, drawList, draw3d::VI_SCENE_TARGET, 0, true);
}

// 141D907A0
void sub_141D907A0(const int *, char *state, const char *viewInfo, void *drawList)
{
	DrawLitSurfs(state, viewInfo, drawList, draw3d::VI_SCENE_TARGET, 1, false);
}

// 141D90850
void sub_141D90850(const int *, char *state, const char *viewInfo, void *drawList)
{
	DrawLitSurfs(state, viewInfo, drawList, 0xB0DD6, 1, false);
}

// 141D90900
void sub_141D90900(const int *, char *state, const char *viewInfo, void *drawList)
{
	DrawLitSurfs(state, viewInfo, drawList, 0xB0DD6, 0, false);
}

void sub_141D8DBA0(unsigned long long *begin, unsigned long long *end);

// 141D8F3C0
// Transparent surfaces use a different sort followed by reversal. OIT keeps the ordinary order.
void sub_141D8F3C0(const GfxDrawSurfListInfo *list, unsigned char reverse)
{
	if (!reverse)
	{
		SortSurfs(list);
		return;
	}
	unsigned long long *surfs = const_cast<unsigned long long *>(list->drawSurfs);
	const int count = (int)list->drawSurfCount;
	sub_141D8DBA0(surfs, surfs + count);
	for (int i = 0; i < count / 2; ++i)
	{
		const unsigned long long first = surfs[i];
		surfs[i] = surfs[count - 1 - i];
		surfs[count - 1 - i] = first;
	}
}

// 141D8FB90
void R_DrawGBuffer(const char *viewInfo, const char *drawList, char *state, int list)
{
	const bool viewmodel = (unsigned int)list <= 1;
	sub_141DF18A0(state, 1, viewmodel, viewmodel);
	SortSurfs((const GfxDrawSurfListInfo *)drawList);
	draw3d::SetViewRect(state, viewInfo);
	R_DrawCall(R_DrawGBufferCallback, &list, state, viewInfo, const_cast<char *>(drawList), viewInfo);
}

// 141D8FC40
void R_DrawLit(const char *viewInfo, const char *drawList, char *state, int list)
{
	const bool viewmodel = list == 14 || list == 15;
	sub_141DF18A0(state, 1, viewmodel, viewmodel);
	const auto *info = (const GfxDrawSurfListInfo *)drawList;
	if (list == DRAWLIST_OIT)
		sub_141D8F3C0(info, !viewInfo[draw3d::VI_HAS_OIT]);
	else if (list == DRAWLIST_TRANS || list == DRAWLIST_TRANS + 1 || list == DRAWLIST_VIEWMODEL_TRANS)
		sub_141D8F3C0(info, 1);
	else
		SortSurfs(info);

	draw3d::SetViewRect(state, viewInfo);
	GfxDrawCallFunction *draw;
	switch (list)
	{
	case 7: case 8:   draw = sub_141D90660; break;
	case 9: case 10:  draw = sub_141D90700; break;
	case 12: case 13: draw = sub_141D90900; break;
	case 14:          draw = sub_141D907A0; break;
	case 15:          draw = sub_141D90850; break;
	default:          return;
	}
	R_DrawCall(draw, (const int *)viewInfo, state, viewInfo, const_cast<char *>(drawList), viewInfo);
}

// 141D8FE20
// Sorts the list passed in, then draws the view's whole list.
void R_DrawSonar(const char *viewInfo, const char *drawList, char *state, int list)
{
	sub_141DF18A0(state, 1, 0, 0);
	SortSurfs((const GfxDrawSurfListInfo *)drawList);
	draw3d::SetViewRect(state, viewInfo);
	R_DrawCall(R_DrawSonarCallback, nullptr, state, viewInfo, DrawList(viewInfo, list), viewInfo);
}

// 141D90000
void sub_141D90000(const char *viewInfo, char *state, unsigned int type, unsigned char oit)
{
	sub_141DF18A0(state, 1, 0, 0);
	sub_141D8F3C0(draw3d::View<GfxDrawSurfListInfo *>(viewInfo, draw3d::VI_DRAW_LISTS) + type, oit ^ 1);
	draw3d::SetViewRect(state, viewInfo);
	int list = (int)type;
	R_DrawCall(R_DrawTransCallback, &list, state, viewInfo,
	           draw3d::View<GfxDrawSurfListInfo *>(viewInfo, draw3d::VI_DRAW_LISTS) + type, viewInfo);
}

// 141D90130
void R_DrawTrans(const char *viewInfo, const char *, char *state, int list)
{
	sub_141D90000(viewInfo, state, list, 0);
}

// 141D90150
void R_DrawOIT(const char *viewInfo, const char *, char *state, int)
{
	sub_141D90000(viewInfo, state, DRAWLIST_OIT, viewInfo[draw3d::VI_HAS_OIT]);
}

// 141D902D0
void R_DrawViewModelTrans(const char *viewInfo, const char *, char *state, int list)
{
	sub_141DF18A0(state, 1, 1, 1);
	draw3d::SetViewRect(state, viewInfo);
	R_DrawCall(R_DrawViewModelTransCallback, &list, state, viewInfo, DrawList(viewInfo, list), viewInfo);
}

extern const char *unk_143B131A0[];
extern int unk_143B13240;
extern const void *unk_1486EFAF0[6];  // PS4: two sets of weather gloss, color and normal maps

static const char *DrawListImages()
{
	for (int i = 0; i < unk_143B13240; ++i)
	{
		const char *entry = unk_143B131A0[i];
		const int type = *(const int *)(entry + 0x321C8);
		if (type == 6 || type == 7)
			if (const char *images = *(const char *const *)(entry + 0x32168))
				return images;
	}
	return nullptr;
}

// 141D8F430
void R_SetDrawListCodeTextures(char *state, const char *viewInfo, bool transparent, int needResolve, int needDepthResolve)
{
	const auto Target = [viewInfo](int offset) { return draw3d::View<unsigned short>(viewInfo, offset); };
	if (transparent && needResolve)
	{
		const unsigned short saved = *(const unsigned short *)(state + STATE_RENDER_TARGET);
		sub_141D457F0(state, Target(draw3d::VI_SCENE_TARGET), RT_COLOR0, Target(draw3d::VI_SCENE_COPY_TARGET), RT_COLOR0);
		if (needDepthResolve)
			sub_141D457F0(state, Target(draw3d::VI_SCENE_TARGET), RT_DEPTH, Target(draw3d::VI_SCENE_COPY_TARGET), RT_DEPTH);
		RB_SetRenderTarget(state, saved);
	}

	const bool depthCopied = transparent && (viewInfo[draw3d::VI_COPY_DEPTH] || needDepthResolve);
	compute::SetCodeTargetPart(state, 9, Target(draw3d::VI_SCENE_COPY_TARGET), RT_COLOR0);
	compute::SetCodeTargetPart(state, 16, Target(depthCopied ? draw3d::VI_SCENE_COPY_TARGET : draw3d::VI_DEPTH_TARGET), RT_DEPTH);
	const unsigned int frame = lighting::Frame(state);
	compute::SetCodeSource(state, 17, nullptr, PreviousUberResolve(state, frame));
	compute::SetCodeTargetPart(state, 99, Target(lighting::VI_TARGET_E2E), RT_COLOR0);
	const unsigned short motion = Target(antialias::VI_MOTION_VECTORS + 2 * (frame & 1));
	compute::SetCodeSource(state, 100, nullptr, &compute::PartsOf(state, motion)->textures[RT_COLOR0]);
	compute::SetCodeTargetPart(state, 18, Target(0xB0DB4), RT_DEPTH);
	compute::SetCodeTargetPart(state, 85, sub_141D6DD20(state, viewInfo), RT_COLOR0);
	compute::SetCodeSource(state, 86, nullptr, sub_141D6DDB0(state, viewInfo));
	compute::SetCodeTargetPart(state, 34, 19, RT_COLOR0);
	RB_SetSonarCodeImages(state, viewInfo);

	const char *images = DrawListImages();
	compute::SetCodeSource(state, 20, images ? images + 0x18 : unk_1486EFA90, nullptr);
	compute::SetCodeSource(state, 21, images ? images + 0x130 : unk_1486EFAA8, nullptr);
	for (int i = 0; i < 6; ++i)
		compute::SetCodeSource(state, 88 + i, unk_1486EFAF0[i], nullptr);
	// All four go to the very same slot. Even an empty last image overwrites the earlier ones.
	for (int i = 0; i < 4; ++i)
	{
		const void *image = draw3d::View<const void *>(viewInfo, 0xB24A8 + i * 8);
		compute::SetCodeSource(state, 95, image ? image : unk_1486EFA88, nullptr);
	}
}
