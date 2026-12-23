// Deferred lighting and colour grading in test_layer.cpp: called both ways, every step compared with what is bound at it (`state`); then run on
// Vulkan with shaders that say where they ran, and read back (`draw`).
#pragma once

#include "layer_compute.h"

#include "gfx_d3d/rb_lighting_bodies.h"
#include "gfx_d3d/rb_postfx_bodies.h"

// ---- the rest of the engine ----------------------------------------------------------------------------------------
static int s_occlusion, s_motion, s_probeBlends, s_lut, s_lutAlt;
const dvar_t *unk_1486BF5A0 = (const dvar_t *)&s_occlusion, *unk_1486BF848 = (const dvar_t *)&s_motion, *r_debugShowProbeBlends = (const dvar_t *)&s_probeBlends,
	*vc_LUT = (const dvar_t *)&s_lut, *r_bloomUseLutALT = (const dvar_t *)&s_lutAlt;
static ComputeShaderSetEntry s_lightSets[12], s_tileSets[3][64];
const ComputeShaderSetEntry *unk_1486F0448 = &s_lightSets[0], *unk_1486F0458 = &s_lightSets[1], *unk_1486F0460 = &s_lightSets[2], *unk_1486F0C50 = &s_lightSets[3],
	*unk_1486F0468 = &s_lightSets[4], *unk_1486F0478 = &s_lightSets[5], *unk_1486F0488 = &s_lightSets[6], *unk_1486F0490 = &s_lightSets[7],
	*unk_1486F04A8 = &s_lightSets[8], *unk_1486F04B0 = &s_lightSets[9], *unk_1486F0AE8 = &s_lightSets[10], *unk_1486F0AF0 = &s_lightSets[11];
const ComputeShaderSetEntry *unk_1486F04C8[3][64];
void *unk_15465FD88;
static char s_lutImages[2][IMAGE_SIZE], s_lutMaterials[2][0x300], s_world[0x1BB0];
char *unk_1486EFDA0 = s_world;
const char *unk_1486F0260 = s_lutMaterials[0];
void colorTempMatrix(float *matrix, float temperature) { memset(matrix, 0, 64), matrix[0] = temperature; }
void jqFlush(unsigned long long *, unsigned long long) { CHECK(false, "nothing is recorded in these tests"); }
void RB_SpotShadowMaps_Static(char *state, char *, const char *) { STEP("6D1C0"); }
void sub_141D5C6B0(char *state, char *, const char *) { STEP("5C6B0"); }
void RB_SSAO(char *state, char *, const char *) { STEP("6DE80"); }
void sub_141D4A810(char *state, int mode) { STEP("4A810", (unsigned)mode); }
void R_DrawGBuffer(const char *, const char *, char *, int) {}
void R_DrawViewmodelShadowMaps(char *, char *state) { STEP("6DB00"); }
void R_DrawSunShadowMap(char *, unsigned int index, char *state) { STEP("90EE0", index); }
void R_DrawSpotShadowMap(char *, unsigned int index, char *state) { STEP("6CF10", index); }
void R_DrawFxShadowMap(char *, unsigned int index, char *state) { STEP("4B7A0", index); }

static GfxBuffer LightBuffer(u32 size)
{
	GfxBuffer made = {};
	made.buffer = GfxBufferObject_Create(size, false, nullptr);
	made.view = GfxViewObject_CreateBuffer((GfxBufferObject *)made.buffer, VK_FORMAT_UNDEFINED, 0, size, false);
	made.rwView = GfxViewObject_CreateBuffer((GfxBufferObject *)made.buffer, VK_FORMAT_UNDEFINED, 0, size, false);
	return made;
}

static GfxBuffer s_permuteBuffers[4];
static GfxShadowCache s_noCache;
static u32 s_spots[2][4] = {{}, {0, 0, 0xFFFF0000u}};
// What lighting reads of a view and the frame, on top of the other tests' (layer_draw3d.h)
static void MakeLitView(char *view, char *data, u16 scene, u16 depth, u16 gbuffer, u16 normal)
{
	for (u32 i = 0; i < 4; i++)
	{
		if (!s_permuteBuffers[i].buffer)
			s_permuteBuffers[i] = LightBuffer(0x400);
		Put(data, lighting::DATA_PERMUTE_EXTENTS + i * 8, &s_permuteBuffers[i]);
	}
	Put(view, draw3d::VI_SCENE_TARGET, scene), Put(view, draw3d::VI_DEPTH_TARGET, depth), Put(view, draw3d::VI_TARGET_DD4, gbuffer);
	Put(view, lighting::VI_RESOLVED_NORMAL_TARGET, normal), Put(view, lighting::VI_TARGET_E2E, normal), Put(view, lighting::VI_FX_SHADOW_TARGET, (u16)2);
	Put(view, lighting::VI_TARGETS_E58, scene), Put(view, lighting::VI_TARGETS_E58 + 2, normal);
	if (!s_noCache.constants.buffer)
		s_noCache.constants.buffer = GfxBufferObject_Create(256, true, nullptr);
	static u32 constants[64];
	s_noCache.unknown00 = constants;
	Put(view, lighting::VI_SUN_SHADOW_CACHE, &s_noCache);
	Put(view, lighting::VI_SPOT_SHADOWS, &s_spots[0]), Put(view, lighting::VI_SPOT_SHADOWS + 8, &s_spots[1]);
}

// ---- both ways -----------------------------------------------------------------------------------------------------
template <typename Call>
static bool SameSteps(const char *what, u32 run, Call call)
{
	s_stepCount[0] = s_stepCount[1] = 0;
	const int fails = s_failures;
	Both(what, [&](char *state) {
		*(u32 *)(state + STATE_TARGET_SURFACE) = run % 2;
		Replace(::sub_141D457F0, NoteCopy);
		Replace(::R_FlushConstantBuffers, NoteFlush);
		Replace(::sub_141DED7F0, +[](char *state, unsigned int x, unsigned int y, unsigned int z) { STEP("sub_141DED7F0", x, y, z); NothingToRun(); });
		Replace(::RB_SunShadowCacheUpdate, +[](char *state, char *, void *, const char *, int part) { STEP("6FBA0", (unsigned)part); });
		call(state);
		STEP("after");
		return 0;
	});
	CHECK(s_stepCount[0] == s_stepCount[1], "%s, run %u: %u steps, the original %u", what, run, s_stepCount[1], s_stepCount[0]);
	for (u32 i = 0; i < s_stepCount[0] && i < s_stepCount[1]; i++)
		if (s_steps[0][i] != s_steps[1][i] || strcmp(s_stepNames[0][i], s_stepNames[1][i]))
		{
			CHECK(false, "%s, run %u: step %u (%s) differs from the original's (%s)", what, run, i, s_stepNames[1][i], s_stepNames[0][i]);
			break;
		}
	return s_failures == fails;
}

static void MakeLightShaders()
{
	static GfxVkShader made[12 + 192];
	static GfxShaderObject objects[12 + 192];
	for (u32 i = 0; i < 12 + 192; i++)
	{
		objects[i].methods = GfxQueryObject_Create()->methods;
		objects[i].references = 1000;
		objects[i].kind = GFXOBJ_SHADER;
		objects[i].shader = &made[i];
		ComputeShaderSetEntry &set = i < 12 ? s_lightSets[i] : s_tileSets[(i - 12) / 64][(i - 12) % 64];
		if (i >= 12)
			unk_1486F04C8[(i - 12) / 64][(i - 12) % 64] = &set;
		for (u32 v = 0; v < 2; v++)
			set.variants[v].shader = &objects[i], set.variants[v].groupSize[0] = set.variants[v].groupSize[1] = set.variants[v].groupSize[2] = 8;
	}
}

static void LightingStateTest()
{
	const int vendor = dx_vendor;
	dx_vendor = 1, dx_nvapiInitialized = true;
	MakeLightShaders();
	MakeTarget(&s_targets[0x10], 3, 64, 3, 1, true);
	MakeTarget(&s_targets[0x1F], 3, 64, 1, 1, false);
	char *view = s_view3D, *data = s_data3D;
	MakeLitView(view, data, 1, 2, 0x10, 0x28);
	GfxTextureObject *texture = MakeTexture(VK_FORMAT_R8G8B8A8_UNORM, 4, 1, VK_IMAGE_USAGE_STORAGE_BIT, nullptr);
	unk_15465FD88 = ViewOf(texture, VK_IMAGE_USAGE_STORAGE_BIT);
	unk_14FE33198 = ViewOf(texture, VK_IMAGE_USAGE_STORAGE_BIT);
	for (u32 i = 0; i < 2; i++)
	{
		unk_14A4FE020[i].tileClassBuffer = LightBuffer(64);
		for (auto &level : unk_14A4FE020[i].uberResolveRW)
			for (GfxRWTexture &rw : level)
				rw.view = ViewOf(texture, VK_IMAGE_USAGE_STORAGE_BIT);
		Put(s_lutImages[i], IMAGE_HEIGHT, (u16)256);
		static const char *tables[2][1] = {{s_lutImages[0]}, {s_lutImages[1]}};
		Put(s_lutMaterials[i], postfx::MATERIAL_TEXTURE_TABLE, (const void *)tables[i]);
	}
	static char settings[0x1D80];
	for (u32 i = 0; i < sizeof(settings) / 4; i++)
		Put(settings, i * 4, (float)(i % 97) / 64);
	Put(view, postfx::VIEW_EXPOSURE, (const char *)settings);
	for (u32 run = 0; run < 48; run++)
	{
		Put(view, lighting::VI_SUN_SHADOW_SOURCE, (int)(run % 4)), Put(view, lighting::VI_FX_SHADOWS_MODE, (int)(run % 3)), Put(view, draw3d::VI_TO_IMAGE, (u8)(run % 5 == 4));
		Put(view, lighting::VI_PERMUTE_TILES, (u8)(run >> 1 & 1)), Put(view, lighting::VI_3A0, (u8)(run % 7 == 6)), Put(view, lighting::VI_SPOT_SHADOW_COUNT, run % 3);
		Put(s_frontend, lighting::DATA_FRAME, run), Put(settings, lighting::POSTFX_MOTION_VECTORS, (u8)(run >> 2 & 1));
		s_occlusion = (int)(run % 7), s_motion = run >> 3 & 1, s_probeBlends = run % 11 == 10, s_threeDvars[1] = run >> 4 & 1;
		s_lut = (int)(run % 13) - 6, s_lutAlt = run & 1;
		Put(s_world, postfx::WORLD_LUT_MATERIAL, (const char *)nullptr), Put(s_world, postfx::WORLD_LUT_MATERIAL_ALT, run & 2 ? (const char *)s_lutMaterials[1] : nullptr);
		if (!SameSteps("RB_SetTexturesForDeferred", run, [&](char *state) { RB_SetTexturesForDeferred(state, view, 0x10); }) ||
			!SameSteps("sub_141D5BF40", run, [&](char *state) { sub_141D5BF40(state, data, view, 0x10); }) ||
			!SameSteps("RB_CreateVisionLutCS", run, [&](char *state) { RB_CreateVisionLutCS(state, view); }) ||
			!SameSteps("RB_DeferredLighting", run, [&](char *state) { RB_DeferredLighting(state, data, view); }))
			break;
		CHECK(s_stepCount[0] >= 20, "lighting of %u steps", s_stepCount[0]);
	}
	s_probeBlends = s_motion = s_occlusion = 0;
	dx_vendor = vendor, dx_nvapiInitialized = false;
}

// ---- run, and read back ----------------------------------------------------------------------------------------------
static void ReadImage(GfxContext *context, GfxVkImage *image)
{
	context->device.CopyImageToBuffer(image, &s_readback);
	context->EndFrame();
	vk.DeviceWaitIdle(gfxVk.device);
	memcpy(s_pixels, s_readback.allocation.mapped, (size_t)image->extent.width * image->extent.height * image->extent.depth * 4);
	context->BeginFrame();
}

static void ClearViewTest(GfxContext *context)
{
	s_scene = "read-write views cleared";
	const u32 five[4] = {5, 6, 7, 8}, zeros[4] = {};
	// a layer of an image of integers, and not the other
	GfxTextureObject *numbers = MakeTexture(VK_FORMAT_R32_UINT, 8, 2, VK_IMAGE_USAGE_STORAGE_BIT, nullptr);
	GfxViewObject *layer = GfxViewObject_CreateImage(numbers, VK_FORMAT_R32_UINT, VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 1, 1, VK_IMAGE_USAGE_STORAGE_BIT);
	CHECK(context->ClearReadWriteView(layer, five), "integers: %s", gfxVk.error);
	context->device.EndPass();
	GfxVkImage_Transition(context->device.Commands(), &numbers->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	VkBufferImageCopy copy = {};
	copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 2};
	copy.imageExtent = numbers->image.extent;
	vk.CmdCopyImageToBuffer(context->device.Commands(), numbers->image.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s_readback.buffer, 1, &copy);
	context->EndFrame();
	vk.DeviceWaitIdle(gfxVk.device);
	const u32 *read = (const u32 *)s_readback.allocation.mapped;
	CHECK(!read[0] && !read[63] && read[64] == 5 && read[127] == 5, "layers of %u %u and %u %u, expected 0 and 5", read[0], read[63], read[64], read[127]);
	context->BeginFrame();
	// part of a buffer
	GfxBufferObject *buffer = GfxBufferObject_Create(64, false, nullptr);
	GfxViewObject *whole = GfxViewObject_CreateBuffer(buffer, VK_FORMAT_UNDEFINED, 0, 64, false), *part = GfxViewObject_CreateBuffer(buffer, VK_FORMAT_UNDEFINED, 16, 32, false);
	CHECK(context->ClearReadWriteView(whole, zeros) && context->ClearReadWriteView(part, five), "a buffer: %s", gfxVk.error);
	context->device.EndPass();
	const VkBufferCopy bytes = {0, 0, 64};
	vk.CmdCopyBuffer(context->device.Commands(), GfxBufferObject_Use(buffer)->buffer, s_readback.buffer, 1, &bytes);
	context->EndFrame();
	vk.DeviceWaitIdle(gfxVk.device);
	CHECK(!read[3] && read[4] == 5 && read[11] == 5 && !read[12], "words of %u %u %u %u, expected 0 5 5 0", read[3], read[4], read[11], read[12]);
	context->BeginFrame();
	// what would come out wrong isn't done
	GfxViewObject *colors = (GfxViewObject *)s_targets[0x29].resolutions[0].rwTextures[RT_COLOR0];
	CHECK(!context->ClearReadWriteView(colors, five) && !context->ClearReadWriteView(nullptr, zeros), "an image of colours was cleared to integers");
}

static void VulkanBarriers(char *state, void *arguments)
{
	gfxvk::VulkanCompute::BeginOverlap(state);
	gfxvk::VulkanCompute::DispatchIndirect(state, arguments, 36);
	gfxvk::VulkanCompute::DispatchIndirect(state, arguments, 60);
	gfxvk::VulkanCompute::EndOverlap(state);
}

static void LightingTest(GfxContext *context)
{
	ClearViewTest(context);
	s_blurring = true;
	char *state = gfxCmdBufSourceState;
	unsigned int length;
	GfxShaderObject *shaders[4];
	static const char *const names[4] = {"layer_blur_cs", "layer_tile_cs", "layer_args_cs", "layer_lut_cs"};
	for (u32 i = 0; i < 4; i++)
	{
		char *code = ReadShader(names[i], &length);
		shaders[i] = GfxShaderObject_Get(GFXVK_CS, code, length);
		CHECK(shaders[i], "%s: %s", names[i], gfxVk.error);
	}
	const auto Set = [&](ComputeShaderSetEntry *set, u32 which, u32 x, u32 y, u32 z) {
		set->variants[0].shader = shaders[which];
		set->variants[0].groupSize[0] = x, set->variants[0].groupSize[1] = y, set->variants[0].groupSize[2] = z;
	};
	for (u32 i = 0; i < 10; i++)
		i < 4 ? Set(&s_lightSets[i], 0, 8, 8, 1) : Set(&s_lightSets[i], 2, 1, 1, 1);
	for (u32 i = 0; i < 192; i++)
	{
		Set(&s_tileSets[i / 64][i % 64], i % 64 == 5 ? 0 : i % 64 == 3 ? 1 : 2, 8, 8, 1);
		unk_1486F04C8[i / 64][i % 64] = &s_tileSets[i / 64][i % 64];
	}
	MakeTarget(&s_targets[0x10], 1, 64, 3, 1, true);
	MakeTarget(&s_targets[0x1F], 1, 64, 1, 1, false);
	char *view = s_view3D, *data = s_data3D, *lights = unk_14A503FA0;
	static char lightData[0x400], settings[0x1D80];
	Put(lights, 0, (const char *)lightData), Put(lights, 0x10E8, (const char *)lightData + 0x100);
	MakeLitView(view, data, 1, 5, 0x10, 0x28);
	Put(view, lighting::VI_POSTFX_INFO, (const char *)settings), Put(view, lighting::VI_SUN_SHADOW_SOURCE, 1), Put(view, draw3d::VI_FILTER_VARIANT, (u8)0);
	unk_15465FD88 = s_targets[0x29].resolutions[0].rwTextures[RT_COLOR0];
	const float color[4] = {1, 0.2f, 0.4f, 0.6f}, black[4] = {0, 0, 0, 1};
	const auto Clear = [&](u32 target, const float *value) { context->device.ClearColor(&((GfxTargetObject *)s_targets[target].resolutions[0].colorViews[0])->target, value); };
	sub_141DF1770(state, s_frontend, unk_1484B11A0);
	STATE_FIELD(state, STATE_FRONTEND) = s_frontend;
	for (u32 tiles = 0; tiles < 2; tiles++)
	{
		s_scene = tiles ? "lighting by tiles" : "lighting";
		Clear(0x10, color), Clear(0x29, color), Clear(1, black);
		const u32 zeros[4] = {};
		CHECK(context->ClearReadWriteView((GfxViewObject *)s_permuteBuffers[3].rwView, zeros), "%s", gfxVk.error);
		Put(view, lighting::VI_PERMUTE_TILES, (u8)tiles);
		*(u32 *)(state + STATE_TARGET_SURFACE) = 0;
		STATE_FIELD(state, STATE_COMPUTE_SHADER) = nullptr;
		char *control = state + STATE_CODE_IMAGE_TARGETS + 0x0B * 12;  // what the shaders read (R_SetupComputeShaderArgs)
		*(u16 *)(control + 2) = 0x10, control[4] = RT_COLOR0;
		context->device.dispatchCount = 0;
		RB_DeferredLighting(state, data, view);
		CHECK(context->device.dispatchCount == (tiles ? 2 + 3 + 64 : 1), "%u passes", (u32)context->device.dispatchCount);
		CHECK(!context->readWriteViews[GFXVK_CS][0] && !context->views[GFXVK_CS][0x18], "something is still bound");
		CHECK(!context->device.overlap, "still overlapping");
		ReadTarget(context, 1, 0);
		if (!tiles)
		{
			for (u32 at : {0u, 31u, 63u})
				Pixel(64, at, 63 - at, 51, 102, 255, 153, "lit");
			ReadTarget(context, 0x29, 0);
			Pixel(64, 0, 0, 0, 0, 0, 0, "cleared for the scene");
			Pixel(64, 63, 63, 0, 0, 0, 0, "cleared for the scene");
			continue;
		}
		// the sixth kind of tile: two groups; the fourth: one, 32 pixels along and down; the others: none
		Pixel(64, 0, 0, 51, 102, 255, 153, "the sixth kind's first tile");
		Pixel(64, 15, 7, 51, 102, 255, 153, "the sixth kind's second tile");
		Pixel(64, 16, 0, 0, 0, 0, 255, "past them");
		Pixel(64, 0, 8, 0, 0, 0, 255, "below them");
		Pixel(64, 32, 32, 0, 255, 0, 255, "the fourth kind's tile");
		Pixel(64, 39, 39, 0, 255, 0, 255, "the fourth kind's tile");
		Pixel(64, 40, 39, 0, 0, 0, 255, "past it");
	}

	// The counts are waited for before they are read, though what is lit may overlap; and nothing between two lists of tiles
	s_scene = "counts of groups";
	context->SetReadWriteView(GFXVK_CS, 5, (GfxViewObject *)s_permuteBuffers[3].rwView, ~0u);
	context->SetShader(GFXVK_CS, shaders[2]);
	context->Dispatch(1, 1, 1);
	context->SetReadWriteView(GFXVK_CS, 5, nullptr, ~0u);
	s_memoryBarriers = 0;
	VulkanBarriers(state, s_permuteBuffers[3].buffer);
	CHECK(s_memoryBarriers == 1, "%u barriers", s_memoryBarriers);
	// a clear in the middle of drawing
	RB_SetRenderTarget(state, 0x28);
	sub_141D50930(state, nullptr, 0x28, 0, 0, 1, 1);
	if (*(const int *)(tess + TESS_INDEX_COUNT))
		RB_EndTessSurface(state);
	CHECK(context->device.rendering, "nothing is being drawn");
	const u32 nothing[4] = {};
	CHECK(context->ClearReadWriteView((GfxViewObject *)unk_15465FD88, nothing) && !context->device.rendering, "cleared while drawing");
	RB_SetRenderTarget(state, 0);

	s_scene = "the colour table";
	GfxVkImageParms parms = {};
	parms.format = VK_FORMAT_R8G8B8A8_UNORM;
	parms.width = parms.height = parms.depth = 32;
	parms.mipLevels = parms.arrayLayers = 1;
	parms.samples = VK_SAMPLE_COUNT_1_BIT;
	parms.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	parms.volume = true;
	GfxTextureObject *table = GfxTextureObject_Create(&parms, nullptr);
	CHECK(table, "the table: %s", gfxVk.error);
	unk_14FE33198 = GfxViewObject_CreateImage(table, parms.format, VK_IMAGE_VIEW_TYPE_3D, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1, VK_IMAGE_USAGE_STORAGE_BIT);
	Set(&s_lightSets[10], 3, 8, 8, 8);
	static const char *images[1] = {s_lutImages[0]};
	Put(s_lutImages[0], IMAGE_HEIGHT, (u16)32), Put(s_lutMaterials[0], postfx::MATERIAL_TEXTURE_TABLE, (const void *)images);
	context->device.dispatchCount = 0;
	RB_CreateVisionLutCS(state, view);
	CHECK(context->device.dispatchCount == 1, "%u passes", (u32)context->device.dispatchCount);
	ReadImage(context, &table->image);
	// each texel its own place, as a colour
	Pixel(32, 0, 0, 0, 0, 0, 255, "the first");
	Pixel(32, 31, 31, 255, 255, 0, 255, "the first layer's last");
	Pixel(32, 0, 31 * 32, 0, 0, 255, 255, "the last layer's first");
	Pixel(32, 31, 31 * 32 + 31, 255, 255, 255, 255, "the last");
	s_blurring = false;
	unk_15465FD88 = nullptr;
	*(const char **)(state + STATE_MATERIAL) = nullptr;
}
