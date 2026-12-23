// The lens flares' visibility queries in test_layer.cpp: called both ways and compared (`state`), then drawn on Vulkan (`draw`).
#pragma once

#include "effectscore/fx_lens_flares_manager.h"

alignas(8) char g_totalAlphaBuffer[0x18], g_pixelCountBuffer[0x18];
static ComputeShaderSetEntry s_flareClear;
char *unk_1486EFEF0 = (char *)&s_flareClear;

alignas(8) static char s_flares[0xA100], s_flareView[0xB2700];
static void PrepareFlares(const char *material, const GfxMeshData *mesh, u32 count, u32 which)
{
	if (!*(void **)(g_totalAlphaBuffer + 8))
		for (char *buffer : {g_totalAlphaBuffer, g_pixelCountBuffer})
		{
			GfxBufferObject *object = GfxBufferObject_Create(256, false, nullptr);
			Put(buffer, 8, GfxViewObject_CreateBuffer(object, VK_FORMAT_UNDEFINED, 0, 256, false));
		}
	Put(s_flares, LENS_FLARES_QUERY_MATERIAL, material);
	Put(s_flares, LENS_FLARES_QUERY_MESH, *mesh);
	Put(s_flareView, VIEW_LENS_FLARE_SOURCE_COUNT, count);
	Put(s_flareView, VIEW_LENS_FLARE_CONSTANT, 0.5f);
	Put(s_flareView, VIEW_VOLUMETRIC_LIGHTS_ALPHA, (u16)3), Put(s_flareView, VIEW_MAIN_SCENE_DEPTH_BEFORE_OIT, (u16)2);
	for (u32 i = 0; i < count; i++)
	{
		char *source = s_flareView + VIEW_LENS_FLARE_SOURCES + i * VIEW_LENS_FLARE_SOURCE_SIZE;
		Put(source, 0, i + 7), Put(source, 4, i * 2), Put(source, 8, i * 2 + 1);
		source[0xC] = (char)(which >> i * 2 & 1), source[0xD] = (char)(which >> (i * 2 + 1) & 1);
	}
}

static void Flares(const char *material, const GfxMeshData *mesh, u32 seed)
{
	if (!s_flareClear.variants[0].shader)
		for (u32 &size : s_flareClear.variants[0].groupSize)
			s_flareClear.variants[0].shader = ShaderToTellApart(), size = 1;
	PrepareFlares(material, mesh, seed % 3, seed >> 2);
	Both("DrawMesh", [&](char *state) { DrawMesh(state, s_flareView, &material, mesh, seed % 5, seed); return 0; });
	s_stepCount[0] = s_stepCount[1] = 0;
	s_overlap = s_context->device.overlap;
	Both("KickOffVisibilityQueries", [&](char *state) {
		if (*(const u8 *)(void *)::RB_ApplyVolumetricLights == 0xFF)  // a method: test_layer.cpp's list has only functions
			((gfxvk::FxLensFlaresManager *)s_flares)->KickOffVisibilityQueries(s_flareView, state);
		else
			((FxLensFlaresManager *)s_flares)->KickOffVisibilityQueries(s_flareView, state);
		return 0;
	});
	CHECK(s_stepCount[0] == 1 && s_stepCount[1] == 1 && s_steps[0][0] == s_steps[1][0], "KickOffVisibilityQueries: what is bound when it clears differs");
}

static PFN_vkCmdDrawIndexed s_drawIndexed;
static u32 s_firstInstances[2], s_drawnIndexed;
static void VKAPI_PTR DrawAndNote(VkCommandBuffer cmd, u32 count, u32 instances, u32 first, int baseVertex, u32 firstInstance)
{
	s_firstInstances[s_drawnIndexed++ % 2] = firstInstance;
	s_drawIndexed(cmd, count, instances, first, baseVertex, firstInstance);
}
static void FlareTest(GfxContext *context)
{
	s_scene = "a lens flare's query";
	s_blurring = true;  // R_SetupComputeShaderArgs has something to run
	char *state = gfxCmdBufSourceState;
	static Scene scene;
	static char image[IMAGE_SIZE];
	const u32 white = ~0u;
	const D3D11_SUBRESOURCE_DATA init = {&white, 4, 0};
	*(void **)(image + IMAGE_TEXTURE) = sub_141DA5840(1, 1, 1, 1, 0, 0x1C, &init);
	MakeScene(&scene, "layer_vs", "layer_ps", image, 0, 0);
	static const float nothing[4] = {};
	*(void **)scene.constants = GfxBufferObject_Create(16, false, nothing);
	scene.decl.layouts[6] = scene.decl.layouts[0];  // the vertices here are a quad's
	static Vertices quad;
	MakeMesh(&quad, 1);
	GfxMeshData &mesh = quad.mesh;
	R_SetQuadMesh(&mesh, 0, 0, 32, 32, 0, 0, 1, 1);
	unsigned int length;
	char *code = ReadShader("layer_blur_cs", &length);
	s_flareClear.variants[0].shader = GfxShaderObject_Get(GFXVK_CS, code, length);
	s_flareClear.variants[0].groupSize[0] = s_flareClear.variants[0].groupSize[1] = s_flareClear.variants[0].groupSize[2] = 1;
	PrepareFlares(scene.material.bytes, &mesh, 2, 1 | 2);
	Put(s_flareView, VIEW_VOLUMETRIC_LIGHTS_ALPHA, (u16)0x28), Put(s_flareView, VIEW_MAIN_SCENE_DEPTH_BEFORE_OIT, (u16)0x29);
	*(u32 *)(state + STATE_TARGET_SURFACE) = 0;
	sub_141DF1770(state, s_frontend, unk_1484B11A0);
	RB_SetRenderTarget(state, 1);
	const float grey[4] = {0.2f, 0.4f, 0.6f, 1};
	R_ClearScreenInternal(state, CLEAR_COLOR, grey, 0, 0, nullptr);
	backend::SetViewport(state, 0, 0, 64, 64);
	SetTint(state, 1, 0, 0.4f, 1);
	*(u32 *)(state + 0x1DD0) = 0;
	const u32 drawn = context->device.drawCount, dispatched = context->device.dispatchCount;
	context->SetIndexBuffer(nullptr);
	*(void **)(state + STATE_INDEX_BUFFER) = nullptr;
	PFN_vkCmdDrawIndexed &draw = vk.CmdDrawIndexed;
	s_drawIndexed = draw, s_drawnIndexed = 0;
	draw = DrawAndNote;
	((gfxvk::FxLensFlaresManager *)s_flares)->KickOffVisibilityQueries(s_flareView, state);
	draw = s_drawIndexed;
	CHECK(s_drawnIndexed == 2 && s_firstInstances[0] == 0 && s_firstInstances[1] == 1, "the queries' numbers are %u and %u", s_firstInstances[0], s_firstInstances[1]);
	CHECK(context->device.dispatchCount == dispatched + 1, "%u clears", context->device.dispatchCount - dispatched);
	CHECK(context->device.drawCount == drawn + 2, "%u queries", context->device.drawCount - drawn);
	for (u32 slot = 0; slot < GFXVK_UNORDERED_SLOTS; slot++)
		CHECK(!context->readWriteViews[GFXVK_PS][slot] && !context->readWriteViews[GFXVK_CS][slot], "u%u is still bound", slot);
	ReadTarget(context, 1, 0);
	Pixel(64, 16, 16, 255, 0, 102, 255, "a query");
	Pixel(64, 48, 16, 51, 102, 153, 255, "beside it");
	s_blurring = false;
	*(const char **)(state + STATE_MATERIAL) = nullptr;
}
