// gfx_d3d/r_image.h (reconstructed: only what reconstructed code uses so far)
//
// Images: a texture's shader views and what it was made from. Names from the PS4 builds (GfxImage, Image_*); the PC
// layout from how the Store build's functions use it.
#pragma once

#include <stddef.h>

enum MapType : unsigned char
{
	MAPTYPE_NONE = 0,
	MAPTYPE_2D = 1,
	MAPTYPE_2D_ARRAY = 2,
	MAPTYPE_3D = 3,
	MAPTYPE_CUBE = 4,
	MAPTYPE_CUBE_ARRAY = 5,
};

// The flags the creation functions take. Names descriptive: by what each does.
enum ImageCreateFlags : unsigned int
{
	IMAGE_NO_MIPMAPS = 0x2,
	IMAGE_CUBE = 0x4,
	IMAGE_3D = 0x8,
	IMAGE_ARRAY = 0x200,
	IMAGE_RENDER_TARGET = 0x20000,       // a render target or depth-stencil, by the format, and read-write
	IMAGE_DYNAMIC = 0x100000,
	IMAGE_READ_WRITE = 0x200000,
	IMAGE_TYPELESS = 0x400000,           // the texture is made typeless, the view keeps the format
	IMAGE_KEEP_HEADER = 0x1000000,       // the image's size and type fields are not written
	IMAGE_NO_GPU_TRANSFER = 0x2000000,   // several GPUs: not kept in step between them
};

struct GfxImage
{
	unsigned char streamedParts[0xA0];
	unsigned char streamedPartCount;  // +0xA0
	unsigned char semantic;
	unsigned char mapType;            // +0xA2 (MapType)
	unsigned char category;
	unsigned char useFallback;
	void *texture;                    // +0xA8 ID3D11ShaderResourceView
	void *fallbackTexture;            // +0xB0 the same, of the small copy kept while the image streams
	unsigned int flags;               // +0xB8
	unsigned char unknownBC[8];
	unsigned short width;             // +0xC4
	unsigned short height;
	unsigned short depth;             // +0xC8 or how many slices or cubes an array has
	int alignment;                    // +0xCC
	unsigned char levelCount;         // +0xD0
	unsigned char fallbackLevel;      // +0xD1 the mip level the fallback is
	unsigned char streaming;
	unsigned char *pixels;            // +0xD8
	unsigned char *fallbackPixels;    // +0xE0
	unsigned int totalSize;
	unsigned int fallbackSize;
	int format;                       // +0xF0 DXGI_FORMAT
	const char *name;                 // +0xF8
	unsigned int hash;                // +0x100
};
static_assert(offsetof(GfxImage, mapType) == 0xA2 && offsetof(GfxImage, texture) == 0xA8 &&
              offsetof(GfxImage, width) == 0xC4 && offsetof(GfxImage, levelCount) == 0xD0 &&
              offsetof(GfxImage, pixels) == 0xD8 && offsetof(GfxImage, format) == 0xF0 &&
              offsetof(GfxImage, name) == 0xF8 && sizeof(GfxImage) == 0x108, "GfxImage layout");

struct D3D11_TEXTURE2D_DESC;
struct D3D11_SUBRESOURCE_DATA;

// gfx_d3d/r_image.cpp
void R_CreateTexture2DEx(const D3D11_TEXTURE2D_DESC *desc, const D3D11_SUBRESOURCE_DATA *init, void **texture,
                         int amdTransfer);                                                                 // 141DA8B40
void Image_Release(GfxImage *image);                                                                       // 141DA5070
bool sub_141DA50E0(GfxImage *image);
void sub_141DA5310(void *resource, unsigned char tracked);
void sub_141DA5490();
void *sub_141DA5840(int width, int height, unsigned int arraySize, unsigned int levelCount, unsigned int flags,
                    int format, const D3D11_SUBRESOURCE_DATA *init);
void Image_Create2DTextureArray(GfxImage *image, unsigned int width, unsigned int height, unsigned int arraySize,
                                unsigned int levelCount, unsigned int flags, int format,
                                const D3D11_SUBRESOURCE_DATA *init);                                       // 141DA59F0
void Image_Create3DTexture(GfxImage *image, unsigned int width, unsigned int height, unsigned int depth,
                           unsigned int levelCount, unsigned int flags, int format,
                           const D3D11_SUBRESOURCE_DATA *init);                                            // 141DA5C70
void Image_CreateCubeTexture(GfxImage *image, unsigned int size, unsigned int levelCount, unsigned int flags,
                             int format, const D3D11_SUBRESOURCE_DATA *init);                              // 141DA5E70
void Image_CreateCubeTextureArray(GfxImage *image, unsigned int size, unsigned int levelCount, unsigned int cubeCount,
                                  unsigned int flags, int format, const D3D11_SUBRESOURCE_DATA *init);     // 141DA5F90
void sub_141DA6290(GfxImage *image);
bool sub_141DA60E0(GfxImage *image, const GfxImage *from);
void sub_141D6F000(GfxImage *image, int step, void *view, void *newLevel);
// A cube array whose texture comes and goes with its pixels
struct GfxStreamedPixels
{
	char unknown00[0x38];
	unsigned char *pixels;
};
struct GfxStreamedCubes
{
	const GfxStreamedPixels *data;
	GfxImage *image;
};
void sub_141D6F310(const GfxStreamedCubes *streamed, unsigned char loaded);
int sub_141DA6E80(const GfxImage *image, unsigned int level, int face);  // where in the pixels one is
// A row's bytes; and what a format is stored in blocks of
int sub_141DA6D40(int width, unsigned int unused, int format, unsigned int *blockWidth, unsigned int *blockHeight);
extern const struct dvar_t *unk_1486BF5C8;                               // the first mip level streamed cubes are loaded from
void sub_141DA7180(void *unused, GfxImage *image, int x, int y, int firstSlice, GfxImage *from, int firstLevel, int unused1,
                   int unused2, int unused3, int width, int height, int sliceCount, int levelCount);
extern char unk_144F55D60[0xC60000];  // memory whose addresses stand in for textures that are not the image's to release
void sub_141DEBAB0(void **view, const void *pixels, int width, int height, int rowPitch, int format);

// Not rebuilt yet
int sub_141DA55F0(int format, unsigned int flags);  // the format the texture is made with: typeless for depth, sRGB, ...
int sub_141DA69E0(int format);                      // a format's typeless form
int sub_141DA6B30(int format, unsigned int width, unsigned int height, unsigned int depth);  // bytes
void Image_Setup(GfxImage *image, unsigned int width, unsigned int height, unsigned int depth, unsigned int levelCount,
                 unsigned int flags, int format);                                                          // 141DA7020

enum { DELAYED_RELEASE_COUNT = 0x1FF6 };

// A view waiting to be released
struct DelayedRelease
{
	unsigned int frame;     // the frame it was queued in
	unsigned char tracked;  // drop its record in the memory statistics too
	void *resource;
};

// The queue: a ring. The head is the oldest entry, null when the queue is empty; the tail is where the next one goes.
extern DelayedRelease *unk_1431422C0;  // head
extern DelayedRelease *unk_1431422C8;  // tail
extern DelayedRelease unk_1431422D0[DELAYED_RELEASE_COUNT];

inline DelayedRelease *NextDelayedRelease(DelayedRelease *entry)
{
	return entry + 1 == &unk_1431422D0[DELAYED_RELEASE_COUNT] ? unk_1431422D0 : entry + 1;
}
