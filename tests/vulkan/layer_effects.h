// Anti-aliasing, the particles compute shaders draw and order-independent transparency in test_layer.cpp: each function called both
// ways, every step compared with what is bound at it (`state`); then FXAA on Vulkan, whose later passes are as large as its first says
// (`draw`).
#pragma once

#include "gfx_d3d/fx_compute_render_bodies.h"
#include "gfx_d3d/r_oit_bodies.h"
#include "gfx_d3d/rb_antialias_bodies.h"

// ---- the rest of the engine ------------------------------------------------------------------------------------------
static int s_effectDvars[6];           // FXAA's debug shaders, quincunx, the debug view of particles, their light maps, shadows, the other shaders
static float s_effectFloats[3] = {0.25f, 0.75f, 0.5f};
const dvar_t *r_fxaaDebug = (const dvar_t *)&s_effectDvars[0], *r_smaaQuincunx = (const dvar_t *)&s_effectDvars[1],
	*fx_compute_sprites_debug_draw = (const dvar_t *)&s_effectDvars[2], *fx_compute_sprites_show_lmap = (const dvar_t *)&s_effectDvars[3],
	*fx_compute_sprites_shadow = (const dvar_t *)&s_effectDvars[4], *unk_1486BF190 = (const dvar_t *)&s_effectDvars[5],
	*r_fxaaContrastThreshold = (const dvar_t *)&s_effectFloats[0], *r_fxaaSubpixelRemoval = (const dvar_t *)&s_effectFloats[1],
	*r_fx_backlighting_amount = (const dvar_t *)&s_effectFloats[2];
unsigned int Dvar_GetUnsignedInt(const dvar_t *dvar) { return *(const unsigned int *)dvar; }

static ComputeShaderSetEntry s_effectSets[22];
#define SET(name, index) const ComputeShaderSetEntry *name = &s_effectSets[index];
SET(unk_1486EFEF8, 0) SET(unk_1486EFF00, 1) SET(unk_1486EFF08, 2) SET(unk_1486EFF10, 3) SET(unk_1486EFF18, 4) SET(unk_1486EFF20, 5)
SET(unk_1486EFD38, 6) SET(unk_1486EFD40, 7) SET(unk_1486EFD48, 8) SET(unk_1486EFD50, 9) SET(unk_1486EFD58, 10) SET(unk_1486EFD60, 11)
SET(unk_1486F0B40, 12) SET(unk_1486F0B48, 13) SET(unk_1486F0B50, 14) SET(unk_1486F0B60, 15) SET(unk_1486F0B68, 16) SET(unk_1486F0B70, 17)
SET(unk_1486F0428, 18) SET(unk_1486F0430, 19) SET(unk_1486F0438, 20) SET(unk_1486F0440, 21)
#undef SET
const char *unk_1486EFD10, *unk_1486EFD18, *unk_1486EFD28;
static char s_smaaImage[IMAGE_SIZE];
const char *unk_1486EFB20 = s_smaaImage;
unsigned int unk_148B56C00[4][0x1800];
int unk_148C0EF84;
void sub_141DF2D80(const char *, int, unsigned int *) {}
static int s_technique;
int sub_141D634D0() { return s_technique; }
void RB_FxLinearPingPong(char *view, unsigned short renderTarget)
{
	u16 *pair = (u16 *)(view + antialias::VI_LINEAR_SRC);
	const u16 to = pair[1];
	pair[1] = renderTarget ? renderTarget : pair[0];
	if (!renderTarget)
		pair[0] = to;
}

FxComputeSpriteFrame unk_14A025C60[6];
FxComputeSpriteLmapFrame unk_149F95B40[6];
static char s_workerCommand[0x20];
char *fx_drawWorkerCmd = s_workerCommand, *fx_draw_shadowingWorkerCmd = s_workerCommand, *fx_compute_render_sortWorkerCmd = s_workerCommand;
void jqFlush(unsigned long long *batch, unsigned long long) { CHECK((char *)batch == s_workerCommand + 0x10, "another command waited for"); }

// ---- both ways -----------------------------------------------------------------------------------------------------
static bool s_mustWait;                // Vulkan's FxComputeRender_Dispatch: each pass waits for the one before it
static void NoteGroups(char *state, unsigned int x, unsigned int y, unsigned int z)
{
	CHECK(!s_mustWait || !s_context->device.overlap, "a pass that doesn't wait for the one before it");
	STEP("groups", x, y, z);
	NothingToRun();
}

static GfxBuffer EffectBuffer(u32 size, bool dynamic, bool counter)
{
	GfxBuffer buffer = {};
	GfxBufferObject *object = GfxBufferObject_Create(size, dynamic, nullptr);
	buffer.buffer = object;
	buffer.view = GfxViewObject_CreateBuffer(object, VK_FORMAT_UNDEFINED, 0, size, false);
	buffer.rwView = GfxViewObject_CreateBuffer(object, VK_FORMAT_UNDEFINED, 0, size, counter);
	return buffer;
}

static const void *Written(const GfxBuffer &buffer)  // what mapping it last gave
{
	return GfxBufferObject_Use((GfxBufferObject *)buffer.buffer)->allocation.mapped;
}

static void EffectsStateTest()
{
	const int vendor = dx_vendor;
	dx_vendor = 1, dx_nvapiInitialized = true;
	for (ComputeShaderSetEntry &set : s_effectSets)
		for (u32 v = 0; v < 2; v++)
			set.variants[v].shader = ShaderToTellApart(), set.variants[v].groupSize[0] = set.variants[v].groupSize[1] = set.variants[v].groupSize[2] = 1;
	GfxTextureObject *texture = MakeTexture(VK_FORMAT_R8G8B8A8_UNORM, 4, 1, VK_IMAGE_USAGE_STORAGE_BIT, nullptr);
	*(void **)(s_smaaImage + IMAGE_TEXTURE) = ViewOf(texture);
	for (GfxBuffer *b : {&g_fxaaWorkQueueHBuffer, &g_fxaaWorkQueueVBuffer, &g_smaaMorphologicalWorkQueueHBuffer, &g_smaaMorphologicalWorkQueueVBuffer,
		&g_smaaFilmicWorkQueueBuffer})
		*b = EffectBuffer(64, false, true);
	g_fxaaIndirectBuffer = EffectBuffer(24, false, false), g_smaaIndirectBuffer = EffectBuffer(24, false, false);
	for (u32 i = 0; i < 2; i++)
	{
		GfxSpriteCullTextures &cull = unk_14FB97CE0[i];
		for (void **view : {&cull.rough.rwTexture.view, &cull.roughRough.rwTexture.view, &cull.depthRough.rwTexture.view, &cull.depthRoughAsUint,
			&unk_147C8D6E0[i].view})
			*view = ViewOf(texture, VK_IMAGE_USAGE_STORAGE_BIT);
	}
	FxComputeSpriteFrame *sprites = &unk_14A025C60[2];
	FxComputeSpriteLmapFrame *lmaps = &unk_149F95B40[3];
	for (GfxBuffer *b : {&sprites->positionBuffer, &sprites->dataBuffer, &sprites->litBuffer, &sprites->extraBuffer, &lmaps->buffer})
		*b = EffectBuffer(FX_COMPUTE_SPRITE_MAX * 0x40, b != &sprites->litBuffer, false);
	for (u32 i = 0; i < FX_COMPUTE_SPRITE_MAX; i++)
	{
		memset(sprites->positions[i], (int)(i * 3 + 1), 0x20), memset(sprites->data[i], (int)(i * 5 + 2), 0x40);
		memset(sprites->extra[i], (int)(i * 7 + 3), 0x30), memset(lmaps->infos[i], (int)(i * 11 + 4), 0x30);
		sprites->order[i] = (i * 37 + 5) % FX_COMPUTE_SPRITE_MAX;
	}

	char *view = s_view3D;                 // as Draw3DStateTest leaves it: its lights and their images
	static char settings[0x6240];
	const char *const settingsBefore = draw3d::View<const char *>(view, postfx::VIEW_EXPOSURE);
	Put(view, postfx::VIEW_EXPOSURE, (const char *)settings);
	Put(view, computesprite::VI_SPRITES, 2u), Put(view, computesprite::VI_SPRITE_LMAPS, 3u);
	Put(view, computesprite::VI_DEPTH_FOR_SPRITES, (u16)2), Put(view, oit::VI_MAIN_SCENE_SAVED, (u16)4);
	const u16 targets[] = {3, 0x25, 0x26, 1, 2, 3, 4, 0x27, 0x28};  // from VI_SMAA_EDGES on: edges, temporal, luma, filmic
	memcpy(view + antialias::VI_SMAA_EDGES, targets, sizeof(targets));
	Put(view, antialias::VI_MAIN_SCENE_LUMA, (u16)0x2A), Put(view, antialias::VI_MOTION_VECTORS, (u16)0x2B), Put(view, antialias::VI_MOTION_VECTORS + 2, (u16)4);
	char *const backEndBefore = backEndData;
	backEndData = s_data3D;
	for (u32 run = 0; run < 96; run++)
	{
		Put(view, antialias::VI_LINEAR_SRC, (u16)(run & 1 ? 0x28 : 0x29)), Put(view, antialias::VI_LINEAR_DST, (u16)(run & 1 ? 0x29 : 0x28));
		Put(s_data3D, antialias::FRONTEND_FRAME_COUNT, run / 6), Put(s_data3D, antialias::FRONTEND_FRAME_TIME, 0.016f * (run % 4));
		s_technique = run % 6;
		for (u32 i = 0; i < 6; i++)
			s_effectDvars[i] = Random(i == 2 ? 6 : 2);
		settings[oit::SETTINGS_207C] = run & 1, settings[oit::SETTINGS_2084] = run % 3 == 2, settings[oit::SETTINGS_6230] = run % 5 == 4;
		const u32 counts[] = {0, 1, 31, 32, 33, FX_COMPUTE_SPRITE_MAX}, count = counts[run % 6];
		const auto Run = [&](const char *what, auto call) {
			s_stepCount[0] = s_stepCount[1] = 0;
			const int fails = s_failures;
			static char kept[2][draw3d::VIEWINFO_SIZE], before[draw3d::VIEWINFO_SIZE];
			memcpy(before, view, sizeof(before));
			int side = 0;
			Both(what, [&](char *state) {
				memcpy(view, before, sizeof(before));
				sprites->count = lmaps->count = count;
				for (u32 i = 0; i < 5; i++)
					*(u32 *)(state + STATE_TARGET_SURFACE + i * 4) = (run + i) / 2 % 2;
				*(char **)(state + STATE_FRONTEND) = s_data3D;
				*(int *)(tess + TESS_INDEX_COUNT) = 0;
				Replace(::sub_141D457F0, NoteCopy);
				Replace(::RB_EndTessSurface, NoteEndTess);
				Replace(::R_FlushConstantBuffers, NoteFlush);
				Replace(::sub_141DED7F0, NoteGroups);
				Replace(::R_DispatchComputeShader, NoteGroups);
				s_overlap = false;
				s_context->device.SetOverlap(false);
				if (side && !strcmp(what, "FxComputeRender_Dispatch"))
					s_context->device.SetOverlap(true);  // as R_OIT_Apply calls it
				s_mustWait = side == 1 && !strcmp(what, "FxComputeRender_Dispatch");
				call(state);
				if (s_mustWait)
					CHECK(s_context->device.SetOverlap(false), "%s: run %u: work after it can't overlap any more", what, run);
				s_mustWait = false;
				STEP("after");
				CHECK(!side || !s_context->device.overlap, "%s, run %u: work after it may overlap", what, run);
				s_overlap = false;             // the original leaves it on after the light maps
				memcpy(kept[side++], view, sizeof(before));
				return (int)lmaps->count;
			});
			memcpy(view, before, sizeof(before));
			CHECK(!memcmp(kept[0], kept[1], sizeof(before)), "%s, run %u: the view differs", what, run);
			CHECK(s_stepCount[0] == s_stepCount[1], "%s, run %u: %u steps, the original %u", what, run, s_stepCount[1], s_stepCount[0]);
			for (u32 i = 0; i < s_stepCount[0] && i < s_stepCount[1]; i++)
				if (s_steps[0][i] != s_steps[1][i] || strcmp(s_stepNames[0][i], s_stepNames[1][i]))
				{
					CHECK(false, "%s, run %u: step %u (%s) differs from the original's (%s)", what, run, i, s_stepNames[1][i], s_stepNames[0][i]);
					break;
				}
			return s_failures == fails;
		};
		s_anyOverlap = true;
		if (!Run("RB_FxFXAA", [&](char *state) { RB_FxFXAA(state, view); }) ||
			!Run("sub_141D636C0", [&](char *state) { CHECK(sub_141D636C0(state, view), "SMAA's first passes failed"); }) ||
			!Run("sub_141D63D80", [&](char *state) { sub_141D63D80(state, view); }) ||
			!Run("FxComputeRender_DispatchLmapGen", [&](char *state) { FxComputeRender_DispatchLmapGen(state, view); }))
			return;
		CHECK(!count || !memcmp(Written(lmaps->buffer), lmaps->infos, count * 0x30ull), "run %u: the light maps' data", run);
		if (!Run("FxComputeRender_Dispatch", [&](char *state) { FxComputeRender_Dispatch(state, view); }) ||
			!Run("R_OIT_Apply", [&](char *state) { R_OIT_Apply(state, view); }))
			return;
		for (u32 i = 0; i < count; i++)
			if (memcmp((const char *)Written(sprites->positionBuffer) + i * 0x20, sprites->positions[sprites->order[i]], 0x20) ||
				memcmp((const char *)Written(sprites->dataBuffer) + i * 0x40, sprites->data[sprites->order[i]], 0x40) ||
				memcmp((const char *)Written(sprites->extraBuffer) + i * 0x30, sprites->extra[sprites->order[i]], 0x30))
			{
				CHECK(false, "run %u: particle %u isn't the one that comes there", run, i);
				break;
			}
		s_anyOverlap = false;
	}
	backEndData = backEndBefore;
	Put(view, postfx::VIEW_EXPOSURE, settingsBefore);
	dx_vendor = vendor, dx_nvapiInitialized = false;
}

// ---- FXAA, read back -------------------------------------------------------------------------------------------------
// Its shaders here: the first counts a group for each queue, the second turns the counts into 8 by 1 groups across and 4 by 2 down, and
// those two copy the luma with its colours moved along, one way and the other.
static void FXAATest(GfxContext *context)
{
	s_scene = "FXAA";
	s_blurring = true;
	char *state = gfxCmdBufSourceState;
	Make3DTargets(1);
	const char *const names[] = {"layer_count_cs", "layer_arguments_cs", "layer_blur_cs", "layer_blur_back_cs"};
	for (u32 i = 0; i < 4; i++)
	{
		unsigned int length;
		char *code = ReadShader(names[i], &length);
		ComputeShader &shader = s_effectSets[i].variants[0];
		shader.shader = GfxShaderObject_Get(GFXVK_CS, code, length);
		CHECK(shader.shader, "%s: %s", names[i], gfxVk.error);
		shader.groupSize[0] = shader.groupSize[1] = i == 1 ? 1 : 8, shader.groupSize[2] = 1;
	}
	g_fxaaWorkQueueHBuffer = EffectBuffer(64, false, true), g_fxaaWorkQueueVBuffer = EffectBuffer(64, false, true);
	g_fxaaIndirectBuffer = EffectBuffer(24, false, false);
	GfxBufferObject *arguments = (GfxBufferObject *)g_fxaaIndirectBuffer.buffer;
	g_fxaaIndirectBuffer.rwView = GfxViewObject_CreateBuffer(arguments, VK_FORMAT_R32_UINT, 0, 24, false);
	Put(s_view3D, antialias::VI_LINEAR_DST, (u16)0x28), Put(s_view3D, antialias::VI_MAIN_SCENE_LUMA, (u16)0x29);
	s_effectDvars[0] = 0;
	*(u32 *)(state + STATE_TARGET_SURFACE) = 0;
	const auto Clear = [&](u32 target, float r, float g, float b, float a) {
		const float color[4] = {r, g, b, a};
		context->device.ClearColor(&((GfxTargetObject *)s_targets[target].resolutions[0].colorViews[0])->target, color);
	};
	for (u32 time = 0; time < 2; time++)  // the counters start from nothing each time
	{
		Clear(0x28, 0, 0, 0, 0), Clear(0x29, 1, 0.2f, 0.4f, 0.6f);
		context->device.dispatchCount = 0;
		RB_FxFXAA(state, s_view3D);
		CHECK(context->device.dispatchCount == 4, "%u passes", (u32)context->device.dispatchCount);
		CHECK(!context->readWriteViews[GFXVK_CS][0] && !context->readWriteViews[GFXVK_CS][1] && !context->readWriteViews[GFXVK_CS][2], "a target is still bound");
		ReadTarget(context, 0x28, 0);
		Pixel(64, 0, 0, 102, 255, 51, 153, "down, first pixel");
		Pixel(64, 31, 15, 102, 255, 51, 153, "down, last pixel");
		Pixel(64, 32, 0, 51, 102, 255, 153, "across");
		Pixel(64, 63, 7, 51, 102, 255, 153, "across, last pixel");
		Pixel(64, 32, 8, 0, 0, 0, 0, "below what is done across");
		Pixel(64, 0, 16, 0, 0, 0, 0, "below what is done down");
	}
	// too large to do: nothing at all
	s_targets[0x28].resolutions[0].width = 4097;
	context->device.dispatchCount = 0;
	RB_FxFXAA(state, s_view3D);
	CHECK(!context->device.dispatchCount, "a picture that is too large was done");
	s_targets[0x28].resolutions[0].width = 64;
	s_blurring = false;
}
