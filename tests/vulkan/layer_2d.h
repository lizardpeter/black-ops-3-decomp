// The 2D of a frame in test_layer.cpp: what is made for a scene's size and textures that change, both ways (`create`); then
// whole frames of text, parts drawn to a texture first, masks and the filter, on Vulkan alone, read back (`draw`).
#pragma once

// ---- the rest of the engine --------------------------------------------------------------------------------------
GfxLightingTextures unk_14A4FE020[8];
const void *unk_15465F828;
GfxFogConstants unk_14A322650[6];
bool unk_14FB7FF0F;
int unk_14FD0447C;
GfxImageAndView unk_14FEB3190[8];
const dvar_t *unk_1486BF7A8 = (const dvar_t *)&s_dvar;
GfxSpriteCullTextures unk_14FB97CE0[2];
unsigned char unk_150042D60[GLYPH_TEXTURE_SIZE * GLYPH_TEXTURE_SIZE];
int unk_150446E7C;
D3D11_BOX unk_150446E90[GLYPHS_CHANGED_MAX];

bool unk_143141908 = true, unk_143141909;
const char *unk_1486EFB40, *unk_1486EFDA8, *unk_1486F01C0, *unk_1486F01C8;
void *unk_1486EFAD0, *unk_1486EFA88;
static int s_screenFilter;
const dvar_t *unk_1486BF6F8 = (const dvar_t *)&s_screenFilter;
extern const int unk_142F2DE60[PACKED_TEXTURE_KINDS];
const int unk_142F2DE60[PACKED_TEXTURE_KINDS] = {78, 99, 98, 80};
bool unk_154896E7B;
int unk_14A333F50;
bool unk_14A333F79;
unsigned int gfx_resolutionInUse;
void *unk_14D818670;
HANDLE unk_14D818680;
static dvar_t s_noGamma;
const dvar_t *r_ignorehwgamma = &s_noGamma;
int dword_1486BEEA0;
unsigned short word_1486F0DA4;
void sub_141D46720() { Log("the original presents;"); }

// A material in use for the triangles gathered in tess, and a rectangle of them
static void SetTessMaterial(char *state, const char *material)
{
	if (*(const char **)(state + STATE_MATERIAL) == material && state[STATE_TECHNIQUE_TYPE] == TECHNIQUE_UNLIT)
		return;
	if (backend::TessIndexCount())
		RB_EndTessSurface(state);
	*(int *)(tess + TESS_PRIM_TYPE) = 4;
	*(const char **)(state + STATE_MATERIAL) = material;
	state[STATE_TECHNIQUE_TYPE] = TECHNIQUE_UNLIT;
	*(int *)(state + STATE_VERTEX_TYPE) = 0;
	*(const char **)(state + STATE_TECHNIQUE) =
		*(const char *const *)(*(const char *const *)(material + MATERIAL_TECHNIQUE_SET) + TECHNIQUE_SET_TECHNIQUES + TECHNIQUE_UNLIT * 8);
}
void sub_141D50D80(char *state, const char *material, float x, float y, float width, float height, float s0, float t0, float s1, float t1,
	unsigned int color)
{
	if (!material)  // the state test
		return;
	SetTessMaterial(state, material);
	int *vertexCount = (int *)(tess + TESS_VERTEX_COUNT), *indexCount = (int *)(tess + TESS_INDEX_COUNT);
	unsigned short *indices = (unsigned short *)(tess + TESS_INDICES) + *indexCount;
	static const int corners[6] = {3, 0, 2, 2, 0, 1};
	for (int i = 0; i < 6; i++)
		indices[i] = (unsigned short)(*vertexCount + corners[i]);
	GfxQuadVertex *v = (GfxQuadVertex *)tess + *vertexCount;
	for (int i = 0; i < 4; i++)
	{
		const bool right = i == 1 || i == 2, down = i >= 2;
		v[i] = {{x + (right ? width : 0), y + (down ? height : 0), 0, 1}, color, {right ? s1 : s0, down ? t1 : t0}, 0};
	}
	*vertexCount += 4;
	*indexCount += 6;
}
void sub_141D50790(char *state, const char *material, unsigned short renderTarget)
{
	const GfxResolutionParts *parts = &s_targets[renderTarget].resolutions[0];
	sub_141D50D80(state, material, 0, 0, parts->width, parts->height, 0, 0, 1, 1, ~0u);
}
static int s_clearedCount = 1, s_drawnCount = 1;
int sub_141E0A340(const char *, int *indices, int) { return indices[0] = 0, indices[1] = 5, s_clearedCount; }
int sub_141E0A0D0(const char *, int *indices, int) { return indices[0] = 0, indices[1] = 5, s_drawnCount; }
void sub_141E0A030(char *, const char *) {}
void sub_141D50380(char *) {}
void sub_141D4FC30(char *) {}
void sub_141E08180(void *, int format, int kind) { Log("pack %d %d;", format, kind); }
static void (*s_run)(char *state, int part);
void sub_141D59AE0(char *state, const void *, int part)
{
	if (s_run)
		s_run(state, part);
}

// ---- made both ways ----------------------------------------------------------------------------------------------
struct Lighting
{
	GfxLightingTextures textures;
	GfxImageAndView exposure[3];
};
struct Fog
{
	GfxFogConstants constants[6];
	GfxImageAndView volume;
};
#define IMAGE_AND_VIEW(type, field) (u32)(offsetof(type, field) + offsetof(GfxImage, texture)), (u32)(offsetof(type, field) + sizeof(GfxImage))

template <typename T, typename Call>
static void MakeAgain(const char *what, T sides[2], Call call, std::initializer_list<u32> pointers)
{
	BothMake(what, sides, call, pointers);
	for (u32 at : pointers)
		CHECK(*(void **)((char *)&sides[1] + at), "%s: nothing at +%X", what, at);
}

static void CreateForSizes()
{
	static const struct { u32 width, height; } sizes[] = {{1920, 1080}, {640, 360}, {2561, 1441}};
	static Lighting lighting[2];
	static GfxSpriteCullTextures sprites[2];
	static Fog fog[2];
	s_targets[0x28].baseWidth = 1920, s_targets[0x28].baseHeight = 1080;
	s_dvar = 1;
	static char memory[2][6 * 0x3400 + 64];
	for (const auto &size : sizes)
	{
		MakeAgain("the lighting's textures", lighting, [&](Lighting *l, int) {
			unk_14A4FE020[0] = l->textures;
			memcpy(unk_15465F930, l->exposure, sizeof(l->exposure));
			R_InitLightingTextures(0, size.width, size.height);
			l->textures = unk_14A4FE020[0];
			memcpy(l->exposure, unk_15465F930, sizeof(l->exposure));
		}, {IMAGE_AND_VIEW(Lighting, textures.lightCull), IMAGE_AND_VIEW(Lighting, textures.probeCull), IMAGE_AND_VIEW(Lighting, textures.tileClass),
			IMAGE_AND_VIEW(Lighting, textures.decalCull), IMAGE_AND_VIEW(Lighting, exposure[0]), IMAGE_AND_VIEW(Lighting, exposure[1]), IMAGE_AND_VIEW(Lighting, exposure[2]),
			(u32)offsetof(Lighting, textures.volumetricProbeCull.texture), (u32)offsetof(Lighting, textures.volumetricProbeCullRW),
			(u32)offsetof(Lighting, textures.volumetricSpotLightCull.texture), (u32)offsetof(Lighting, textures.volumetricSpotLightCullRW),
			(u32)offsetof(Lighting, textures.volumetricOmniLightCull.texture), (u32)offsetof(Lighting, textures.volumetricOmniLightCullRW),
			(u32)offsetof(Lighting, textures.tileClassBuffer.buffer), (u32)offsetof(Lighting, textures.tileClassBuffer.rwView), (u32)offsetof(Lighting, textures.tileClassBuffer.view),
			(u32)offsetof(Lighting, textures.uberResolve[0].texture), (u32)offsetof(Lighting, textures.uberResolve[1].texture), (u32)offsetof(Lighting, textures.uberResolve[2].texture),
#define LEVEL(i) (u32)offsetof(Lighting, textures.uberResolveRW[i][0]), (u32)offsetof(Lighting, textures.uberResolveRW[i][1]), (u32)offsetof(Lighting, textures.uberResolveRW[i][2])
			LEVEL(0), LEVEL(1), LEVEL(2), LEVEL(3), LEVEL(4), LEVEL(5)});
		GfxObject *old = (GfxObject *)sprites[1].depthRoughAsUint;
		GfxObject_AddRef(old);
		MakeAgain("the sprites' textures", sprites, [&](GfxSpriteCullTextures *s, int) {
			unk_14FB97CE0[1] = *s;
			FxComputeRender_Init_Size(1, size.width, size.height);
			*s = unk_14FB97CE0[1];
		}, {IMAGE_AND_VIEW(GfxSpriteCullTextures, rough), IMAGE_AND_VIEW(GfxSpriteCullTextures, roughRough), IMAGE_AND_VIEW(GfxSpriteCullTextures, depthRough),
			(u32)offsetof(GfxSpriteCullTextures, depthRoughAsUint)});
		CHECK(!old || old->references == 1, "the old view is still held");
		GfxObject_Release(old);
		vidConfig_sceneWidth = 1920, vidConfig_sceneHeight = 1080;
		const bool first = size.width == 1920;
#define FOG(i) (u32)offsetof(Fog, constants[i].buffer.buffer), (u32)offsetof(Fog, constants[i].buffer.view)
		MakeAgain("the fog's", fog, [&](Fog *f, int side) {
			unk_14FB7FF0F = !first;
			memcpy(unk_14A322650, f->constants, sizeof(f->constants)), unk_14FEB3190[0] = f->volume;
			s_memory = memory[0], s_memoryUsed = (0 - (size_t)memory[0]) & 15;
			R_InitLitFog(0, size.width, size.height);
			CHECK(unk_14FB7FF0F && !unk_14FD0447C, "the fog's constants are there");
			memcpy(f->constants, unk_14A322650, sizeof(f->constants)), f->volume = unk_14FEB3190[0];
		}, {FOG(0), FOG(1), FOG(2), FOG(3), FOG(4), FOG(5), IMAGE_AND_VIEW(Fog, volume)});
		s_memory = nullptr;
	}
}

// One texture of `levels` levels of one value each: a level's is its number from the smallest, times 40, and `more`.
static void *Levels(u32 size, u32 levels, u32 slices, u32 more = 0)
{
	static u8 pixels[64 * 64 * 4 * 2];
	D3D11_SUBRESOURCE_DATA init[8 * 6];
	u8 *at = pixels;
	for (u32 level = 0; level < levels; level++)
	{
		const u32 side = size >> level, bytes = side * side * 4;
		memset(at, (int)(40 * (levels - level) + more), bytes);
		for (u32 slice = 0; slice < slices; slice++)
			init[slice * levels + level] = {at, side * 4, bytes};
		at += bytes;
	}
	return sub_141DA5840((int)size, (int)size, slices, levels, 0, DXGI_FORMAT_R8G8B8A8_UNORM, init);
}
static const u8 *Color(u32 value)
{
	static u8 pixels[64 * 64 * 4];
	return (const u8 *)memset(pixels, (int)value, sizeof(pixels));
}
static GfxTextureObject *TextureBehind(const GfxImage *image) { return (GfxTextureObject *)((GfxViewObject *)image->texture)->resource; }

static void StreamTest()
{
	const u32 texture = offsetof(GfxImage, texture);
	static const struct { int step; u32 old, now; bool level; } steps[] = {
		{1, 3, 4, true}, {1, 4, 3, false}, {1, 3, 3, true}, {0, 2, 3, true}, {2, 0, 3, false}, {1, 2, 4, true}, {-1, 3, 4, true}, {1, 5, 1, false}};
	for (const auto &s : steps)
	{
		GfxImage images[2] = {};
		for (GfxImage &image : images)
			image.streaming = 1, image.fallbackTexture = (void *)7, image.useFallback = 5;
		void *level[2];
		GfxViewObject *old = nullptr;
		char what[64];
		snprintf(what, sizeof(what), "a streamed image, step %d, %u to %u", s.step, s.old, s.now);
		BothMake(what, images, [&](GfxImage *image, int side) {
			image->texture = s.old ? Levels(8u << (s.old - 1), s.old, 1) : nullptr;
			void *now = sub_141DA5840(8 << (s.now - 1), 8 << (s.now - 1), 1, s.now, 0, DXGI_FORMAT_R8G8B8A8_UNORM, nullptr);
			const u32 side_ = 8u << (s.now - 1);
			const D3D11_TEXTURE2D_DESC desc = {side_, side_, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, 1, 0, 0, D3D11_BIND_SHADER_RESOURCE, 0, 0};
			const D3D11_SUBRESOURCE_DATA init = {Color(222), side_ * 4, 0};
			level[side] = nullptr;
			if (s.level)
				R_CreateTexture2DEx(&desc, &init, &level[side], 0);
			s_copies[side] = s_copyHash[side] = 0;
			if (side)
				GfxObject_AddRef(old = (GfxViewObject *)image->texture), GfxObject_AddRef((GfxObject *)level[1]);
			if (!side && s.level && s.step > 0 && s.now > s.old + 1)
			{
				// the original asks for copies of the wrong size too, which Direct3D leaves out (B0121): the first is the one that is made
				sub_141D6F000(image, s.step, now, level[side]);
				s_copies[0] = s.old + 1;
				s_copyHash[0] = 0;
				for (u32 i = 0; i < s.old; i++)
					s_copyHash[0] = (s_copyHash[0] * 31 + s.now - s.old + i) * 31 + i;
				s_copyHash[0] = s_copyHash[0] * 31 * 31;
				return;
			}
			sub_141D6F000(image, s.step, now, level[side]);
		}, {texture});
		UseVulkan(true);
		CHECK(!level[1] || ((GfxObject *)level[1])->references == 1, "%s: the new level is still held", what);
		GfxObject_Release((GfxObject *)level[1]);
		const DelayedRelease *last = (unk_1431422C8 == unk_1431422D0 ? unk_1431422D0 + DELAYED_RELEASE_COUNT : unk_1431422C8) - 1;
		CHECK(!old || (last->resource == old && last->tracked), "%s: the old texture isn't to be released", what);
		if (s.step == -1)
		{
			CHECK(!images[1].texture && images[1].useFallback == 1, "%s: the texture stays", what);
		}
		else if (images[1].texture)
		{
			const u32 kept = s.old < s.now ? s.old : s.now;
			for (u32 i = 0; i < s.now; i++)
			{
				const u32 side = 8u << (s.now - 1 - i), fromSmallest = s.now - i;
				const u32 want = fromSmallest <= kept ? 40 * fromSmallest : !i && s.level && s.step ? 222 : 0;
				CheckLevel(what, TextureBehind(&images[1]), i, 0, Color(want), side * side * 4);
			}
		}
		UseVulkan(false);
	}
	GfxImage still = {};
	still.texture = (void *)0x1234;
	gfxvk::sub_141D6F000(&still, 1, (void *)0x5678, nullptr);
	CHECK(still.texture == (void *)0x1234, "an image that isn't streamed");
}

static void PackTest()
{
	for (u32 again = 0; again < 2; again++)
	{
		GfxImage images[2] = {}, small[2] = {};
		const u32 first = again, slices = 1 + again * 2;
		BothMake("a packed texture", images, [&](GfxImage *image, int side) {
			STATE_FIELD(gfxCmdBufSourceState, STATE_DEVICE) = dx_context;
			image->levelCount = 3, small[side].levelCount = 4;
			image->texture = Levels(64, 3, 4);
			small[side].texture = Levels(16, 4, slices, 7);
			s_copies[side] = s_copyHash[side] = 0;
			sub_141DA7180(nullptr, image, 32, 16, again ? 1 : 0, &small[side], (int)first, 0, 0, 0, 16, 16, (int)slices, 3);
			if (again)
				s_copies[side] = s_copyHash[side] = 0;  // one copy for every slice there, one for all here
		}, {offsetof(GfxImage, texture)});
		UseVulkan(true);
		for (const GfxImage *image : {&images[1], &small[1]})
			CHECK(TextureBehind(image)->image.layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, "an image not left as shaders read it");
		for (u32 slice = 0; slice < 4; slice++)
			for (u32 level = 0; level < 3; level++)
			{
				static u8 want[64 * 64 * 4];
				const u32 side = 64u >> level, part = 16u >> first >> level, x = 32u >> level, y = 16u >> level;
				memset(want, (int)(40 * (3 - level)), sizeof(want));
				if (part >= 4 && slice >= again && slice < again + slices)
					for (u32 row = y; row < y + part; row++)
						memset(want + (row * side + x) * 4, (int)(40 * (4 - level - first) + 7), part * 4);
				CheckLevel(again ? "packed, of some slices" : "packed", TextureBehind(&images[1]), level, slice, want, side * side * 4);
			}
		gfxvk::sub_141DA7180(nullptr, nullptr, 0, 0, 0, &small[1], 0, 0, 0, 0, 16, 16, 1, 1);
		gfxvk::sub_141DA7180(nullptr, &images[1], 0, 0, 0, nullptr, 0, 0, 0, 0, 16, 16, 1, 1);
		UseVulkan(false);
	}
}

static void Create2DTest()
{
	CreateForSizes();
	StreamTest();
	PackTest();
	UseVulkan(true);
	dx_device = dx_context = s_context;
}

// ---- frames ------------------------------------------------------------------------------------------------------
static Scene s_text, s_plain, s_showParts, s_filtered;

static void DrawTarget(u32 id, u32 size, int depthFormat)
{
	GfxRenderTarget *target = &s_targets[id];
	*target = {};
	GfxResolutionParts *parts = &target->resolutions[0];
	target->numColorRenderTargets = 1;
	target->slices = 1;
	target->colorFormat[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
	target->depthFormat = depthFormat;
	target->baseWidth = target->baseHeight = parts->width = parts->height = (unsigned short)size;
	parts->depthViews = (void **)calloc(8, sizeof(void *));
	parts->sliceTextures[RT_DEPTH] = (void **)calloc(8, sizeof(void *));
	sub_141DD24F0(target, 0, 0);
	if (depthFormat)
		sub_141DD26A0(target, 0);
}

// The commands: outside the parts, text from the glyphs at 0, 0 and the parts' texture beside it; in a part, red over all of it
static u32 s_partsRun;
static void RunCommands(char *state, int part)
{
	SetTint(state, 1, 1, 1, 1);
	if (part >= 0)
	{
		CHECK(part == 0 && unk_143141909, "the part's commands");
		s_partsRun++;
		sub_141D50D80(state, s_plain.material.bytes, 0, 0, 64, 64, 0.6f, 0.6f, 1, 1, 0xFF0000FF);
	}
	else
	{
		CHECK(!unk_143141909, "the rest of the commands");
		const float texel = 1.0f / GLYPH_TEXTURE_SIZE;
		sub_141D50D80(state, s_text.material.bytes, 0, 0, 32, 32, 100 * texel, 200 * texel, 132 * texel, 232 * texel, ~0u);
		sub_141D50D80(state, s_text.material.bytes, 0, 32, 32, 32, 2016 * texel, 2016 * texel, 1, 1, ~0u);
		sub_141D50D80(state, s_showParts.material.bytes, 32, 0, 32, 32, 0, 0, 1, 1, ~0u);
	}
	if (backend::TessIndexCount())
		RB_EndTessSurface(state);
}

static void Glyph(u32 x, u32 y, u32 width, u32 height, u8 value)
{
	for (u32 row = y; row < y + height; row++)
		memset(unk_150042D60 + row * GLYPH_TEXTURE_SIZE + x, value, width);
	unk_150446E90[unk_150446E7C++] = {x, y, 0, x + width, y + height, 1};
}

// What the glyphs' texture is given at once may not overlap.
static PFN_vkCmdCopyBufferToImage s_copyToImage;
static void VKAPI_PTR CopyToImage(VkCommandBuffer cmd, VkBuffer from, VkImage to, VkImageLayout layout, u32 count, const VkBufferImageCopy *c)
{
	const auto Apart = [](int a, u32 aSize, int b, u32 bSize) { return a + (int)aSize <= b || b + (int)bSize <= a; };
	for (u32 i = 0; i < count; i++)
		for (u32 j = 0; j < i; j++)
			CHECK(Apart(c[i].imageOffset.x, c[i].imageExtent.width, c[j].imageOffset.x, c[j].imageExtent.width)
				|| Apart(c[i].imageOffset.y, c[i].imageExtent.height, c[j].imageOffset.y, c[j].imageExtent.height), "copied parts overlap");
	s_copyToImage(cmd, from, to, layout, count, c);
}

// Glyphs that change between two draws with the same material
static void TextTwice(GfxContext *context, char *state)
{
	s_scene = "text, new glyphs, text";
	RB_SetRenderTarget(state, 1);
	backend::SetViewport(state, 0, 0, 64, 64);
	SetTint(state, 1, 1, 1, 1);
	const float texel = 1.0f / GLYPH_TEXTURE_SIZE;
	for (u32 i = 0; i < 2; i++)
	{
		Glyph(300, 300, 32, 32, (u8)(50 + i * 100));
		if (i)  // three in a row, the last of which joins the first two
			Glyph(400, 300, 8, 8, 1), Glyph(416, 300, 8, 8, 1), Glyph(404, 300, 16, 8, 1);
		sub_141D9C510();
		sub_141D50D80(state, s_text.material.bytes, i * 32.0f, 0, 32, 32, 300 * texel, 300 * texel, 332 * texel, 332 * texel, ~0u);
		RB_EndTessSurface(state);
	}
	ReadTarget(context, 1, 0);
	Pixel(64, 8, 8, 0, 0, 51, 50, "the first");
	Pixel(64, 40, 8, 0, 0, 51, 150, "the second");
}

static void MaskTest(GfxContext *context, char *state)
{
	// as the menus' commands do: the material's states, the mask's over them, the triangles, and the states forgotten
	const auto Masked = [&](bool write, u32 reference, float x, float width, u32 color) {
		SetTessMaterial(state, s_plain.material.bytes);
		const GfxStateMap *map = &s_plain.stateMap;
		R_SetStateInternal(state, map->blendState, map->depthStencilState, map->rasterizerState, map->stencilRef);
		CHECK(RB_SetUIStencilState(state, write, (u8)reference) == (write || reference), "a mask");
		sub_141D50D80(state, s_plain.material.bytes, x, 0, width, 64, 0.6f, 0.6f, 1, 1, color);
		RB_EndTessSurface(state);
		memset(state + STATE_BLEND_STATE, 0, 24);
		*(int *)(state + STATE_STENCIL_REF) = -1;
	};
	s_scene = "masks";
	const float grey[4] = {0.2f, 0.4f, 0.6f, 1};
	RB_SetRenderTarget(state, 0x20);
	backend::SetViewport(state, 0, 0, 64, 64);
	R_ClearScreenInternal(state, CLEAR_COLOR | CLEAR_DEPTH | CLEAR_STENCIL, grey, 0, 0, nullptr);
	SetTint(state, 1, 1, 1, 1);
	Masked(true, 3, 0, 32, 0xFF00FF00);    // the left half holds 3; no colour is written
	Masked(false, 3, 0, 64, 0xFF0000FF);   // red where it is at least 3
	Masked(false, 2, 0, 16, 0xFF00FF00);   // green over the left of that: at least 2
	Masked(false, 4, 0, 64, 0xFFFFFFFF);   // nowhere
	Masked(true, 0, 0, 8, 0xFFFFFFFF);     // the mask taken away on the left
	Masked(false, 1, 0, 12, 0xFFFFFFFF);
	Masked(false, 0, 48, 8, 0xFF0000FF);   // no mask
	ReadTarget(context, 0x20, 0);
	Pixel(64, 4, 30, 0, 255, 51, 255, "the mask taken away");
	Pixel(64, 10, 30, 255, 255, 255, 255, "white inside the mask");
	Pixel(64, 14, 30, 0, 255, 51, 255, "green, at least 2");
	Pixel(64, 24, 30, 255, 0, 51, 255, "red, equal");
	Pixel(64, 40, 30, 51, 102, 153, 255, "outside");
	Pixel(64, 52, 30, 255, 0, 51, 255, "without a mask");
}

static void Frame2DTest(GfxContext *context)
{
	char *state = gfxCmdBufSourceState;
	STATE_FIELD(state, STATE_DEVICE) = context;
	dx_device = dx_context = context;
	dx_swapChain = nullptr;
	backEndData = s_frontend;
	CHECK(FontCache_Init(), "the glyph cache");
	CHECK(unk_1486EFAE8 == &unk_150446D60 && unk_1486EFAE8->texture, "the glyphs' texture");
	DrawTarget(1, 64, 0);
	DrawTarget(RT_COPY_FOR_FILTER, 64, 0);
	DrawTarget(RT_UI_PARTS, 64, 0);
	DrawTarget(RT_LAST_PASS, 64, 0);
	DrawTarget(0x20, 64, DXGI_FORMAT_D24_UNORM_S8_UINT);
	static char partsImage[IMAGE_SIZE], filterImage[IMAGE_SIZE];
	*(void **)(partsImage + IMAGE_TEXTURE) = s_targets[RT_UI_PARTS].resolutions[0].textures[RT_COLOR0];
	*(void **)(filterImage + IMAGE_TEXTURE) = s_targets[RT_COPY_FOR_FILTER].resolutions[0].textures[RT_COLOR0];
	MakeScene(&s_text, "layer_vs", "layer_ps", (const char *)unk_1486EFAE8, 0, 0);
	MakeScene(&s_plain, "layer_vs", "layer_ps", unk_150013CC0, 0, 0);
	MakeScene(&s_showParts, "layer_vs", "layer_ps", partsImage, 0, 0);
	MakeScene(&s_filtered, "layer_vs", "layer_ps", filterImage, 0, 0);
	unk_1486EFB40 = s_plain.material.bytes;
	unk_1486F01C0 = s_filtered.material.bytes;
	unk_1486EFDA8 = s_plain.material.bytes;
	unk_14A32C1E0 = {0, 40, GfxBufferObject_Create(80, true, nullptr)};    // the third batch or so starts over
	gfxBuf_dynamicVertexBuffer = {0, 20 * TESS_VERTEX_SIZE, GfxBufferObject_Create(20 * TESS_VERTEX_SIZE, true, nullptr)};
	word_1486F0DA4 = 1;
	s_run = RunCommands;
	s_clearedCount = s_drawnCount = 1;

	*(int *)(s_frontend + FRONTEND_2D_FLAGS) = 2;
	*(int *)(s_frontend + FRONTEND_SCENE_COUNT) = 0;
	*(const void **)(s_frontend + FRONTEND_2D_COMMANDS) = *(const void **)(s_frontend + FRONTEND_2D_COMMANDS_FOR_PARTS) = "commands";
	int *parts = (int *)(s_frontend + FRONTEND_2D_PARTS);
	memset(parts, 0, 0x7E0);
	parts[0] = parts[1] = 8, parts[2] = 24, parts[3] = 16;
	*(int *)(s_frontend + FRONTEND_2D_PARTS + UI_PARTS_WIDTH) = *(int *)(s_frontend + FRONTEND_2D_PARTS + UI_PARTS_HEIGHT) = 1;
	vidConfig_displayWidth = vidConfig_displayHeight = 64;
	s_fillParms = nullptr;

	s_copyToImage = vk.CmdCopyBufferToImage;
	vk.CmdCopyBufferToImage = CopyToImage;
	for (u32 frame = 0; frame < 6; frame++)
	{
		s_scene = "a frame of 2D";
		const float grey[4] = {0.2f, 0.4f, 0.6f, 1}, green[4] = {0, 1, 0, 1};
		sub_141DF1770(state, s_frontend, unk_1484B11A0);
		RB_SetRenderTarget(state, RT_UI_PARTS);
		R_ClearScreenInternal(state, CLEAR_COLOR, green, 0, 0, nullptr);
		RB_SetRenderTarget(state, 1);
		R_ClearScreenInternal(state, CLEAR_COLOR, grey, 0, 0, nullptr);

		// glyphs: new ones every frame but one, over each other, one that is empty and one that reaches past the texture
		if (frame != 3)
		{
			Glyph(100, 200, 32, 32, (u8)(20 + frame));
			Glyph(110, 200, 8, 32, (u8)(100 + frame));
			Glyph(116, 210, 10, 4, (u8)(180 + frame));
			unk_150446E90[unk_150446E7C++] = {500, 500, 0, 500, 600, 1};
			unk_150446E90[unk_150446E7C++] = {600, 700, 0, 500, 600, 1};
			Glyph(2016, 2016, 32, 32, (u8)(60 + frame));
			unk_150446E90[unk_150446E7C - 1].right = unk_150446E90[unk_150446E7C - 1].bottom = 3000;
			if (frame == 4)
				unk_150446E7C = 1, unk_150446E90[0] = {0, 0, 0, GLYPH_TEXTURE_SIZE, GLYPH_TEXTURE_SIZE, 1};
			unk_150042D60[200 * GLYPH_TEXTURE_SIZE + 99] = 77;  // not said to have changed (and not shown)
		}
		sub_141D9C510();
		CHECK(!unk_150446E7C, "the changes are done with");
		if (frame == 1)  // again before anything reads it
			Glyph(100, 200, 32, 4, 9), sub_141D9C510();
		const u8 seen = (u8)(frame == 3 ? 2 : frame);

		s_partsRun = 0;
		sub_141D46E40();
		CHECK(s_partsRun == 1, "the part's commands ran %u times", s_partsRun);
		CHECK(!context->indexBuffer && !STATE_FIELD(state, STATE_INDEX_BUFFER) && !context->streams[0], "indices and vertices stay bound");
		CHECK(*(int *)(tess + TESS_INDEX_COUNT) == 0 && *(int *)(tess + TESS_VERTEX_COUNT) == 0, "tess isn't empty");
		CHECK(context->device.scissor.extent.width == 0x2000 && !*(int *)(state + STATE_SCISSOR_SET), "the part's scissor stays");

		// the end of the frame: a filter over it every other frame, textures to pack in one, the capture in another
		s_screenFilter = frame % 2;
		unk_154896E7B = frame == 2;
		unk_14A333F50 = frame == 5;
		s_log[0] = 0;
		const u64 before = gfxVk.frameNumber;
		sub_141D469A0(nullptr, 1, nullptr);
		CHECK(gfxVk.frameNumber == before, "a frame that isn't to be finished");
		if (s_screenFilter || unk_14A333F50)
			SetTint(state, 1, 1, 1, 1);
		sub_141D469A0(nullptr, 2, nullptr);
		CHECK(gfxVk.frameNumber == before + 1, "the frame isn't finished");
		CHECK(!strcmp(s_log, frame == 2 ? "pack 78 0;pack 99 1;pack 98 2;pack 80 3;" : frame == 5 ? "quit;" : ""), "the end: %s", s_log);
		CHECK(!unk_154896E7B, "textures stay to be packed");

		ReadTarget(context, 1, 0);
		const int blue = frame % 2 ? 51 : 0;
		if (frame == 1)
			Pixel(64, 4, 2, 0, 0, 51 + blue, 9, "text written twice before it was read");
		Pixel(64, 4, 8, 0, 0, 51 + blue, 20 + seen, "text");
		Pixel(64, 12, 20, 0, 0, 51 + blue, 100 + seen, "text over it");
		Pixel(64, 20, 12, 0, 0, 51 + blue, 180 + seen, "text over that");
		Pixel(64, 28, 30, 0, 0, 51 + blue, 20 + seen, "the first text's corner");
		Pixel(64, 31, 63, 0, 0, 51 + blue, 60 + seen, "text in the cache's last corner");
		Pixel(64, 40, 40, 51, 102, 153 + blue, 255, "the clear");
		Pixel(64, 36, 4, 255, 0, 102 + blue, 255, "the part");
		Pixel(64, 47, 11, 255, 0, 102 + blue, 255, "the part's last corner");
		Pixel(64, 35, 3, 0, 0, 102 + blue, 0, "the part's margin");
		Pixel(64, 48, 11, 0, 0, 102 + blue, 0, "its margin on the right");
		Pixel(64, 33, 1, 0, 255, 51 + blue, 255, "outside the part");
		Pixel(64, 50, 4, 0, 255, 51 + blue, 255, "outside on the right");
		sub_141DF1770(state, s_frontend, unk_1484B11A0);
		MaskTest(context, state);
		TextTwice(context, state);
	}
	// a zone goes, with the shaders and buffers the last frame was drawn with: nothing of it stays, and no Direct3D is called
	CHECK(STATE_FIELD(state, STATE_PIXEL_SHADER) && STATE_FIELD(state, STATE_VERTEX_SHADER) && STATE_FIELD(state, STATE_INPUT_LAYOUT), "nothing was bound");
	s_log[0] = 0;
	dx_remoteScreenUpdateNesting = 2;
	const unsigned long long mainThread = s_mainThreadId;
	s_mainThreadId = t_currentThreadId;
	sub_1414E03E0();
	CHECK(!strcmp(s_log, "end;end;idle;begin;begin;") && dx_remoteScreenUpdateNesting == 2, "before a zone goes: %s", s_log);
	dx_remoteScreenUpdateNesting = 0;
	s_mainThreadId = mainThread;
	CHECK(!STATE_FIELD(state, STATE_PIXEL_SHADER) && !STATE_FIELD(state, STATE_VERTEX_SHADER) && !STATE_FIELD(state, STATE_INPUT_LAYOUT) &&
		!context->streams[0], "what a zone may own stays bound");
	vk.CmdCopyBufferToImage = s_copyToImage;
	s_run = nullptr;
}
