// Pictures in and out of the renderer in test_layer.cpp (`draw`): the video capture read from another thread, screenshots, thumbnails,
// pictures and models from files, all read back; and the settings applied both ways, step by step.
#pragma once

#include "gfx_d3d/r_capture_bodies.h"
#include "gfx_d3d/r_settings_bodies.h"
#include "glass/glass_renderer_bodies.h"

int unk_14D818660, unk_14D818664, unk_14D818668, unk_14D81866C, unk_14D818694, unk_14D818698;
bool unk_14D818678, unk_14D818690;
void *unk_14D818688, *unk_1490FFE90;
float unk_14D8186A8;
int cl_gamestateMode;
static int s_noMenu;
const dvar_t *ui_level_sv = (const dvar_t *)&s_noMenu;
bool s_runningUILevel, unk_149ABF738;
char *unk_149ABF730, *unk_1599AE178, *unk_1490FFD80;
unsigned long long unk_1490FFD78, unk_1490FFD88;
GfxCodeImage *unk_1490FFD90[THUMBNAIL_SLOTS];
static volatile bool s_frameReady;
static u32 s_synced;
int R_SyncRenderThread() { return s_synced++, Log("sync;"), 0; }
DWORD WaitForSingleObject(HANDLE handle, DWORD)
{
	if (handle == (HANDLE)0x808)
		while (!__atomic_exchange_n(&s_frameReady, false, __ATOMIC_ACQ_REL))
			sched_yield();
	return 0;
}

static u8 s_noise[300 * 300 * 4];
static void Noise()
{
	for (u8 &byte : s_noise)
		byte = (u8)Random(256);
}
static GfxTextureObject *NoiseTexture(u32 width, u32 height)
{
	Noise();
	const GfxVkPixels pixels = {s_noise, width * 4, 0};
	GfxVkImageParms parms = {};
	parms.format = VK_FORMAT_R8G8B8A8_UNORM;
	parms.width = width, parms.height = height, parms.depth = parms.mipLevels = parms.arrayLayers = 1;
	parms.samples = VK_SAMPLE_COUNT_1_BIT;
	parms.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	return GfxTextureObject_Create(&parms, &pixels);
}
static void Fill(GfxContext *context, GfxTextureObject *to)
{
	GfxTextureObject *noise = NoiseTexture(to->image.extent.width, to->image.extent.height);
	context->device.CopyImage(&to->image, &noise->image);
	GfxObject_Release(noise);
}
static u32 Differs(const u8 *got, const u8 *want, u32 size)
{
	u32 at = 0;
	while (at < size && got[at] == want[at])
		at++;
	return at;
}
static GfxTextureObject *TextureBehind(void *view) { return view ? (GfxTextureObject *)((GfxViewObject *)view)->resource : nullptr; }

// ---- the video capture ----------------------------------------------------------------------------------------
struct ReadFrame
{
	u8 *out;
	int width, height, tileX, tileY;
	float regionWidth, regionHeight;
	char filtered;
};
static void *ReadElsewhere(void *data)
{
	const ReadFrame *r = (const ReadFrame *)data;
	sub_142685220(r->out, r->width, r->height, 0, 0, r->regionWidth, r->regionHeight, r->tileX, r->tileY, nullptr, r->filtered);
	return nullptr;
}
static void VideoTest(GfxContext *context)
{
	enum { SIZED = 10, FRAME = 0x6D };
	static u8 out[300 * 300 * 4];
	static const struct { u32 width, height; } sizes[] = {{256, 200}, {256, 200}, {64, 48}, {300, 300}, {64, 48}, {64, 47}, {63, 47}, {64, 48}};
	void *last = nullptr;
	u32 lastWidth = 0, lastHeight = 0;
	for (const auto &size : sizes)
	{
		GfxRenderTarget *target = &s_targets[FRAME];
		memset(target, 0, sizeof(*target));
		target->numColorRenderTargets = target->slices = 1;
		target->colorFormat[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
		target->resolutions[0].width = (unsigned short)size.width, target->resolutions[0].height = (unsigned short)size.height;
		sub_141DD24F0(target, 0, 0);
		s_targets[SIZED].isSceneSized = 0;
		s_targets[SIZED].resolutions[0].width = (unsigned short)size.width, s_targets[SIZED].resolutions[0].height = (unsigned short)size.height;
		// the size asked for is always the next target's or so: the original would keep a texture that doesn't fit
		CHECK(sub_1426848D0(300, 300, 1, 2, 3, 4, 5) && unk_14D818670, "capture: not ready: %s", gfxVk.error);
		const GfxReadBackObject *room = (const GfxReadBackObject *)unk_14D818670;
		CHECK(room->width == size.width && room->height == size.height, "capture: memory for %ux%u", room->width, room->height);
		CHECK(size.width != lastWidth || size.height != lastHeight || room == last, "capture: memory of the right size not kept");
		last = unk_14D818670, lastWidth = size.width, lastHeight = size.height;
		void *view = target->resolutions[0].colorViews[0];
		GfxTextureObject *texture = ((GfxTargetObject *)view)->texture;
		ReadFrame read = {out, (int)size.width, (int)size.height, 0, 0, (float)size.width, (float)size.height, 0};
		CHECK(room->buffer.size >= (size.height + 1) * size.width * 4 + 4, "capture: no room for the texel after the last");
		if (!room->point)  // before the first frame it is black, whatever the memory held
		{
			s_frameReady = true;
			memset(out, 0xEE, sizeof(out));
			sub_142685220(out, read.width, read.height, 0, 0, read.regionWidth, read.regionHeight, 0, 0, nullptr, 0);
			u32 lit = 0;
			for (u32 i = 0; i < size.width * size.height * 4; i++)
				lit += out[i] != 0;
			CHECK(!lit, "capture: %u bytes before the first frame", lit);
		}
		for (int frame = 0; frame < 3; frame++)
		{
			memset(out, 0xEE, sizeof(out));
			pthread_t thread;
			pthread_create(&thread, nullptr, ReadElsewhere, &read);
			Fill(context, texture);
			// drawing after the last frame's copy, and what is bound, goes on over the part that is sent
			gfxvk::CopyCapture(view);
			CHECK(context->device.Commands() && gfxVk.recording, "capture: the frame isn't open any more");
			__atomic_store_n(&s_frameReady, true, __ATOMIC_RELEASE);
			pthread_join(thread, nullptr);
			const u32 bytes = size.width * size.height * 4, at = Differs(out, s_noise, bytes);
			CHECK(at == bytes, "capture: %ux%u, frame %d differs at byte %u", size.width, size.height, frame, at);
			CHECK(out[bytes] == 0xEE || bytes == sizeof(out), "capture: written past the frame");
			if (frame)
				context->EndFrame(), context->BeginFrame();
		}
		// two tiles across: each gives every other pixel of a picture twice as wide
		read.width *= 2, read.regionWidth = (float)size.width, read.tileX = 1;
		Fill(context, texture);
		gfxvk::CopyCapture(view);
		s_frameReady = true;
		if (size.width * 2 <= 300)
		{
			sub_142685220(out, read.width, read.height, 0, 0, read.regionWidth, read.regionHeight, 1, 0, nullptr, 0);
			const u32 bytes = size.width * size.height * 4, at = Differs(out, s_noise, bytes);
			CHECK(at == bytes, "capture: a tile differs at byte %u", at);
		}
		s_frameReady = false;
		if (size.width == 63)  // a target that isn't the capture's size any more is not copied
		{
			void *kept = unk_14D818670;
			unk_14D818670 = GfxReadBackObject_Create(size.width + 1, size.height);
			gfxvk::CopyCapture(view);
			CHECK(!((GfxReadBackObject *)unk_14D818670)->point, "capture: copied to memory of another size");
			GfxObject_Release((GfxObject *)unk_14D818670);
			unk_14D818670 = kept;
		}
		GfxObject_Release((GfxObject *)target->resolutions[0].textures[RT_COLOR0]);
		GfxObject_Release((GfxObject *)target->resolutions[0].rwTextures[RT_COLOR0]);
		GfxObject_Release((GfxObject *)view);
		memset(target, 0, sizeof(*target));
	}
	// nothing to read from: the memory is left alone
	void *kept = unk_14D818670;
	unk_14D818670 = nullptr;
	s_frameReady = true;
	memset(out, 0xEE, 64);
	sub_142685220(out, 2, 2, 0, 0, 2, 2, 0, 0, nullptr, 0);
	CHECK(out[0] == 0xEE, "capture: a frame from nowhere");
	GfxObject_Release((GfxObject *)kept);
}

// ---- screenshots -----------------------------------------------------------------------------------------------
static void ScreenshotTest(GfxContext *context)
{
	static u8 out[80 * 80 * 3];
	void *had = dx_backBuffer;
	dx_backBuffer = nullptr;
	CHECK(!sub_141DE80C0(0, 0, 8, 8, 0, out), "screenshot: of no window");
	GfxTextureObject *backBuffer = MakeTexture(VK_FORMAT_R8G8B8A8_UNORM, 64, 1, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, nullptr);
	dx_backBuffer = backBuffer;
	static const struct { int width, height; } sizes[] = {{64, 64}, {30, 20}, {70, 66}, {0, 5}, {5, 0}};
	u64 used[2];
	for (int i = 0; i < 2; i++)
	{
		for (int j = 0; j < 4; j++)
		{
			if (i)
				sub_141DE80C0(0, 0, 8, 8, 0, out);
			context->EndFrame(), context->BeginFrame();
		}
		context->EndFrame(), context->BeginFrame();
		context->EndFrame(), context->BeginFrame();
		used[i] = GfxVkMemory_BytesInUse();
	}
	CHECK(used[0] == used[1], "screenshot: %llu bytes kept", used[1] - used[0]);
	for (const auto &size : sizes)
	{
		memset(out, 0xEE, sizeof(out));
		Fill(context, backBuffer);
		const u32 synced = s_synced;
		CHECK(sub_141DE80C0(0, 0, size.width, size.height, 0, out) && s_synced == synced + 1, "screenshot: %dx%d: %s", size.width, size.height, gfxVk.error);
		u32 wrong = 0;
		for (int i = 0; i < size.width * size.height * 3; i++)
		{
			const int x = i / 3 % size.width, y = i / 3 / size.width;
			wrong += out[i] != (x < 64 && y < 64 ? s_noise[(y * 64 + x) * 4 + 2 - i % 3] : 0xEE);
		}
		CHECK(!wrong && out[size.width * size.height * 3] == 0xEE, "screenshot: %dx%d: %u bytes differ", size.width, size.height, wrong);
	}
	GfxObject_Release(backBuffer);
	dx_backBuffer = had;
}

// ---- thumbnails ------------------------------------------------------------------------------------------------
static int s_jpegWidth, s_jpegHeight, s_jpegsOpen;
static bool s_jpegBreaks;
void *sub_141DAE450(const char *data, int size, int *width, int *height, int *)
{
	if (!data || size != 1234)
		return nullptr;
	*width = s_jpegWidth, *height = s_jpegHeight;
	s_jpegsOpen++;
	return &s_jpegsOpen;
}
bool sub_141DAE720(void *, unsigned char *out, int rowPitch, unsigned int rows)
{
	for (u32 row = 0; row < rows && row < (u32)s_jpegHeight; row++)
		memcpy(out + (size_t)row * rowPitch, s_noise + row * s_jpegWidth * 4, s_jpegWidth * 4);
	s_jpegsOpen--;
	return !s_jpegBreaks;
}
bool sub_141DAE8F0(void *) { return s_jpegsOpen--, true; }
static int s_slotsGivenUp;
char unk_144F55D60[0xC60000];
void sub_142377100(unsigned int slot)
{
	unk_1490FFD90[slot]->releaseFrame = unk_14A332A70 + 3;
	unk_1490FFD90[slot]->used = 0;
	unk_1490FFD90[slot] = nullptr;
	s_slotsGivenUp++;
}
static void ThumbnailTest()
{
	GfxThumbnail thumbnail = {};
	thumbnail.slot = -1;
	thumbnail.data = "jpeg";
	sub_1423771C0(nullptr, &thumbnail);
	CHECK(thumbnail.state == THUMBNAIL_FAILED && thumbnail.slot == -1, "thumbnail: a file that is none");
	thumbnail.size = 1234;
	// new, the same image again, and then files of other sizes: each gets an image of its own size, and the slot's old one is given up
	static const struct { int width, height; } sizes[] = {{40, 30}, {40, 30}, {50, 35}, {20, 10}};
	const GfxCodeImage *last = nullptr;
	for (int i = 0; i < 4; i++)
	{
		Noise();
		const int width = s_jpegWidth = sizes[i].width, height = s_jpegHeight = sizes[i].height;
		s_jpegBreaks = i == 1;
		thumbnail.state = 0;
		const int givenUp = s_slotsGivenUp;
		sub_1423771C0(nullptr, &thumbnail);
		CHECK(thumbnail.state == (i == 1 ? THUMBNAIL_FAILED : THUMBNAIL_DONE) && thumbnail.slot == 0 && thumbnail.image == unk_1490FFD90[0] && thumbnail.image
			&& !s_jpegsOpen, "thumbnail: %d: state %d, slot %d", i, thumbnail.state, thumbnail.slot);
		CHECK((thumbnail.image == last) == (i == 1) && s_slotsGivenUp - givenUp == (i > 1), "thumbnail: %d: the image", i);
		last = thumbnail.image;
		GfxTextureObject *texture = TextureBehind(thumbnail.image->image.texture);
		CHECK((int)texture->image.extent.width == width && (int)texture->image.extent.height == height
			&& texture->references == 1 + (thumbnail.image->targetView != nullptr), "thumbnail: the image's texture, %d references", texture->references);
		CheckLevel("a thumbnail", texture, 0, 0, s_noise, (u32)(width * height * 4));
	}
	s_jpegWidth = 16385;
	thumbnail.state = 0;
	sub_1423771C0(nullptr, &thumbnail);
	CHECK(thumbnail.state == THUMBNAIL_FAILED && !s_jpegsOpen && unk_1490FFD90[0] == last, "thumbnail: one no texture can hold");
}

// ---- pictures from files ----------------------------------------------------------------------------------------
extern const GUID CLSID_WICImagingFactory, IID_IWICImagingFactory, GUID_WICPixelFormat32bppBGR;
const GUID CLSID_WICImagingFactory = {}, IID_IWICImagingFactory = {}, GUID_WICPixelFormat32bppBGR = {};
static u32 s_pictureWidth, s_pictureHeight;
static int s_pictureObjects;
static const void *s_pictureMethods[16];
static const void *s_pictureObject = s_pictureMethods;  // factory, decoder, frame and picture in one, but for the methods in the same place
static const void *s_factoryMethods[16];
static const void *s_factoryObject = s_factoryMethods;
static u32 PictureRelease(void *) { return (u32)--s_pictureObjects; }
static int PictureOpen(void *, const wchar_t *path, const GUID *, u32, u32, const void **out)
{
	CHECK(path[0] == 'a' && path[1] == '.' && !path[5], "picture: the path");
	return path[2] != 'p' ? -1 : (s_pictureObjects++, *out = &s_pictureObject, 0);
}
static int PictureFrame(void *, u32, const void **out) { return s_pictureObjects++, *out = &s_pictureObject, 0; }
static int PictureSize(void *, u32 *width, u32 *height) { return *width = s_pictureWidth, *height = s_pictureHeight, 0; }
static int PictureCopy(void *, const void *, u32 stride, u32 size, u8 *out)
{
	CHECK(stride == s_pictureWidth * 4 && size == stride * s_pictureHeight, "picture: stride");
	return memcpy(out, s_noise, size), 0;
}
extern "C" int CoCreateInstance(const GUID &, void *, unsigned int, const GUID &, void **out) { return s_pictureObjects++, *out = &s_factoryObject, 0; }
extern "C" int WICConvertBitmapSource(const GUID &, void *, void **out) { return s_pictureObjects++, *out = &s_pictureObject, 0; }
extern "C" int mbstowcs_s(size_t *converted, wchar_t *out, size_t, const char *in, size_t)
{
	for (*converted = 0; (out[*converted] = (wchar_t)in[*converted]); ++*converted)
		;
	return 0;
}
static void PictureTest()
{
	for (u32 i = 0; i < 16; i++)
		s_pictureMethods[i] = s_factoryMethods[i] = (const void *)Nothing;
	s_pictureMethods[UNK_Release] = s_factoryMethods[UNK_Release] = (const void *)PictureRelease;
	s_factoryMethods[WICFACTORY_CreateDecoderFromFilename] = (const void *)PictureOpen;
	s_pictureMethods[WICDECODER_GetFrame] = (const void *)PictureFrame;
	s_pictureMethods[WICSOURCE_GetSize] = (const void *)PictureSize;
	s_pictureMethods[WICSOURCE_CopyPixels] = (const void *)PictureCopy;
	Noise();
	s_pictureWidth = 33, s_pictureHeight = 21;
	void *view = Gfx_LoadTextureFromPng("a.png");
	GfxTextureObject *texture = TextureBehind(view);
	CHECK(texture && texture->references == 1 && !s_pictureObjects && texture->image.format == VK_FORMAT_B8G8R8A8_UNORM, "picture: %s", gfxVk.error);
	if (texture)
		CheckLevel("a picture", texture, 0, 0, s_noise, 33 * 21 * 4);
	GfxObject_Release((GfxObject *)view);
	CHECK(!Gfx_LoadTextureFromPng("a.gif") && !s_pictureObjects, "picture: one that can't be read");
	s_pictureWidth = 0;
	CHECK(!Gfx_LoadTextureFromPng("a.png") && !s_pictureObjects, "picture: without a size");
}

// ---- a model from a file ------------------------------------------------------------------------------------------
static void CheckBuffer(const char *what, void *pointer, const void *want, u32 size)
{
	GfxBufferObject *buffer = GfxObject_As<GfxBufferObject>(pointer);
	CHECK(buffer && buffer->size == size, "model: %s: %s", what, gfxVk.error);
	if (!buffer)
		return;
	s_context->device.EndPass();
	const VkBufferCopy copy = {0, 0, size};
	vk.CmdCopyBuffer(s_context->device.Commands(), GfxBufferObject_Use(buffer)->buffer, s_readback.buffer, 1, &copy);
	s_context->EndFrame();
	vk.DeviceWaitIdle(gfxVk.device);
	CHECK(!memcmp(s_readback.allocation.mapped, want, size), "model: %s differ", what);
	s_context->BeginFrame();
}
static void ModelTest()
{
	enum { COUNT = 6, FIRST = 7 * 5 * 4, SECOND = 3 * 9 * 4, FILE_SIZE = 0x28 + COUNT * 0x20 + 8 + FIRST + 8 + SECOND };
	static u8 bytes[FILE_SIZE + 16];
	Noise();
	memcpy(bytes, s_noise, FILE_SIZE);
	UgcModelFile *file = (UgcModelFile *)bytes;
	file->magic = capture::UGC_MODEL_MAGIC, file->version = capture::UGC_MODEL_VERSION, file->vertexCount = COUNT;
	for (int i = 0; i < 6; i++)
		file->bounds[i] = (float)i;
	for (int i = 0; i < COUNT; i++)
		file->vertices[i].binormalSign = i % 2 ? -1.0f : 1.0f;
	u8 *first = bytes + 0x28 + COUNT * 0x20, *second = first + 8 + FIRST;
	((u32 *)first)[0] = 7, ((u32 *)first)[1] = 5, ((u32 *)second)[0] = 3, ((u32 *)second)[1] = 9;
	static char model[0x100], lod[0x80], surface[8], buffers[0x50], material[0x300];
	static GfxImage images[2];
	static GfxImage *imageList[1] = {images};
	static char *materialList[1] = {material};
	static char **materials[2] = {nullptr, materialList};
	*(void **)(model + 0x88) = lod, *(void **)(model + 0xC8) = materials;
	*(void **)(lod + 0x68) = surface, *(void **)(lod + 0x70) = buffers;
	*(void **)(material + 0x280) = imageList;
	for (int size = 0; size < FILE_SIZE; size += size > 0x20 && size < FILE_SIZE - 8 ? 7 : 1)
		sub_14241BB40(model, file, (u32)size);
	file->vertexCount = 0x10000000;
	sub_14241BB40(model, file, FILE_SIZE);
	file->vertexCount = COUNT;
	((u32 *)second)[0] = 0x40000000;
	sub_14241BB40(model, file, FILE_SIZE);
	((u32 *)second)[0] = 3;
	CHECK(!images[0].texture && !*(u32 *)surface && !*(void **)(buffers + 0x30), "model: a file that breaks off was used");
	sub_14241BB40(model, file, FILE_SIZE);
	CHECK(TextureBehind(images[0].texture)->image.format == VK_FORMAT_R8G8B8A8_UNORM, "model: the textures' format");
	CHECK(images[0].texture && images[1].texture && !memcmp(model + 0xF4, bytes + 12, 24) && ((u16 *)surface)[2] == COUNT && ((u16 *)surface)[3] == COUNT / 3,
		"model: %s", gfxVk.error);
	CheckLevel("a model's second texture", TextureBehind(images[0].texture), 0, 0, second + 8, SECOND);
	CheckLevel("a model's first texture", TextureBehind(images[1].texture), 0, 0, first + 8, FIRST);
	float positions[COUNT][3];
	u32 packed[COUNT][4];
	u8 blends[COUNT * 12] = {};
	u16 indices[COUNT];
	for (u32 i = 0; i < COUNT; i++)
	{
		memcpy(positions[i], file->vertices[i].position, 12), memcpy(packed[i], file->vertices[i].packed, 16);
		packed[i][3] |= i % 2 ? 0 : 0xC0000000, blends[i * 12] = 0xFF, indices[i] = (u16)i;
	}
	CheckBuffer("the positions", *(void **)(buffers + 0x30), positions, sizeof(positions));
	CheckBuffer("the rest of the vertices", *(void **)(buffers + 0x38), packed, sizeof(packed));
	CheckBuffer("the blend weights", *(void **)(buffers + 0x40), blends, sizeof(blends));
	CheckBuffer("the indices", *(void **)(buffers + 0x48), indices, sizeof(indices));
	for (int i = 0; i < 4; i++)
		GfxObject_Release(*(GfxObject **)(buffers + 0x30 + i * 8));
	GfxObject_Release((GfxObject *)images[0].texture), GfxObject_Release((GfxObject *)images[1].texture);
}

// ---- the settings ------------------------------------------------------------------------------------------------
static dvar_t s_settings[16];
const dvar_t *r_maxFrameLatency = &s_settings[1], *unk_1486BF710 = &s_settings[2], *unk_1486BF4D0 = &s_settings[3], *unk_1486BEEC0 = &s_settings[4],
	*unk_1486BF1C8 = &s_settings[5], *unk_1486BF220 = &s_settings[6],
	*unk_1486BF310 = &s_settings[10], *dvar_F16300C0 = &s_settings[11], *dvar_DC4A3483 = &s_settings[12],
	*r_forceLod = &s_settings[13];
bool unk_14FEB3B6D, dx_afrIndexRepeated, unk_1486EFA80, unk_1486EFA81;
unsigned int unk_1546836B0, unk_1546790BC, unk_15465FC60;
HANDLE unk_1598046E8;
int unk_1486EFA84;
unsigned long long s_mainThreadId;
int dx_remoteScreenUpdateNesting;
static bool s_wasNested;
void R_EndRemoteScreenUpdate() { s_wasNested = true, dx_remoteScreenUpdateNesting--, Log("end;"); }
void R_BeginRemoteScreenUpdate() { s_wasNested = false, dx_remoteScreenUpdateNesting++, Log("begin;"); }
unsigned long long t_currentThreadId = 1;
DWORD GetCurrentThreadId() { return 1; }
void sub_141DCCEF0(bool *runs) { Log("stop %d;", *runs), *runs = false; }
void sub_1414DA910(int type, void (*callback)(void *, void *), void *data, int) { Log("assets %d %d %u %u;", type, callback == sub_141DA4FF0, ((u32 *)data)[0], ((u32 *)data)[1]); }
void sub_141DA4FF0(void *, void *) {}
void sub_141E08740(int what) { Log("8740 %d;", what); }
void sub_141D63660() { Log("3660;"); }
void sub_141DD1F90() { Log("1F90;"); }
void sub_141DD1DB0(unsigned int a, unsigned int b) { Log("1DB0 %u %u;", a, b); }
void sub_141DC8770(unsigned int i, unsigned int width, unsigned int height) { Log("8770 %u %u %u;", i, width, height); }
void sub_141DCAC80() { if (dx_remoteScreenUpdateNesting || s_wasNested) Log("idle;"); }
int sub_14238CB50(int, void **) { return 0; }
bool sub_141DC5A10(const void *, const void *) { return false; }
void sub_141DC5C00(void **, void **, long long, bool (*)(const void *, const void *)) {}
static void SettingsTest(GfxContext *context)
{
	MakeDirect3D();
	static GfxRenderTarget kept[ALL_TARGETS];
	memcpy(kept, s_targets, sizeof(kept));
	const dvar_t *const others[] = {r_texFilterQuality, unk_1486BF690, unk_1486BF7A8, unk_1486BF6F8, unk_1486BF190, unk_1486BF5A0, unk_1486BF848};
	char *const world = unk_1486EFDA0;
	unk_1486EFDA0 = nullptr;
	unk_1486BF190 = &s_settings[7], unk_1486BF5A0 = &s_settings[8], unk_1486BF848 = &s_settings[9];
	r_texFilterQuality = &s_settings[0], unk_1486BF690 = unk_1486BF7A8 = unk_1486BF6F8 = &s_settings[14];
	static void *noDepth[1];
	for (int which = -1; which < 16; which++)
	{
		char logs[2][sizeof(s_log)];
		bool results[2];
		void *objects[2] = {};
		for (int vulkan = 0; vulkan < 2; vulkan++)
		{
			UseVulkan(vulkan);
			dx_device = vulkan ? (void *)context : (void *)&s_nullObject;
			dx_context = vulkan ? (void *)context : (void *)&s_nullObject;
			memset(s_targets, 0, sizeof(s_targets));
			s_targets[RENDER_TARGET_BACK_BUFFER].resolutions[0].depthViews = noDepth;
			s_targets[10].resolutions[2].width = 640, s_targets[10].resolutions[2].height = 360;
			for (int i = 0; i < 16; i++)
			{
				s_settings[i].type = DVAR_TYPE_INT;
				s_settings[i].name = 5;
				s_settings[i].current.integer = 5;
				s_settings[i].latched.integer = i == which || which == 15 ? 7 : 5;
			}
			void *samplers[2] = {dx_samplerStates[1], dx_samplerStates[2]};
			dx_samplerStates[1] = dx_samplerStates[2] = nullptr;
			if (vulkan)
			{
				GfxTextureObject *texture = MakeTexture(VK_FORMAT_R8G8B8A8_UNORM, 4, 1, 0, nullptr);
				unk_14FEB3190[7].image.texture = ViewOf(texture);
				GfxObject_AddRef(texture);  // to see that the view goes
				GfxObject_Release(texture);
				objects[1] = texture;
			}
			s_log[0] = 0;
			results[vulkan] = sub_141DCC390();
			strcpy(logs[vulkan], s_log);
			if (vulkan)
			{
				CHECK(!unk_14FEB3190[7].image.texture == results[1], "settings: %d: a texture that was to go", which);
				if (unk_14FEB3190[7].image.texture)
					GfxObject_Release((GfxObject *)unk_14FEB3190[7].image.texture);
				CHECK(((GfxObject *)objects[1])->references == 1, "settings: %d: references", which);
				GfxObject_Release((GfxObject *)objects[1]);
				unk_14FEB3190[7].image.texture = nullptr;
			}
			dx_samplerStates[1] = samplers[0], dx_samplerStates[2] = samplers[1];
		}
		CHECK(results[0] == results[1] && !strcmp(logs[0], logs[1]), "settings: %d:\n  original %s\n  Vulkan   %s", which, logs[0], logs[1]);
		CHECK(results[0] == (which >= 3 && which != 13), "settings: %d gives %d", which, results[0]);
	}
	r_texFilterQuality = others[0], unk_1486BF690 = others[1], unk_1486BF7A8 = others[2], unk_1486BF6F8 = others[3];
	unk_1486BF190 = others[4], unk_1486BF5A0 = others[5], unk_1486BF848 = others[6], unk_1486EFDA0 = world;
	memcpy(s_targets, kept, sizeof(kept));
	UseVulkan(true);
	dx_device = dx_context = context;
}

// ---- glass ---------------------------------------------------------------------------------------------------------
glass::Arena unk_1494B2C88, unk_1494B2CA0;
char unk_14A8EABE0[0xF9760 * 2];
const char *unk_1486B2BB8;
int unk_15A3FA4C4, unk_15A3FA4F4, unk_15A3FA500, unk_15A3FA4A0, unk_15A3FA4E8, unk_15A3FA494;
void sub_142661F10(glass::RangeAllocator *, void *, int size, void *, unsigned int count) { Log("ranges %d %u;", size, count); }
void GlassRenderer_Reset(GlassRenderer *) { Log("reset;"); }
static dvar_t s_glassDvar;
const dvar_t *Dvar_RegisterInt(unsigned int, const char *, int, int, int, unsigned int, const char *, bool) { return &s_glassDvar; }
const dvar_t *Dvar_RegisterFloat(unsigned int, const char *, float, float, float, unsigned int, const char *, bool) { return &s_glassDvar; }
const dvar_t *Dvar_RegisterBool(unsigned int, const char *, bool, unsigned int, const char *, bool) { return &s_glassDvar; }
static void GlassTest(GfxContext *context)
{
	static struct alignas(16) Room { char renderer[0x8400], memory[0x18000], pixels[0x8000]; } room, first;
	static float world[0x300 / 4];
	for (int i = 0; i < 3; i++)
		world[0x2C0 / 4 + i] = -1000, world[0x2CC / 4 + i] = 1000;
	unk_1486B2BB8 = (const char *)world;
	Glasses glasses = {};
	glasses.groupCount = 3, glasses.shardCount = 7, glasses.physicsCount = 2, glasses.heapSize = 0x400, glasses.outlineCount = 9, glasses.blockCount = 5;
	glasses.vertexCount = 60, glasses.indexCount = 90;
	char logs[2][sizeof(s_log)];
	GfxMeshData meshes[2][2];
	GfxBuffer states[2][3];
	for (int vulkan = 0; vulkan < 2; vulkan++)
	{
		UseVulkan(vulkan);
		dx_device = vulkan ? (void *)context : (void *)&s_deviceObject;
		dx_context = vulkan ? (void *)context : (void *)&s_nullObject;
		memset(&room, 0x5C, sizeof(room));
		unk_1494B2C88 = {room.memory, sizeof(room.memory), 0}, unk_1494B2CA0 = {room.pixels, sizeof(room.pixels), 0};
		s_log[0] = 0;
		GlassRenderer *renderer = (GlassRenderer *)room.renderer;
		CHECK(GlassRenderer_Construct(renderer, &glasses) == renderer, "glass: the renderer");
		strcpy(logs[vulkan], s_log);
		memcpy(states[vulkan], renderer->shardStateBuffers, sizeof(states[0]));
		for (GfxBuffer &buffer : renderer->shardStateBuffers)
			buffer.buffer = buffer.view = nullptr;
		for (int i = 0; i < 2; i++)
			meshes[vulkan][i] = *(GfxMeshData *)(unk_14A8EABE0 + i * 0xF9760);
		if (!vulkan)
			memcpy(&first, &room, sizeof(room));
	}
	CHECK(!memcmp(&first, &room, sizeof(room)) && !strcmp(logs[0], logs[1]), "glass: the renderer or its memory differs");
	for (int i = 0; i < 3; i++)
	{
		const GfxBufferObject *buffer = GfxObject_As<GfxBufferObject>(states[1][i].buffer);
		const GfxViewObject *view = GfxObject_As<GfxViewObject>(states[1][i].view);
		CHECK(buffer && buffer->dynamic && buffer->size == 7 * 0x30 && view && view->resource == buffer && view->view.range == buffer->size, "glass: buffer %d", i);
		GfxObject_Release((GfxObject *)states[1][i].view), GfxObject_Release((GfxObject *)states[1][i].buffer);
	}
	for (GfxMeshData &mesh : meshes[1])
	{
		const GfxBufferObject *ib = GfxObject_As<GfxBufferObject>(mesh.ib), *vb = GfxObject_As<GfxBufferObject>(mesh.vb.buffer);
		CHECK(ib && ib->dynamic && ib->size == 180 && vb && vb->dynamic && vb->size == 60 * 32 && mesh.vb.total == 60 * 32, "glass: a mesh");
		GfxObject_Release((GfxObject *)mesh.ib), GfxObject_Release((GfxObject *)mesh.vb.buffer);
	}
}

static void CaptureTest(GfxContext *context)
{
	s_context = context;
	VideoTest(context);
	ScreenshotTest(context);
	ThumbnailTest();
	PictureTest();
	ModelTest();
	SettingsTest(context);
	GlassTest(context);
}
