// Drawing a scene in test_layer.cpp: rb_draw3d.cpp's functions called both ways, every step they take compared with what is bound at it
// (`state`); then the volumetric lights' two blurring passes on Vulkan, read back (`draw`).
#pragma once

#include "gfx_d3d/rb_draw3d_bodies.h"
#include "gfx_d3d/rb_lighting_bodies.h"
#include "gfx_d3d/rb_postfx_bodies.h"
#include "gfx_d3d/rb_sunshadow_bodies.h"

// ---- the rest of the engine: each call is noted with what is bound at it ---------------------------------------------
static bool s_blurring;                // the second test
static bool s_anyOverlap;              // whether work may overlap isn't compared (layer_effects.h)
static u32 Mix(u32 hash, const void *data, size_t size)
{
	for (size_t i = 0; i < size; i++)
		hash = (hash ^ ((const u8 *)data)[i]) * 16777619u;
	return hash;
}
static u32 BoundHash()
{
	u32 hash = 2166136261u;
	const bool vulkan = STATE_FIELD(s_sides[1].state, STATE_DEVICE) == s_context && *(const u8 *)(void *)::RB_ApplyVolumetricLights == 0xFF;
	for (u32 i = 0; i < 8; i++)
	{
		const void *view = vulkan ? s_context->readWriteViews[GFXVK_CS][i] : s_bound.computeReadWrite[i];
		hash = Mix(hash, &view, 8);
	}
	for (u32 i = 0; i < 64; i++)
	{
		const void *view = vulkan ? s_context->views[GFXVK_CS][i] : s_bound.views[GFXVK_CS][i];
		hash = Mix(hash, &view, 8);
	}
	for (u32 i = 0; i < 16; i++)
	{
		const GfxSamplerObject *bound = (const GfxSamplerObject *)s_bound.samplers[GFXVK_CS][i];
		const VkSampler sampler = vulkan ? s_context->device.bindings[GFXVK_CS].samplers[i] : bound ? bound->sampler : VK_NULL_HANDLE;
		hash = Mix(hash, &sampler, sizeof(sampler));
	}
	const GfxShaderObject *shader = (const GfxShaderObject *)s_bound.shaders[GFXVK_CS];
	const GfxVkShader *made = vulkan ? s_context->device.shaders[GFXVK_CS] : shader ? shader->shader : nullptr;
	hash = Mix(hash, &made, 8);
	const bool overlap = s_anyOverlap ? false : vulkan ? s_context->device.overlap : s_overlap;
	hash = Mix(hash, &overlap, 1);
	const VkRect2D &r = s_context->device.scissor;
	const int *b = s_bound.scissor;
	const auto Size = [](int from, int to) { return to > from ? to - from : 0; };  // one with nothing in it has no size on Vulkan
	const int scissor[4] = {vulkan ? r.offset.x : b[0], vulkan ? r.offset.y : b[1], vulkan ? (int)r.extent.width : Size(b[0], b[2]), vulkan ? (int)r.extent.height : Size(b[1], b[3])};
	return Mix(hash, scissor, sizeof(scissor));
}
static u32 s_steps[2][512], s_stepCount[2];
static const char *s_stepNames[2][512];
static void Step(const char *state, const char *name, std::initializer_list<unsigned long long> values = {})
{
	if (s_blurring)
		return;
	const int side = *(const u8 *)(void *)::RB_ApplyVolumetricLights == 0xFF;
	u32 hash = BoundHash();
	for (unsigned long long v : values)
		hash = Mix(hash, &v, 8);
	hash = Mix(hash, state + STATE_CODE_CONSTANTS, 0x1DD0 - STATE_CODE_CONSTANTS);
	hash = Mix(hash, state + STATE_CODE_CONSTANT_VERSIONS, STATE_TEXTURES - STATE_CODE_CONSTANT_VERSIONS);
	if (s_stepCount[side] < 512)
		s_steps[side][s_stepCount[side]] = hash, s_stepNames[side][s_stepCount[side]++] = name;
}
#define STEP(name, ...) Step(state, name, {__VA_ARGS__})
#define P(pointer) ((unsigned long long)(pointer))

static int s_threeDvars[2];
const dvar_t *unk_1486BF5A8 = (const dvar_t *)&s_threeDvars[1], *unk_1486BF850 = (const dvar_t *)&s_threeDvars[1], *unk_1486BF7D8 = (const dvar_t *)&s_threeDvars[0],
	*unk_1486BF780 = (const dvar_t *)&s_threeDvars[1];
static int s_shadowed, s_fogOn = 1;
const dvar_t *unk_1486BF790 = (const dvar_t *)&s_shadowed, *unk_1486BF7B0 = (const dvar_t *)&s_fogOn;
static const float s_blurFilter[3] = {0.5f, 2, 3};
const dvar_t *unk_1486BF758 = (const dvar_t *)&s_blurFilter[0], *unk_1486BF768 = (const dvar_t *)&s_blurFilter[1], *unk_1486BF7C8 = (const dvar_t *)&s_blurFilter[2];
const dvar_t *r_asyncCompute;
float Dvar_GetFloat(const dvar_t *dvar) { return *(const float *)dvar; }
extern const float unk_142EE41C0[4], unk_142EE41F0[4];
const float unk_142EE41C0[4] = {}, unk_142EE41F0[4] = {0, 0, 0, 1};
static const char s_materials3D[7] = {};
const char *unk_1486EFDC0 = s_materials3D, *unk_1486EFE70, *unk_1486F0BA0 = s_materials3D + 2, *unk_1486F0BA8 = s_materials3D + 3,
	*unk_1486F0BB0 = s_materials3D + 4, *unk_1486F0B98 = s_materials3D + 5, *unk_1486F0BB8 = s_materials3D + 6;
static ComputeShaderSetEntry s_computeSets[7];
const ComputeShaderSetEntry *unk_1486F0BD8 = &s_computeSets[0], *unk_1486F0BE0 = &s_computeSets[1], *unk_1486F0BE8 = &s_computeSets[2], *unk_1486F0BF0 = &s_computeSets[3],
	*unk_1486F0C00 = &s_computeSets[4], *unk_1486F0C08 = &s_computeSets[5], *unk_1486F0C10 = &s_computeSets[6];
char unk_15489DFD0[0x4000 * 0x38];

void R_Set3D(char *state) { *(int *)(state + STATE_VIEWPORT_X) = 2; }
void sub_141D5B530(char *, unsigned char) {}
void sub_14156DE70(char *) {}
static char s_effectImages[IMAGE_SIZE], *s_effectImage[2] = {nullptr, s_effectImages};
char *unk_1486C3960 = (char *)s_effectImage, *unk_1486EFAD8 = s_effectImages, *unk_1486EFAE0 = s_effectImages;
char unk_14A4FE0D0[8 * 0xB48], unk_14A4FE1E0[8 * 0xB48], unk_14A4FE758[8 * 0xB48];
static ComputeShaderSetEntry s_passSets[6];
const ComputeShaderSetEntry *unk_1486F0AF8 = &s_passSets[0], *unk_1486F0B28 = &s_passSets[1], *unk_1486F0B38 = &s_passSets[2],
	*unk_1486F0AC8 = &s_passSets[3], *unk_1486F0AD0 = &s_passSets[4], *unk_1486F0AD8 = &s_passSets[5];
const char *unk_1486F0B88;
void sub_141D70190(GfxTileWalk *, const signed char *, const GfxTileQuads *) {}
extern "C" int NvAPI_D3D_GetObjectHandleForResource(void *, void *, void **) { return 0; }
extern "C" int NvAPI_D3D_BeginResourceRendering(void *, void *, unsigned int) { return 0; }
extern "C" int NvAPI_D3D_EndResourceRendering(void *, void *, unsigned int) { return 0; }
static void NothingToRun()
{
	s_bound.shaders[GFXVK_CS] = nullptr;
	s_context->SetShader(GFXVK_CS, nullptr);
}
void R_SetupComputeShaderArgs(char *state)
{
	const char *control = state + STATE_CODE_IMAGE_TARGETS + 0x0B * 12;
	if (s_blurring)
	{
		const GfxResolutionParts *parts = compute::PartsOf(state, *(const u16 *)(control + 2));
		R_SetShaderTexture(state, MTL_COMPUTE_SHADER, 0, &parts->textures[(u8)control[4]]);
		return;
	}
	STEP("R_SetupComputeShaderArgs");
	NothingToRun();
}
void RB_VolumetricLightSetConstants(char *state, const void *, const char *, unsigned short from, unsigned short to) { STEP("4B8B0", from, to); }
static Scene s_lightScene;
void sub_141D50930(char *state, const char *material, unsigned short renderTarget, float s0, float t0, float s1, float t1)
{
	STEP("50930", P(material), renderTarget, (unsigned long long)(s0 * 8 + t0 * 4 + s1 * 2 + t1));
	if (!s_blurring)
		return;
	backend::SetViewport(state, 0, 0, 64, 64);
	SetTint(state, 1, 0.2f, 0.4f, 0.6f);
	sub_141D50790(state, s_lightScene.material.bytes, renderTarget);
}
int RB_DrawCommandBuffer(char *state, char *, const char *, unsigned char recorded, void *, GfxDrawListFunction *draw, void *, int list)
{
	STEP("4D950", recorded, P(draw), (unsigned)list);
	return list % 3;
}
void R_DrawLit(const char *, const char *, char *, int) {}
void R_DrawEmissiveFX(const char *, const char *, char *, int) {}
void R_DrawViewModelTrans(const char *, const char *, char *, int) {}
void sub_141D4D750(char *state, char *, const char *) { STEP("4D750"); }
bool R_GetClearColor(float *color) { return color[0] = color[1] = color[2] = color[3] = 1, s_threeDvars[0] != 0; }
void R_SetGameTime(char *state, unsigned char temporalSuperSampling, float time) { STEP("909A0", temporalSuperSampling, (unsigned long long)time); }
void R_SetSubpixelOffset(char *state, unsigned char temporalSuperSampling) { STEP("90AE0", temporalSuperSampling); }
void RB_DrawDepthPrepassCommandBuffer(char *state, const char *, int when) { STEP("4A1A0", (unsigned)when); }
static void NoteLighting(char *state, char *, const char *) { STEP("5CA10"); }
void RB_SSSBlur(char *state, char *, const char *) { STEP("6C570"); }
static void NoteLightMaps(char *state, const char *) { STEP("6C5B0"); }  // layer_effects.h has the real one
void sub_141D4DCA0(char *state, char *data, const char *view)
{
	STEP("4DCA0");
	RB_PrepareVolumetricLightingData(state, data, view);
}
void sub_141D4D3C0(char *state, char *, const char *) { STEP("4D3C0"); }
void RB_PostFxFromTable(char *state, const char *, int when) { STEP("69720", (unsigned)when); }
void sub_141D4B0A0(char *state, char *) { STEP("4B0A0"); }
void RB_EndSceneRendering(char *state, void *, const char *) { STEP("4A890"); }
void RB_PostFxChain(char *state, const char *) { STEP("66110"); }
void sub_141D4DAB0(char *state, const char *, unsigned short renderTarget) { STEP("4DAB0", renderTarget); }
unsigned short sub_141D6DD20(char *, const char *) { return 3; }
void *const *sub_141D6DDB0(char *, const char *) { return nullptr; }
void RB_FullScreenFilter(char *state, const char *material) { STEP("517A0", P(material)); }
void R_Resolve(char *state, unsigned int width, unsigned int height, const void *image, unsigned char crop, unsigned char convert)
{
	STEP("45560", width, height, P(image), crop, convert);
}

// ---- both ways -----------------------------------------------------------------------------------------------------
static char s_view3D[draw3d::VIEWINFO_SIZE], s_data3D[0xF9760];
template <typename T>
static void Put(char *at, u32 offset, const T &value)
{
	memcpy(at + offset, &value, sizeof(value));
}

static GfxShaderObject *ShaderToTellApart()
{
	static GfxVkShader made[64];
	static u32 count;
	GfxShaderObject *object = (GfxShaderObject *)calloc(1, sizeof(GfxShaderObject));
	object->methods = GfxQueryObject_Create()->methods;
	object->references = 1000;
	object->kind = GFXOBJ_SHADER;
	object->shader = &made[count++];
	return object;
}

// The copy between targets asks Direct3D's views for their textures, and the state test's are Vulkan's; what is gathered in tess needs a
// material: both are noted here
static void NoteCopy(char *state, unsigned short from, unsigned char fromPart, unsigned short to, unsigned char toPart)
{
	STEP("sub_141D457F0", from, fromPart, to, toPart);
}

static void NoteFlush(char *state)
{
	STEP("R_FlushConstantBuffers");
	NothingToRun();
}
static void NoteEndTess(char *state)
{
	STEP("RB_EndTessSurface");
}
template <typename F>
static void Replace(F *function, F *with)  // until UseVulkan
{
	u8 *at = (u8 *)(void *)function;
	memcpy(at, "\xFF\x25\0\0\0\0", 6);
	memcpy(at + 6, &with, 8);
}

static void Make3DTargets(u32 surfaces)
{
	for (u32 i = 0x25; i <= 0x2B; i++)
		MakeTarget(&s_targets[i], surfaces, 64, 1, 1, false);
}

static void Draw3DStateTest()
{
	Make3DTargets(3);
	const int vendor = dx_vendor;
	dx_vendor = 1, dx_nvapiInitialized = true;  // so that the original says which work may overlap
	s_overlap = false;
	s_context->device.SetOverlap(false);
	GfxTextureObject *texture = MakeTexture(VK_FORMAT_R8G8B8A8_UNORM, 4, 1, VK_IMAGE_USAGE_STORAGE_BIT, nullptr);
	for (ComputeShaderSetEntry &set : s_computeSets)
		for (u32 v = 0; v < 2; v++)
			set.variants[v].shader = ShaderToTellApart(), set.variants[v].groupSize[0] = set.variants[v].groupSize[1] = set.variants[v].groupSize[2] = 8;
	for (u32 i = 0; i < 2; i++)
	{
		GfxLightingTextures &t = unk_14A4FE020[i];
		for (void **view : {&t.volumetricProbeCullRW.view, &t.volumetricSpotLightCullRW.view, &t.volumetricOmniLightCullRW.view, &t.lightCull.rwTexture.view, &t.probeCull.rwTexture.view,
			&t.decalCull.rwTexture.view, &unk_14FEB3190[i].rwTexture.view})
			*view = ViewOf(texture, VK_IMAGE_USAGE_STORAGE_BIT);
	}
	for (ComputeShaderSetEntry &set : s_passSets)
		set.variants[0] = s_computeSets[&set - s_passSets].variants[1], set.variants[0].shader = ShaderToTellApart();
	static GfxBuffer buffers[2];
	for (GfxBuffer &b : buffers)
	{
		b.buffer = GfxBufferObject_Create(64, true, nullptr);
		b.view = GfxViewObject_CreateBuffer((GfxBufferObject *)b.buffer, VK_FORMAT_UNDEFINED, 0, 64, false);
	}
	static char lights[0x1200], tiles[0x400], owners[0x400], lists[0x800], input[STATE_INPUT_SIZE];
	Put(lights, 0, (const char *)tiles);
	Put(tiles, 0x374, 33u), Put(tiles, 0x378, 17u);
	for (u32 at : {0x1148u, 0x1178u, 0x1118u, 0x860u, 0x890u, 0x8C0u, 0x830u, 0x8E8u, 0x910u, 0x938u})
		Put(lights, at, buffers[at >> 4 & 1]);
	Put(owners, 0x68, (const char *)owners + 0x100), Put(owners, 0x20, (const char *)owners + 0x200);
	Put(owners, 0x100, 5u), Put(unk_15489DFD0, 5 * 0x38 + 0x20, 3);
	Put(owners, 0x160, buffers[1]), Put(owners, 0x200 + IMAGE_TEXTURE, ViewOf(texture));
	static draw3d::GfxVolumetricLights volumetric;
	volumetric.count = 2;
	volumetric.buffer.buffer = GfxBufferObject_Create(1024, true, nullptr);
	volumetric.data = lists;

	// the exposure, and a kept shadow map
	static void *exposure[2] = {ViewOf(texture, VK_IMAGE_USAGE_STORAGE_BIT), ViewOf(texture, VK_IMAGE_USAGE_STORAGE_BIT)};
	static char *shared = unk_14A503FA0;
	memcpy(shared, lights, 0x10F0);
	for (u32 i = 0; i < 3; i++)
		Put(shared, 0x10F0 + i * 8, &exposure[0]);
	Put(shared, 0x1108, &exposure[0]), Put(shared, 0x10E8, &exposure[0]);
	Put(tiles, 0, 33u), Put(tiles, 4, 5u), Put(tiles, 0x394, 64u);
	static char settings[0x1D80];
	Put(settings, 0x1D44, 1.5f), Put(settings, 0x1D60, (u8)1);
	static GfxShadowCache cache;
	static u32 tileData[64];
	cache.constants = buffers[0];
	for (GfxShadowTileList *list : {&cache.parts[0].cleared, &cache.parts[0].copied[0], &cache.parts[0].copied[1]})
		list->data = tileData, list->buffer = *(list == &cache.parts[0].cleared ? &buffers[0] : &buffers[1]), list->count = 16;

	static char images[2][IMAGE_SIZE];
	char *view = s_view3D, *data = s_data3D;
	const u16 names[8] = {1, 2, 3, 4, 7, 2, 6, 1};
	const u32 at[8] = {draw3d::VI_SCENE_TARGET, draw3d::VI_DEPTH_TARGET, draw3d::VI_DEPTH_AFTER_OIT_TARGET, draw3d::VI_OIT_TARGET, draw3d::VI_TARGET_DD4,
		draw3d::VI_SCENE_COPY_TARGET, draw3d::VI_OIT_DEPTH_TARGET, draw3d::VI_SCENE_COPY2_TARGET};
	for (u32 i = 0; i < 8; i++)
		Put(view, at[i], names[i]);
	Put(view, postfx::VIEW_EXPOSURE, (const char *)settings), Put(view, postfx::VIEW_HISTOGRAM_TARGET, (u16)0x27), Put(view, sunshadow::VIEW_SHADOW_CACHE, &cache);
	Put(view, sunshadow::VIEW_SHADOW_TARGET, (u16)4), Put(view, postfx::VIEW_SCENE_TARGET, (u16)2), Put(view, postfx::VIEW_SCENE_TARGET_KIND, 2);
	Put(view, draw3d::VI_LIGHTS, (const char *)shared), Put(view, draw3d::VI_SHADOW_IMAGE_OWNER, (const char *)owners);
	Put(view, draw3d::VI_SCENE_IMAGE_OWNER, (const char *)owners), Put(view, draw3d::VI_DRAW_LISTS, (const char *)lists);
	Put(view, draw3d::VI_INPUT, (const void *)input), Put(view, draw3d::VI_FOG_DISTANCE, 5.0f);
	Put(view, draw3d::VI_VOLUMETRIC_LIGHTS, &volumetric), Put(view, draw3d::VI_FILTER_VARIANT, (u8)1);
	const int rect[4] = {3, 2, 20, 24};
	Put(view, draw3d::VI_RECT, rect);
	static GfxBuffer uploads;
	uploads.buffer = GfxBufferObject_Create(0x1000, true, nullptr);
	for (u32 offset : {0xF9548u, 0xF9530u, 0xF9568u, 0xF9580u, 0x96380u, 0xF9618u, 0xF9598u, 0xF95A8u})
		Put(data, offset, &uploads);
	static char zeros[0x1000];
	for (u32 offset : {0xF9540u, 0xF9528u, 0xF9560u, 0xF9578u, 0x96378u, 0xF9610u, 0xF9590u, 0xF95A0u})
		Put(data, offset, (const void *)zeros);

	for (u32 run = 0; run < 48; run++)
	{
		const bool toImage = run & 1;
		Put(view, draw3d::VI_TO_IMAGE, (u8)toImage), Put(view, draw3d::VI_HAS_OIT, (u8)(run >> 1 & 1)), Put(view, draw3d::VI_TRANSPARENT_FIRST, (u8)(run >> 2 & 1));
		Put(view, draw3d::VI_COPY_COLOR, (u8)(run >> 3 & 1)), Put(view, draw3d::VI_COPY_TWICE, (u8)(run % 3 == 0));
		Put(lists, 0x1C8, 1);
		*(int *)(tess + TESS_INDEX_COUNT) = run & 4 ? 6 : 0;
		s_threeDvars[0] = run % 5 & 1, s_threeDvars[1] = run % 7 & 1, s_shadowed = run % 11 == 10 ? 1 : run & 2;
		cache.parts[0].copiedCount = (int)(run % 3), cache.parts[0].cleared.count = run % 4 * 16;
		volumetric.kinds = run % 16 | (run & 2 ? 6 : 0);
		if (toImage)
			for (u32 i = 0; i < 2; i++)
			{
				memcpy(images[i], unk_150013CC0 + (i + 1) * IMAGE_SIZE, IMAGE_SIZE);
				Put(view, i ? draw3d::VI_IMAGE_COPY : draw3d::VI_IMAGE, (const void *)images[i]);
			}
		const auto Run = [&](const char *what, auto call) {
			s_stepCount[0] = s_stepCount[1] = 0;
			const int fails = s_failures;
			static char kept[2][draw3d::VIEWINFO_SIZE], before[draw3d::VIEWINFO_SIZE];
			memcpy(before, view, sizeof(before));
			int side = 0;
			Both(what, [&](char *state) {
				memcpy(view, before, sizeof(before));
				*(u32 *)(state + STATE_TARGET_SURFACE) = run % 2;
				Replace(::sub_141D457F0, NoteCopy);
				Replace(::RB_EndTessSurface, NoteEndTess);
				Replace(::RB_DeferredLighting, NoteLighting);
				Replace(::FxComputeRender_DispatchLmapGen, NoteLightMaps);
				call(state);
				memcpy(kept[side++], view, sizeof(before));
				return 0;
			});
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
		if (!Run("RB_RenderVolumetricLights", [&](char *state) { RB_RenderVolumetricLights(state, data, view, run % 3); }) ||
			!Run("RB_RenderDownsampledDepthForVolumetricsAfterOIT", [&](char *state) { RB_RenderDownsampledDepthForVolumetricsAfterOIT(state, data, view); }) ||
			!Run("RB_PrepareVolumetricLightingData", [&](char *state) { RB_PrepareVolumetricLightingData(state, data, view); }) ||
			!Run("RB_ApplyVolumetricLights", [&](char *state) { RB_ApplyVolumetricLights(state, data, view); }) ||
			!Run("RB_SetForwardLightingConstants", [&](char *state) { RB_SetForwardLightingConstants(state, view); STEP("after"); }) ||
			!Run("RB_GpuCullLights", [&](char *state) { RB_GpuCullLights(state, view); STEP("after"); }) ||
			!Run("sub_141D62430", [&](char *state) { sub_141D62430(state, view); STEP("after"); }) ||
			!Run("RB_SunShadowCacheUpdate", [&](char *state) { Replace(::R_FlushConstantBuffers, NoteFlush); RB_SunShadowCacheUpdate(state, data, nullptr, view, 0); STEP("after"); }) ||
			!Run("RB_StandardDrawCommands", [&](char *state) { RB_StandardDrawCommands(state, data, view); }))
			return;
		CHECK(toImage || s_stepCount[0] >= 28, "a scene of %u steps", s_stepCount[0]);
	}
	dx_vendor = vendor, dx_nvapiInitialized = false;
}

// ---- the blur, read back -------------------------------------------------------------------------------------------
static void BlurTest(GfxContext *context)
{
	s_scene = "volumetric lights, blurred";
	s_blurring = true;
	char *state = gfxCmdBufSourceState;
	Make3DTargets(1);
	const u32 white = ~0u;
	const D3D11_SUBRESOURCE_DATA init = {&white, 4, 0};
	static char image[IMAGE_SIZE];
	*(void **)(image + IMAGE_TEXTURE) = sub_141DA5840(1, 1, 1, 1, 0, 0x1C, &init);
	MakeScene(&s_lightScene, "layer_vs", "layer_ps", image, 0, 0);
	static const float nothing[4] = {};
	*(void **)s_lightScene.constants = GfxBufferObject_Create(16, false, nothing);
	unsigned int length;
	char *code = ReadShader("layer_blur_cs", &length);
	GfxShaderObject *shader = GfxShaderObject_Get(GFXVK_CS, code, length);
	CHECK(shader, "layer_blur_cs: %s", gfxVk.error);
	for (u32 i = 0; i < 3; i++)
		s_computeSets[i].variants[0].shader = shader, s_computeSets[i].variants[0].groupSize[0] = s_computeSets[i].variants[0].groupSize[1] = 8,
			s_computeSets[i].variants[0].groupSize[2] = 1;
	static draw3d::GfxVolumetricLights lights;
	lights.count = 1, lights.kinds = draw3d::LIGHTS_VOLUMETRIC_SPOT;
	memset(s_view3D, 0, sizeof(s_view3D));
	for (u32 at : {draw3d::VI_SCENE_TARGET, draw3d::VI_DEPTH_TARGET, draw3d::VI_DEPTH_AFTER_OIT_TARGET, draw3d::VI_OIT_DEPTH_TARGET})
		Put(s_view3D, at, (u16)1);
	Put(s_view3D, draw3d::VI_VOLUMETRIC_LIGHTS, &lights), Put(s_view3D, draw3d::VI_HAS_OIT, (u8)1), Put(s_view3D, draw3d::VI_INPUT, (void *)unk_1484B11A0);
	static char owner[0x400];
	Put(owner, 0x68, (const char *)owner + 0x100), Put(owner, 0x20, (const char *)owner + 0x200), Put(unk_15489DFD0, 0x20, 3);
	Put(s_view3D, draw3d::VI_LIGHTS, (const char *)unk_14A503FA0), Put(s_view3D, draw3d::VI_SHADOW_IMAGE_OWNER, (const char *)owner);
	Put(s_view3D, draw3d::VI_SCENE_IMAGE_OWNER, (const char *)owner);
	s_shadowed = 0, s_dvar = 1;
	*(u32 *)(state + STATE_TARGET_SURFACE) = 0;
	sub_141DF1770(state, s_frontend, unk_1484B11A0);
	context->device.dispatchCount = 0;
	RB_ApplyVolumetricLights(state, s_frontend, s_view3D);
	CHECK(context->device.dispatchCount == 3, "%u passes", (u32)context->device.dispatchCount);
	CHECK(!context->readWriteViews[GFXVK_CS][0], "the last target is still bound");
	// each pass moves the colours along: 1, .2, .4 to .4, 1, .2
	ReadTarget(context, 0x28, 0);
	for (u32 at : {0u, 31u, 63u})
		Pixel(64, at, 63 - at, 102, 255, 51, 153, "blurred twice");
	ReadTarget(context, 0x29, 0);
	Pixel(64, 31, 0, 51, 102, 255, 153, "blurred once");
	// a list of tiles: one group for each, so 8 of them are the first 8 rows
	s_scene = "a list of tiles";
	static u32 tileData[8];
	static GfxShadowTileList tiles;
	tiles.data = tileData, tiles.count = 8;
	GfxBufferObject *tileBuffer = GfxBufferObject_Create(64, true, nullptr);
	tiles.buffer.buffer = tileBuffer, tiles.buffer.view = GfxViewObject_CreateBuffer(tileBuffer, VK_FORMAT_UNDEFINED, 0, 64, false);
	const auto &from = compute::PartsOf(state, 0x29)->textures[RT_COLOR0];
	R_SetShaderTexture(state, MTL_COMPUTE_SHADER, 0, &from);
	const float nowhere[4] = {};
	context->device.ClearColor(&((GfxTargetObject *)s_targets[0x28].resolutions[0].colorViews[0])->target, nowhere);
	context->SetReadWriteView(GFXVK_CS, 0, (GfxViewObject *)compute::PartsOf(state, 0x28)->rwTextures[RT_COLOR0], ~0u);
	context->SetShader(GFXVK_CS, shader);
	sub_141D6FB00(state, &tiles, 1);
	context->SetReadWriteView(GFXVK_CS, 0, nullptr, ~0u);
	ReadTarget(context, 0x28, 0);
	Pixel(64, 0, 0, 102, 255, 51, 153, "the first tile");
	Pixel(64, 63, 7, 102, 255, 51, 153, "the last tile");
	Pixel(64, 0, 8, 0, 0, 0, 0, "past the tiles");
	s_blurring = false;
	s_dvar = 0;
	*(const char **)(state + STATE_MATERIAL) = nullptr;
}
