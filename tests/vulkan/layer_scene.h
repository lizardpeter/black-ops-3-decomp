// What else a scene is drawn with, in test_layer.cpp: streamed cube arrays, images the code makes, films' textures and material
// constants, both ways and read back (`create`); then occlusion queries and runs of draws with images of their own, drawn on Vulkan
// alone (`draw`).
#pragma once

#include "gfx_d3d/r_code_image_bodies.h"

// ---- the rest of the engine --------------------------------------------------------------------------------------
static int s_firstCubeLevel;
const dvar_t *unk_1486BF5C8 = (const dvar_t *)&s_firstCubeLevel;
bool unk_14FD0447B;
unsigned long long unk_14A332A70;
PerfCounter unk_1599B2668[4];
int unk_1599AE1D8 = 4;
int unk_15A3ADDCC, unk_15A3ADDC8 = 1, unk_15A3ADDD0, unk_15A3ADDD4 = 2;
int sub_142380730(const char *) { return 0; }
int sub_141D7FEE0() { return 7; }
int sub_141D7FDE0() { return 9; }
// Level by level, in each the faces one after another
int sub_141DA6E80(const GfxImage *image, unsigned int level, int face)
{
	int at = 0;
	const auto Size = [&](u32 l) { const u32 side = image->width >> l ? image->width >> l : 1; return sub_141DA6B30(image->format, side, side, 1); };
	for (u32 i = 0; i < level; i++)
		at += Size(i) * 6 * image->depth;
	return at + Size(level) * face;
}
int sub_141DA6D40(int width, unsigned int, int format, unsigned int *, unsigned int *) { return sub_141DA6B30(format, (u32)width, 1, 1); }

MaterialStaticConstantsLoad *unk_147C78A80;
const void **unk_147C79198;
MaterialStaticConstants *unk_147C78B40;
static float s_loadedConstants[8] = {1, 2, 3, 4, 5, 6, 7, 8};
void sub_1414A8580() { *unk_147C79198 = s_loadedConstants; }

const char *unk_1486EFB48;
int unk_1486F0DA0;
void sub_141D6BA10(char *state, const char *material, unsigned char) { SetTessMaterial(state, material); }
void sub_141D45470(char *) {}
void sub_141D6A6F0(char *state, const float *position, unsigned char, float width, float height, unsigned int color, float depth)
{
	const int first = *(const int *)(tess + TESS_VERTEX_COUNT);
	sub_141D50D80(state, *(const char *const *)(state + STATE_MATERIAL), position[0], position[1], width, height, 0, 0, 1, 1, color);
	for (int i = 0; i < 4; i++)
		((GfxQuadVertex *)tess)[first + i].xyzw[2] = depth;
}

// ---- made both ways ----------------------------------------------------------------------------------------------
static void CubeTest()
{
	static u8 pixels[2][2 * 6 * 64 * 64 * 4 * 2];
	for (u32 i = 0; i < sizeof(pixels[0]); i++)
		pixels[0][i] = (u8)(i * 7 + i / 251 + i / 4096), pixels[1][i] = (u8)(i * 3 + i / 253);
	static const struct { u32 size, levels, cubes; int first, format; } shapes[] = {
		{64, 7, 1, 0, 0x1C}, {64, 5, 2, 2, 0x1C}, {16, 5, 1, 20, 0x1C}, {64, 5, 2, 1, 0x47}, {8, 4, 1, 0, DXGI_FORMAT_D16_UNORM}};
	for (const auto &shape : shapes)
	{
		GfxImage images[2] = {};
		char what[64];
		snprintf(what, sizeof(what), "%u streamed cubes of %u, format %X", shape.cubes, shape.size, (u32)shape.format);
		s_firstCubeLevel = shape.first;
		for (u32 again = 0; again < 2; again++)
		{
			GfxObject *old = nullptr;
			BothMake(what, images, [&](GfxImage *image, int side) {
				image->width = image->height = (u16)shape.size;
				image->depth = (u16)shape.cubes, image->levelCount = (u8)shape.levels, image->mapType = MAPTYPE_CUBE_ARRAY;
				image->format = shape.format, image->pixels = pixels[again];
				if (side && again)
					GfxObject_AddRef(old = (GfxObject *)image->texture);
				const GfxStreamedCubes cubes = {nullptr, image};
				sub_141D6F310(&cubes, 1);
			}, {offsetof(GfxImage, texture)});
			UseVulkan(true);
			CHECK(!old || (old->references == 1 && old != images[1].texture), "%s: the old texture is still held", what);
			GfxObject_Release(old);
			const int first = shape.first < (int)shape.levels ? shape.first : (int)shape.levels - 1;
			if (images[1].texture && shape.format != 0x47)
				for (u32 level = (u32)first; level < shape.levels; level++)
					for (u32 face = 0; face < shape.cubes * 6; face++)
					{
						const u32 side = shape.size >> level ? shape.size >> level : 1;
						CheckLevel(what, TextureBehind(&images[1]), level - (u32)first, face,
							pixels[again] + sub_141DA6E80(&images[1], level, (int)face), (u32)sub_141DA6B30(shape.format, side, side, 1));
					}
			UseVulkan(false);
		}
		BothMake(what, images, [&](GfxImage *image, int) {
			const GfxStreamedCubes cubes = {nullptr, image};
			sub_141D6F310(&cubes, 0);
			CHECK(!image->texture, "%s: gone, but still there", what);
		}, {offsetof(GfxImage, texture)});
	}
}

static void CodeImageTest()
{
	static char pools[2][sizeof(unk_150013CC0)], was[sizeof(unk_150013CC0)];
	memcpy(was, unk_150013CC0, sizeof(was));
	memset(pools, 0x11, CODE_IMAGE_COUNT * sizeof(GfxCodeImage));  // it is cleared before the first
	GfxCodeImage *const pool = (GfxCodeImage *)unk_150013CC0;
	unk_14A332A70 = 1000;
	static const struct { u32 width, height; int format; u32 flags; int giveUp, entry; } makes[] = {
		{32, 16, 0x1C, 0, -1, 0}, {32, 16, 0x1C, 1, -1, 1}, {64, 64, 0x47, 3, -1, 2}, {8, 8, 0x1D, 2, 1, 3}, {32, 16, 0x1C, 1, -1, 1}, {4, 4, 0xA, 0, 2, 4}};
	for (const auto &make : makes)
	{
		static GfxCodeImage made[2];
		BothMake("an image the code makes", made, [&](GfxCodeImage *image, int side) {
			unk_14FD0447B = &make != makes;
			memcpy(unk_150013CC0, pools[side], sizeof(pools[side]));
			unk_1599B2668[1].value = 5, unk_1599B2668[2].value = 100;
			const GfxCodeImage *got = R_CodeImage_Create(make.width, make.height, make.format, make.flags, "a code image");
			CHECK(got == &pool[make.entry], "entry %d of the pool", (int)(got - pool));
			CHECK(unk_1599B2668[1].value == (make.entry == 1 && &make > makes + 1 ? 5u : 7u) && unk_1599B2668[2].value == 100, "the counters");
			*image = *got;
			if (make.giveUp >= 0)
				pool[make.giveUp].used = 0, pool[make.giveUp].releaseFrame = 1003;
			memcpy(pools[side], unk_150013CC0, sizeof(pools[side]));
		}, {(u32)offsetof(GfxCodeImage, image.texture), (u32)offsetof(GfxCodeImage, targetView)});
		CHECK(!made[1].targetView == (make.format == 0x47), "a target view for format %X", make.format);
	}
	// drawn to
	UseVulkan(true);
	GfxCodeImage *image = (GfxCodeImage *)pools[1];
	const float red[4] = {1, 0, 0, 1};
	s_context->device.ClearColor(&((GfxTargetObject *)image->targetView)->target, red);
	static u8 want[32 * 16 * 4];
	for (u32 i = 0; i < sizeof(want); i++)
		want[i] = i % 4 == 0 || i % 4 == 3 ? 255 : 0;
	CheckLevel("a code image", TextureBehind(&image->image), 0, 0, want, sizeof(want));
	UseVulkan(false);
	// none left
	for (u32 i = 0; i < CODE_IMAGE_COUNT; i++)
		pool[i].used = 1, pool[i].releaseFrame = 0;
	CHECK(!gfxvk::R_CodeImage_Create(1, 1, 0x1C, 0, "one too many"), "an image from an empty pool");
	memcpy(unk_150013CC0, was, sizeof(was));
}

struct Film { const char *pixels; Mp4Image *image, *staging; };
static void *PlayFilm(void *film_)
{
	const Film *film = (const Film *)film_;
	sub_141364C90(film->staging, film->image, film->pixels, 48, 16);
	return nullptr;
}

static void FilmTest()
{
	static const struct { u32 width, height; int format, usage; } kinds[] = {{32, 16, 0x3D, 0}, {16, 16, 0x31, 0}, {32, 16, 0x3D, D3D11_USAGE_STAGING}};
	static Mp4Image images[3][2];
	for (u32 i = 0; i < 3; i++)
	{
		BothMake("a film's texture", images[i], [&](Mp4Image *image, int side) {
			sub_141363B90(image, kinds[i].width, kinds[i].height, kinds[i].format, kinds[i].usage);
			CHECK(!side || !image->texture == (i == 2), "a film's texture %u", i);
			if (side && i < 2)
				CHECK(image->texture == TextureBehind(&image->image), "a view of another texture");
			image->texture = nullptr;
		}, {(u32)offsetof(Mp4Image, image) + (u32)offsetof(GfxImage, texture)});
		if (i < 2)
			images[i][1].texture = TextureBehind(&images[i][1].image);
	}
	UseVulkan(true);
	static u8 pixels[48 * 16], want[32 * 16];
	for (u32 picture = 0; picture < 6; picture++)
	{
		const u32 kind = picture % 2;
		for (u32 i = 0; i < sizeof(pixels); i++)
			pixels[i] = (u8)(i * 11 + picture * 31);
		for (u32 row = 0; row < 16; row++)
			memcpy(want + row * 32, pixels + row * 48, 32);
		Film film = {(const char *)pixels, &images[kind][1], &images[2][1]};
		if (picture % 3 == 0)
		{
			PlayFilm(&film);
		}
		else  // from the thread that decodes it, while this one records
		{
			pthread_t thread;
			pthread_create(&thread, nullptr, PlayFilm, &film);
			pthread_join(thread, nullptr);
		}
		CHECK(TextureBehind(&film.image->image)->image.layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, "a film not left as shaders read it");
		CheckLevel("a film's picture", TextureBehind(&film.image->image), 0, 0, want, sizeof(want));
		sub_141364C90(film.staging, film.image, (const char *)want, 48, 15);  // too few rows, or bytes in them: left alone
		sub_141364C90(film.staging, film.image, (const char *)want, 31, 16);
		CheckLevel("a film's picture still", TextureBehind(&film.image->image), 0, 0, want, sizeof(want));
	}
	UseVulkan(false);
}

static void ConstantsTest()
{
	static MaterialStaticConstants made[2];
	for (int size : {20, 32, 0})
	{
		BothMake("a material's constants", made, [&](MaterialStaticConstants *constants, int) {
			MaterialStaticConstantsLoad header = {{}, nullptr, size};
			unk_147C78A80 = &header;
			unk_147C78B40 = constants;
			sub_1414A86A0();
			CHECK(constants->data == s_loadedConstants && constants->size == size, "the constants' size");
			if (!size)
				constants->buffer = nullptr;
		}, {offsetof(MaterialStaticConstants, buffer)});
		if (!size)
			continue;
		const GfxBufferObject *buffer = (const GfxBufferObject *)made[1].buffer;
		CHECK(buffer->size == 32, "%u bytes for %d", buffer->size, size);
		s_context->device.EndPass();
		const VkBufferCopy copy = {0, 0, 32};
		vk.CmdCopyBuffer(s_context->device.Commands(), GfxBufferObject_Use((GfxBufferObject *)buffer)->buffer, s_readback.buffer, 1, &copy);
		s_context->EndFrame();
		vk.DeviceWaitIdle(gfxVk.device);
		CHECK(!memcmp(s_readback.allocation.mapped, s_loadedConstants, 32), "the constants differ");
		s_context->BeginFrame();
	}
	MaterialStaticConstantsLoad empty = {};
	unk_147C78A80 = &empty;
	unk_147C78B40 = &made[1];
	gfxvk::sub_1414A86A0();
	CHECK(!made[1].buffer && !made[1].size, "no constants, but a buffer");
}

static void CreateSceneTest()
{
	CubeTest();
	CodeImageTest();
	FilmTest();
	ConstantsTest();
	UseVulkan(true);
	dx_device = dx_context = s_context;
}

// ---- drawn -------------------------------------------------------------------------------------------------------
static PFN_vkCmdBeginQuery s_beginQuery;
static void VKAPI_PTR BeginExactQuery(VkCommandBuffer cmd, VkQueryPool pool, u32 query, VkQueryControlFlags flags)
{
	CHECK(flags == VK_QUERY_CONTROL_PRECISE_BIT, "a query that only says whether anything was seen");  // the driver here always counts
	s_beginQuery(cmd, pool, query, flags);
}

static void QuerySpriteTest(GfxContext *context, char *state)
{
	static Scene tested, blocker;
	MakeScene(&tested, "layer_vs", "layer_ps", unk_150013CC0, 0, 4 << 1);      // nearer or as near
	MakeScene(&blocker, "layer_vs", "layer_ps", unk_150013CC0, 0, 4 << 1 | 1);  // the same, and writes its depth
	unk_1486EFB48 = tested.material.bytes;
	static OcclusionQuery lights[4];
	static const struct { float x, y, depth, seen; const char *what; } wants[4] = {
		{8, 8, 0.5f, 1.0f, "in the open"}, {40, 8, 0.25f, 0.0f, "behind something"}, {24, 40, 0.25f, 0.5f, "half behind it"}, {-8, 60, 0.5f, 0.125f, "over a corner"}};
	for (u32 i = 0; i < 4; i++)
	{
		lights[i] = {true, false, true, true, {wants[i].x, wants[i].y, 0}, wants[i].depth, 0.75f, 0, 0, {}, {}};
		for (void *&q : lights[i].query)
			q = GfxQueryObject_Create(true);
		unsigned long long count;
		CHECK(sub_141D45380(lights[i].query[0], &count, 8) < 0, "a query that was never asked");
	}
	s_beginQuery = vk.CmdBeginQuery;
	vk.CmdBeginQuery = BeginExactQuery;
	for (int frame = 0; frame < 7; frame++)
	{
		s_scene = "occlusion queries";
		sub_141DF1770(state, s_frontend, unk_1484B11A0);
		const float grey[4] = {0.2f, 0.4f, 0.6f, 1};
		RB_SetRenderTarget(state, 0x20);
		backend::SetViewport(state, 0, 0, 64, 64);
		R_ClearScreenInternal(state, CLEAR_COLOR | CLEAR_DEPTH | CLEAR_STENCIL, grey, 0, 0, nullptr);
		SetTint(state, 1, 1, 1, 1);
		if (frame != 5)  // in the last frame but one nothing is in the way
		{
			SetTessMaterial(state, blocker.material.bytes);
			const float half[3] = {32, 0, 0};
			sub_141D6A6F0(state, half, 1, 32, 64, ~0u, 0.4f);
			RB_EndTessSurface(state);
		}
		unk_1486F0DA0 = frame;
		for (u32 i = 0; i < 4; i++)
		{
			const u64 sent = gfxVk.frameTimeline.submitted;
			RB_DrawOcclusionQuerySprite(state, &lights[i]);
			const float want = frame < 2 ? 0 : wants[i].seen;
			CHECK(__builtin_fabsf(lights[i].lastVisibility - want) < 0.001f, "frame %d, a light %s: %g of it", frame, wants[i].what, (double)lights[i].lastVisibility);
			CHECK(!lights[i].error && lights[i].issued[frame % 2] && !context->device.occlusion, "a query that isn't done with");
			CHECK(gfxVk.frameTimeline.submitted == sent, "the last frame's answer had to be waited for");
			// not counted: drawn after the query's end
			SetTessMaterial(state, tested.material.bytes);
			sub_141D6A6F0(state, lights[i].position, 1, 8, 8, ~0u, 0.9f);
			RB_EndTessSurface(state);
		}
		if (frame == 6)  // asked for in the same frame: sent, and waited for
		{
			RB_DrawOcclusionQuerySprite(state, &lights[3]);
			CHECK(__builtin_fabsf(lights[3].lastVisibility - wants[3].seen) < 0.001f, "asked again: %g", (double)lights[3].lastVisibility);
			// cut short by another, and by the end of a part of the frame
			context->device.BeginOcclusion(((GfxQueryObject *)lights[1].query[0])->pool);
			context->device.BeginOcclusion(((GfxQueryObject *)lights[0].query[0])->pool);
			context->Submit();
			CHECK(!context->device.occlusion, "a query in two command buffers");
		}
		gfxvk::sub_141D46720();
	}
	vk.CmdBeginQuery = s_beginQuery;
	// released with work outstanding
	for (OcclusionQuery &light : lights)
		for (void *q : light.query)
			GfxObject_Release((GfxObject *)q);
	OcclusionQuery none = {true, true, false, true, {0, 0, 1}, 0, 0.5f, 0, 9, {}, {}};
	static float view[64];
	view[0x30 + 0] = view[0x30 + 5] = view[0x30 + 11] = 1;
	STATE_FIELD(state, 0x22B0) = view;
	RB_DrawOcclusionQuerySprite(state, &none);
	CHECK(none.lastVisibility == 1 && !none.hitNum, "without a query: %g", (double)none.lastVisibility);
}

static void SwapTest(GfxContext *context, char *state)
{
	s_scene = "draws with images of their own";
	static Scene scene;
	static char images[3][IMAGE_SIZE];
	static const u32 colors[3] = {0xFF0000FF, 0xFF00FF00, 0xFFFF0000};
	for (u32 i = 0; i < 3; i++)
	{
		static u32 pixels[16];
		for (u32 &p : pixels)
			p = colors[i];
		const D3D11_SUBRESOURCE_DATA init = {pixels, 16, 0};
		*(void **)(images[i] + IMAGE_TEXTURE) = sub_141DA5840(4, 4, 1, 1, 0, 0x1C, &init);
	}
	MakeScene(&scene, "layer_vs", "layer_ps", images[0], 0, 0);
	memset(scene.constants, 0, 8);
	static const float nothing[4] = {};
	*(void **)scene.constants = GfxBufferObject_Create(16, false, nothing);
	unk_1486C3A80[5] = scene.material.bytes;
	sub_141DF1770(state, s_frontend, unk_1484B11A0);
	STATE_FIELD(state, STATE_BACKEND_DATA) = s_frontend;
	GfxImageSwap *swaps = (GfxImageSwap *)(s_frontend + BACKEND_IMAGE_SWAPS);
	swaps[2] = {3, {}, images[2], images[0], nullptr};   // not the material's
	swaps[3] = {-1, {}, images[0], images[1], nullptr};
	swaps[4] = {-1, {}, images[0], images[2], nullptr};
	RB_SetRenderTarget(state, 1);
	backend::SetViewport(state, 0, 0, 64, 64);
	SetTint(state, 1, 1, 1, 1);
	const float grey[4] = {0.2f, 0.4f, 0.6f, 1};
	R_ClearScreenInternal(state, CLEAR_COLOR, grey, 0, 0, nullptr);
	static GfxQuadVertex verts[16];
	static GfxDrawCall draws[4];
	static const GfxDrawCall *list[4];
	static const u16 indices[6] = {3, 0, 2, 2, 0, 1}, groups[4] = {0xFFFF, 2, 4, 0xFFFF};
	void *ib = GfxBufferObject_Create(sizeof(indices), false, indices);
	for (u32 i = 0; i < 4; i++)
	{
		for (u32 corner = 0; corner < 4; corner++)
		{
			const float right = corner == 1 || corner == 2, down = corner >= 2;
			verts[i * 4 + corner] = {{(float)i * 16 + right * 16, down * 16, 0, 1}, ~0u, {right, down}, 0};
		}
		draws[i] = {};
		draws[i].key = 5ull << 27, draws[i].indexBuffer = ib, draws[i].streamCount = 1, draws[i].strides[0] = sizeof(GfxQuadVertex);
		draws[i].group = groups[i];
		draws[i].direct = {6, 1, 0, (int)(i * 4), 0};
		list[i] = &draws[i];
	}
	void *vb = GfxBufferObject_Create(sizeof(verts), false, verts);
	for (GfxDrawCall &d : draws)
		d.vertexBuffers[0] = vb;
	GfxDrawCallList calls = {s_litView, list, 4};
	calls.techniqueType = TECHNIQUE_UNLIT;
	R_FlushViewportAndScissorUnconditional(state);
	for (u32 i = 0; i < 4; i++)
		CHECK(sub_141D45D40(state, &calls, i) == 1, "one draw");
	ReadTarget(context, 1, 0);
	Pixel(64, 8, 8, 255, 0, 0, 255, "the material's own image");
	Pixel(64, 24, 8, 0, 255, 0, 255, "the first draw's");
	Pixel(64, 40, 8, 0, 0, 255, 255, "the second's");
	Pixel(64, 56, 8, 255, 0, 0, 255, "the material's again");
	Pixel(64, 8, 24, 51, 102, 153, 255, "the clear");
}

static void SceneTest(GfxContext *context)
{
	char *state = gfxCmdBufSourceState;
	QuerySpriteTest(context, state);
	SwapTest(context, state);
}
