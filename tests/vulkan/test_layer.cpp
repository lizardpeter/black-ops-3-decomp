// Tests of the Vulkan versions of the renderer's device-layer functions (enhanced/gfx_vk/layer_*.cpp), run by
// tests/vulkan/test_layer.py on this machine's Vulkan driver under the validation layer, without the game.
//
//   test_layer state <seed>     random calls, each made of the original's reconstruction (against a Direct3D that does
//                               nothing) and of the Vulkan version: after every call both render states must hold the same
//   test_layer create <seed>    random textures, buffers and render targets made both ways, against a Direct3D that remembers what
//                               it was asked for; then images made from pixels, read back
//   test_layer present <seed>   frames shown in a window: what reaches its images, sizes and V-Sync changing, a window that
//                               can't be drawn to, a lost GPU; the queries that say how far the GPU has got; a resize
//   test_layer start <number>   the renderer's start, on a Windows with the monitors of that number: the monitors and their modes, the
//                               device, the window, everything made before the first frame, both ways; then fullscreen in all
//                               its turns, and the end (layer_start.h)
//   test_layer draw <folder>    scenes drawn through the engine functions with materials put together here and shaders from
//                               <folder>, and checked by their pixels
//
// The engine functions are the reconstruction's own, compiled in. As in the game, the ones with a Vulkan version get a jump
// to it written over their first bytes when Vulkan is on, so calls between engine functions go where they do there.
#include <initializer_list>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <pthread.h>
#include <unistd.h>

#include "database/db_load.h"
#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_cmdbuf.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/r_fence.h"
#include "gfx_d3d/r_device.h"
#include "gfx_d3d/r_resource_desc.h"
#include "gfx_d3d/r_startup_bodies.h"
#include "gfx_d3d/r_videomode_bodies.h"
#include "win32/win_wndproc_bodies.h"
#include "gfx_d3d/rb_backend_bodies.h"
#include "effectscore/fx_lens_flares_manager.h"
#include "gfx_d3d/fx_compute_render.h"
#include "gfx_d3d/r_oit.h"
#include "gfx_d3d/rb_antialias.h"
#include "gfx_d3d/rb_draw3d.h"
#include "gfx_d3d/rb_lighting.h"
#include "gfx_d3d/rb_postfx.h"
#include "gfx_d3d/rb_sunshadow.h"
#include "gfx_d3d/r_capture.h"
#include "gfx_d3d/r_settings.h"
#include "glass/glass_renderer.h"
#define private public  // the test compares what the device was told
#include <pthread.h>
#include <semaphore.h>
#include "layer.h"
#include "r_latency.h"
#include "gfx_format.h"
#undef private
#include "qcommon/qcommon.h"
#include "universal/dvar.h"
#include "universal/sys_critsect.h"

static int s_failures;
#define CHECK(condition, ...) \
	do \
	{ \
		if (!(condition)) \
		{ \
			printf("FAIL %s:%d: ", __FILE__, __LINE__); \
			printf(__VA_ARGS__); \
			printf("\n"); \
			if (++s_failures > 20) \
				exit(1); \
		} \
	} while (0)

// ---- the rest of the engine, as far as these functions touch it -------------------------------------------------
enum
{
	TARGETS = 8,
	STATE_ROOM = 0x9000,
	FRONTEND_SIZE = 0xF9640,
};
enum { ALL_TARGETS = 0x6E };           // the first TARGETS are the state test's
static GfxRenderTarget s_targets[ALL_TARGETS];
void *gfx_renderTargetState = s_targets;
void *dx_device, *dx_context, *dx_backBuffer, *dx_swapChain;
void *dx_constantBuffers[12];
void *dx_samplerStates[0x4000];
int dx_vendor, dx_gpuCount = 1;
bool dx_nvapiInitialized;
void *unk_1486F0E68, *unk_1486F0E78;
extern const unsigned int s_constantBufferSize[12];
extern const bool s_constantBufferUsed[12];
const bool s_constantBufferUsed[12] = {false, true, false, true, false, false, false, false, true};
char unk_1484B11A0[STATE_INPUT_SIZE];
const dvar_t *unk_1486BEF30;
const unsigned int s_constantBufferSize[12] = {0, 3024, 944, 256, 144, 160, 1040, 240, 2016, 65520, 61152, 65472};
char unk_150013CC0[IMAGE_COUNT * IMAGE_SIZE];
GfxMeshData unk_148704980;
const char *unk_1486F0B78, *unk_1486F0B80, *unk_1486EFA98;
GfxImageWithRWTexture unk_15465FC80[2];
char unk_154896E7A, unk_1486F0DA7 = 1;
extern const unsigned char unk_142ED1490[];
const unsigned char unk_142ED1490[ALL_TARGETS] = {0, 1, 1, 1, 0, 1, 0, 1};
unsigned int unk_1430FACB0[8] = {~0u, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u};
unsigned int unk_1487D9AC0[8] = {~0u, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u};
extern const char *const unk_142ECCA30[];
const char *const unk_142ECCA30[12] = {"generic", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11"};
extern const char *const unk_142ED04C0[];
const char *const unk_142ED04C0[4] = {};
char unk_145BC9F60[16 * DRAW_OBJECT_SIZE];
GfxStateMap unk_154895110[64], unk_154893510[64], unk_154891910[64];
unsigned int unk_1546836B8, unk_1546836BC, unk_1546836B4;
extern const unsigned int unk_142ED1540[], unk_142ECC618[], unk_142ED1520[], unk_142ED1500[], unk_142ED1570[];
const unsigned int unk_142ED1540[12] = {}, unk_142ECC618[8] = {}, unk_142ED1520[8] = {}, unk_142ED1500[8] = {}, unk_142ED1570[4] = {};
char tess[TESS_VERTEX_COUNT + 16];
GfxVertexBufferState gfxBuf_dynamicVertexBuffer;
static int s_dvarRoom[0x100 / 4];     // as large as a dvar_t
#define s_dvar s_dvarRoom[0]
const dvar_t *unk_1486BF690 = (const dvar_t *)&s_dvar, *r_texFilterQuality = (const dvar_t *)&s_dvar;
extern const stream_source_info_t unk_142ECCAA0[12][10];
extern const stream_dest_info_t unk_142ECE690[];
// vertex type 0 is the quad meshes' vertex; type 1 lacks the texture coordinate
const stream_source_info_t unk_142ECCAA0[12][10] = {
	{{0, 0, {}, 0, 2, 0, {}}, {0, 0, {}, 16, 28, 1, {}}, {0, 0, {}, 20, 16, 2, {}}, {0, 0, {}, 28, 24, 3, {}}, {0xFF, 0, {}, 0, 0, 0, {}}},
	{{0, 0, {}, 0, 2, 0, {}}, {0xFF, 0, {}, 0, 0, 0, {}}},
	{{0xFF}}, {{0xFF}}, {{0xFF}}, {{0xFF}}, {{0xFF}}, {{0xFF}}, {{0xFF}}, {{0xFF}}, {{0xFF}}, {{0xFF}}};
const stream_dest_info_t unk_142ECE690[] = {{"POSITION", 0, {}}, {"COLOR", 1, {}}, {"TEXCOORD", 2, {}}, {"NORMAL", 3, {}}};
MaterialShaderProgramLoad *unk_147C79BA0, *unk_147C79498, *unk_147C78BD8, *unk_147C793D0, *unk_147C78A70, *unk_147C798C0, *unk_147C78CE0;
char *unk_147C79A68, *unk_147C799A8, *unk_147C79150, *unk_147C79080, *unk_147C78AC8, *unk_147C79A38, *unk_147C78D80, *unk_147C790D0;
void *unk_147C78B58, *unk_147C78AE8;
char *unk_14F93C388;
unsigned char unk_1486F0F5C;

bool Load_Stream(bool, const void *, int) { return true; }
static int s_vsync;
const dvar_t *r_vsync = (const dvar_t *)&s_vsync;
// a dvar here is a pointer to its value
static bool s_realClock;
static long long Nanoseconds()
{
	timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return now.tv_sec * 1000000000ll + now.tv_nsec;
}
BOOL QueryPerformanceCounter(LARGE_INTEGER *out) { out->QuadPart = s_realClock ? Nanoseconds() : 0x123456789; return 1; }
BOOL QueryPerformanceFrequency(LARGE_INTEGER *out) { out->QuadPart = 1000000000; return 1; }
static u32 s_paced;                       // waits before a frame, in the built-in low latency mode
void Com_SleepTicks(long long ticks)
{
	const timespec wait = {0, ticks};
	s_paced++;
	nanosleep(&wait, nullptr);
}
int Dvar_GetInt(const dvar_t *dvar) { return dvar ? *(const int *)dvar : 0; }
bool Dvar_GetBool(const dvar_t *dvar) { return Dvar_GetInt(dvar) != 0; }
static bool s_overlap;
int NvAPI_D3D11_BeginUAVOverlap(void *) { return s_overlap = true, 0; }
int NvAPI_D3D11_EndUAVOverlap(void *) { return s_overlap = false, 0; }
const char *sub_141DA7680(int) { return ""; }
void sub_141D6E5F0(void *, unsigned char) {}

// The memory statistics: what each side reported, without the pointers.
static u32 s_statistics, s_statisticsHash;
static void Report(int kind, const void *object, std::initializer_list<u32> values)
{
	s_statistics++;
	s_statisticsHash = (s_statisticsHash * 31 + (u32)kind) * 2 + (object != nullptr);
	for (u32 value : values)
		s_statisticsHash = s_statisticsHash * 31 + value;
}
int sub_141DD3730(void *object, int category)
{
	Report(0, object, {(u32)category});
	return 0;
}
void sub_141DD34C0(void *object, const void *desc, int category)
{
	const D3D11_BUFFER_DESC *d = (const D3D11_BUFFER_DESC *)desc;
	Report(1, object, {d->ByteWidth, d->Usage < 2, (u32)category});
}
void sub_141DD3220(void *object, const void *desc, int category)
{
	const D3D11_TEXTURE2D_DESC *d = (const D3D11_TEXTURE2D_DESC *)desc;
	Report(2, object, {d->Width, d->Height, d->MipLevels, d->ArraySize, d->Format, d->Usage < 2, (u32)category});
}
void sub_141DD3340(void *object, const void *desc)
{
	const D3D11_TEXTURE3D_DESC *d = (const D3D11_TEXTURE3D_DESC *)desc;
	Report(3, object, {d->Width, d->Height, d->Depth, d->MipLevels, d->Format, d->Usage < 2});
}
void sub_141DD35D0(void *object, int category) { Report(4, object, {(u32)category}); }

// The exe's helpers for formats, from their pseudocode: a format's typeless form, and its size (as this file's formats need).
int sub_141DA69E0(int format)
{
	switch (format)
	{
	case 2: case 3: return 1;
	case 10: case 11: return 9;
	case 0x10: return 0xF;
	case 0x18: case 0x1A: case 0x28: case 0x29: case 0x2A: case 0x43: return 0x27;
	case 0x1C: case 0x1D: case 0x1F: case 0x57: return 0x1B;
	case 0x22: case 0x23: case 0x25: return 0x21;
	case 0x31: case 0x33: return 0x30;
	case 0x36: case 0x37: case 0x38: case 0x39: return 0x35;
	case 0x3D: case 0x3E: return 0x3C;
	case 0x47: case 0x48: return 0x46;
	case 0x4A: return 0x49;
	case 0x4B: case 0x4E: case 0x62: case 0x63: return 0x61;
	case 0x4D: return 0x4C;
	case 0x50: return 0x4F;
	case 0x53: return 0x52;
	case 0x5F: case 0x60: return 0x5E;
	default: return 0;
	}
}
int sub_141DA55F0(int format, unsigned int flags)
{
	switch (format)
	{
	case 0x14: return 0x13;
	case 0x28: return 0x27;
	case 0x2D: return 0x2C;
	case 0x37: return 0x35;
	case 0x47: case 0x48: return 0x46;
	case 0x4A: case 0x4B: return 0x49;
	case 0x4D: case 0x4E: return 0x4C;
	case 0x50: return 0x4F;
	case 0x53: return 0x52;
	case 0x5F: case 0x60: return 0x5E;
	case 0x62: case 0x63: return 0x61;
	default: return flags & IMAGE_TYPELESS ? sub_141DA69E0(format) : format;
	}
}
int sub_141DA6B30(int format, unsigned int width, unsigned int height, unsigned int depth)
{
	const bool small = format >= 0x46 && format <= 0x48;
	if (small || (format >= 0x49 && format <= 0x63 && !(format >= 0x55 && format <= 0x5D)))
		return (int)(((width + 3) / 4) * ((height + 3) / 4) * depth * (small ? 8 : 16));
	const u32 size = format == 2 ? 16 : format == 10 || format == 11 ? 8 : format == 0x31 || format == 0x37 || format == 0x38 ? 2 : format == 0x3D ? 1 : 4;
	return (int)(width * height * depth * size);
}
void Image_Setup(GfxImage *image, unsigned int width, unsigned int height, unsigned int depth, unsigned int levelCount,
	unsigned int flags, int format)
{
	image->width = (unsigned short)width, image->height = (unsigned short)height, image->depth = (unsigned short)depth;
	image->flags = 0;
	image->alignment = 0x10;
	u32 most = 1;
	if (!(flags & IMAGE_NO_MIPMAPS))
		for (u32 size = 1; size < width || size < height || ((flags & IMAGE_3D) && size < depth); size *= 2)
			most++;
	const u32 levels = levelCount && levelCount < most ? levelCount : most;
	if ((flags & (IMAGE_CUBE | IMAGE_ARRAY)) == (IMAGE_CUBE | IMAGE_ARRAY))
		Image_CreateCubeTextureArray(image, width, levels, depth, flags, format, nullptr);
	else if (flags & IMAGE_CUBE)
		Image_CreateCubeTexture(image, width, levels, flags, format, nullptr);
	else if (flags & IMAGE_3D)
		Image_Create3DTexture(image, width, height, depth, levels, flags, format, nullptr);
	else
		Image_Create2DTextureArray(image, width, height, flags & IMAGE_ARRAY ? depth : 1, levels, flags, format, nullptr);
	image->format = format;
}
const dvar_t *unk_1486BF130 = (const dvar_t *)&s_dvar, *unk_1486BF0F8 = (const dvar_t *)&s_dvar;
unsigned int unk_1486BEE9C;
GfxBuffer unk_14A32C210, unk_14A32C240;
void *unk_14A32C238;
bool unk_143B1F343;
int vidConfig_displayWidth, vidConfig_displayHeight;
extern const GUID IID_ID3D11Texture2D;
const GUID IID_ID3D11Texture2D = {};
void sub_141DEFCE0(GfxStateMap *, GfxStateMap *, long long, GfxStateMapLess *) {}
ScopedCriticalSection *ScopedCriticalSection_Construct(ScopedCriticalSection *lock, int, ScopedCriticalSectionType) { return lock; }
void ScopedCriticalSection_Destruct(ScopedCriticalSection *) {}
void MatrixMultiply44(const float *, const float *, float *out) { memset(out, 0, 64); }
void MatrixInverse44(const float *in, float *out) { memcpy(out, in, 64); }
void sub_141DECF80(char *) {}
bool RB_GfxStateMap_BlendStateLess(const GfxStateMap &, const GfxStateMap &) { return false; }
bool RB_GfxStateMap_DepthStencilStateLess(const GfxStateMap &, const GfxStateMap &) { return false; }
bool RB_GfxStateMap_PrimitiveStateLess(const GfxStateMap &, const GfxStateMap &) { return false; }
void RB_Set2D(char *state) { *(int *)(state + STATE_VIEWPORT_X) = 1; }

static char *s_memory;                 // what _PMem_Alloc hands out (layer_start.h)

// ---- the window's side ------------------------------------------------------------------------------------------
void *unk_1486F0F18[GPU_FENCE_COUNT];
unsigned int unk_1486F0F58;
void *unk_148705520[6];
int vidConfig_sceneWidth, vidConfig_sceneHeight;
HWND dx_windowHwnd;
HANDLE sys_quitEvent;
bool dx_stereoActivated;
void (*dx_videoChangeCallback)(bool sizeChanged);
const dvar_t *r_backBufferCount = (const dvar_t *)&s_dvar;
int dx_monitorCount;
unsigned int dx_modeCount[DX_MAX_MONITORS];
DXGI_MODE_DESC *dx_modes[DX_MAX_MONITORS];
static int s_windowWidth, s_windowHeight, s_messages;
static char s_log[4096];
static void Log(const char *format, ...)
{
	const size_t length = strlen(s_log);
	va_list args;
	va_start(args, format);
	vsnprintf(s_log + length, sizeof(s_log) - length, format, args);
	va_end(args);
}
void sub_141DCA670() { Log("buffers;"); }
static void (*s_fillParms)(GfxWindowParms *parms);  // the start test's own
void sub_141DABB90(GfxWindowParms *parms)
{
	*parms = {};
	if (s_fillParms)
		return s_fillParms(parms);
	parms->displayWidth = s_windowWidth, parms->displayHeight = s_windowHeight;
	Log("parms, back buffer %d;", dx_backBuffer != nullptr);
}
void R_StoreWindowSettings(const GfxWindowParms *parms)
{
	vidConfig_displayWidth = parms->displayWidth, vidConfig_displayHeight = parms->displayHeight;
	vidConfig_sceneWidth = parms->displayWidth / 2, vidConfig_sceneHeight = parms->displayHeight / 2;
	Log("store;");
}
BOOL PeekMessageA(MSG *, HWND, UINT, UINT, UINT) { return s_messages > 0; }
BOOL GetMessageA(MSG *, HWND, UINT, UINT) { return --s_messages != 1; }  // the last but one is WM_QUIT
BOOL TranslateMessage(const MSG *) { Log("translate;"); return 1; }
long long DispatchMessageA(const MSG *) { Log("dispatch;"); return 0; }
BOOL SetEvent(HANDLE) { Log("quit;"); return 1; }
void sub_141DCDA90(int a, int b, int c, int d, bool e, bool f) { Log("targets %d %d %d %d %d %d;", a, b, c, d, e, f); }
void sub_141DB5010() { Log("5010;"); }
void sub_141DEBFA0() { Log("BFA0;"); }
void *Z_VirtualReserve(unsigned long long size)
{
	void *memory = malloc((size + 0xFFF) & ~0xFFFull);
	memset(memory, 0xEE, (size + 0xFFF) & ~0xFFFull);
	return memory;
}
void sub_1423BEAF0() { abort(); }
void sub_141DC9760(GfxMeshData *mesh, int indexCount, int vertCount, int vertSize)
{
	if (s_memory)  // the start: with memory and buffers, as the exe's
	{
		mesh->indices = (unsigned short *)_PMem_Alloc(indexCount * 2ull, 0x80, nullptr, 2);
		const D3D11_BUFFER_DESC indices = {(UINT)indexCount * 2, D3D11_USAGE_DYNAMIC, D3D11_BIND_INDEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
		const D3D11_BUFFER_DESC verts = {(UINT)(vertCount * vertSize), D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
		R_CreateBufferEx(&indices, nullptr, &mesh->ib, 0);
		R_CreateBufferEx(&verts, nullptr, &mesh->vb.buffer, 0);
	}
	mesh->indexCount = 0, mesh->totalIndexCount = (u32)indexCount, mesh->vertSize = vertSize, mesh->vb.total = vertCount * vertSize;
}

static u32 s_errors, s_errorHash;
void Com_Error_(const char *, int, errorParm_t code, const char *format, ...)
{
	char text[512];
	va_list args;
	va_start(args, format);
	vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	s_errors++;
	s_errorHash = s_errorHash * 31 + (u32)code;
	for (const char *c = text; *c; c++)
		s_errorHash = s_errorHash * 31 + (u8)*c;
}

// ---- pointing engine functions at their Vulkan versions, as the loader does -------------------------------------
struct Redirect
{
	u8 *from;
	const void *to;
	u8 original[14];
};
#define PORTED(X) \
	X(R_SetShaderTexture) X(R_SetBuffer) X(R_DispatchComputeShader) X(sub_141DED7F0) X(R_SetStateInternal) X(sub_141D4A790) \
	X(sub_141DEFC00) X(sub_141DECF50) X(sub_141DECF20) X(sub_141DEE430) X(sub_141DED680) X(RB_SetImageRenderTarget) \
	X(sub_141DEE310) X(sub_141DEE0A0) X(sub_141D4A9C0) X(R_FlushViewportAndScissorUnconditional) X(RB_SetRenderTarget) \
	X(RB_SetRenderTargetSlice) X(RB_SetRenderTargetCombo) X(R_SetPixelShaderUAVs) X(sub_141D45910) X(R_HW_CreateBlendState) \
	X(R_HW_CreateDepthStencilState) X(R_HW_CreateRasterizerState) X(R_ClearScreenInternal) X(sub_141DC7F90) X(sub_141DC8040) \
	X(R_UpdateVertexDecl) X(R_SetShaderPipeline) X(R_SetupDrawMethodArgs) X(R_FlushConstantBuffers) X(sub_141DF1D00) \
	X(sub_141DF0B10) X(sub_141DF0BB0) X(sub_141DF0C50) X(sub_141DF1F00) X(sub_141D4A500) X(R_SetConstantBuffer) \
	X(sub_141DC63A0) X(sub_141DC64A0) X(sub_141DC6570) X(sub_141DC65F0) X(R_SetQuadMesh) X(R_InitBatchedQuadMesh) \
	X(R_DrawQuadMesh) X(R_DrawBatchedQuadMesh) X(R_DrawTessTechnique) X(R_CreateBufferEx) X(R_CreateGfxBuffer) X(R_CreateRWTexture) \
	X(sub_141D7F210) X(sub_141D7EE20) X(R_CreateTexture2DEx) X(sub_141DA50E0) X(sub_141DA5840) X(Image_Create2DTextureArray) \
	X(Image_Create3DTexture) X(Image_CreateCubeTexture) X(Image_CreateCubeTextureArray) X(sub_141DA6290) X(sub_141DEBAB0) \
	X(sub_141DD2200) X(sub_141DD24F0) X(sub_141DD26A0) X(sub_141DD27B0) X(sub_141DF0CF0) X(sub_141D457F0) X(sub_141D452C0) \
	X(sub_141D45380) X(sub_141393620) X(sub_141361CA0) X(sub_141DC9850) X(FontCache_Init) X(sub_141DA7EB0) X(sub_141DAB5A0) \
	X(sub_141DC9950) X(R_InitLightingData) X(sub_141E07710) X(sub_141DA94D0) X(sub_141DA9270) X(sub_141DAC020) X(sub_1423F3CE0) X(sub_141DAC790) X(sub_141DAD310) \
	X(RB_EndTessSurface) X(sub_141D9C510) X(sub_141E0A690) X(sub_141D46E40) X(sub_141D469A0) X(sub_1414E03E0) X(RB_SetUIStencilState) X(sub_141D6F000) \
	X(sub_141DA7180) X(R_InitLightingTextures) X(R_InitLitFog) X(FxComputeRender_Init_Size) X(sub_141D46720) \
	X(sub_141D45D40) X(RB_DrawOcclusionQuerySprite) X(R_CodeImage_Create) X(sub_141D6F310) X(sub_1414A86A0) X(sub_141363B90) X(sub_141364C90) \
	X(RB_RenderVolumetricLights) X(RB_RenderDownsampledDepthForVolumetricsAfterOIT) X(RB_PrepareVolumetricLightingData) X(RB_ApplyVolumetricLights) \
	X(sub_141D7EC90) X(sub_141D7EDA0) X(RB_StandardDrawCommands) X(RB_SetForwardLightingConstants) X(RB_SetDeferredLightingConstants) X(RB_GpuCullLights) X(DrawMesh) \
	X(sub_141D62430) X(sub_141D6FB00) X(RB_SunShadowCacheUpdate) \
	X(RB_SetTexturesForDeferred) X(sub_141D5BF40) X(RB_DeferredLighting) X(RB_CreateVisionLutCS) \
	X(RB_FxFXAA) X(sub_141D636C0) X(sub_141D63D80) X(FxComputeRender_DispatchLmapGen) X(FxComputeRender_Dispatch) X(R_OIT_Apply) \
	X(sub_1426848D0) X(sub_142685220) X(sub_141DE80C0) X(sub_1423771C0) X(Gfx_LoadTextureFromPng) X(sub_14241BB40) X(sub_141DCC390) X(GlassRenderer_Construct)
#define X(name) {(u8 *)(void *)(::name), (const void *)(gfxvk::name), {}},
static Redirect s_redirects[] = {PORTED(X)};
#undef X

static void PrepareRedirects()
{
	const long page = sysconf(_SC_PAGESIZE);
	for (Redirect &r : s_redirects)
	{
		u8 *start = (u8 *)((unsigned long long)r.from & ~(unsigned long long)(page - 1));
		if (mprotect(start, (size_t)page * 2, PROT_READ | PROT_WRITE | PROT_EXEC))
			perror("mprotect"), exit(1);
		memcpy(r.original, r.from, sizeof(r.original));
	}
}

static void UseVulkan(bool vulkan)
{
	for (Redirect &r : s_redirects)
	{
		if (vulkan)
		{
			const u8 jump[6] = {0xFF, 0x25, 0, 0, 0, 0};
			memcpy(r.from, jump, 6);
			memcpy(r.from + 6, &r.to, 8);
		}
		else
		{
			memcpy(r.from, r.original, sizeof(r.original));
		}
		__builtin___clear_cache((char *)r.from, (char *)r.from + sizeof(r.original));
	}
}

// ---- a Direct3D that only remembers what is bound ----------------------------------------------------------------
struct Bound
{
	void *views[GFXVK_STAGES][64], *constants[GFXVK_STAGES][16], *samplers[GFXVK_STAGES][16], *shaders[GFXVK_STAGES];
	void *targets[8], *depth, *readWrite[8], *computeReadWrite[8];
	u32 targetCount;
	void *streams[16];
	u32 strides[16], offsets[16];
	void *indexBuffer, *layout, *blend, *depthStencil, *rasterizer;
	u32 stencilRef, topology;
	float viewport[6];
	int scissor[4];
	u32 draws, dispatches, clears;
	unsigned long long drawHash;
};
static Bound s_bound;
// the starting values given to read-write views' counters, in order
struct Counts
{
	u32 count, values[64];
	void Add(u32 value) { values[count++ % 64] = value; }
};
static Counts s_countsSet, s_countsFilled;
static u32 s_memoryBarriers;
static PFN_vkCmdFillBuffer s_fillBuffer;
static PFN_vkCmdPipelineBarrier2 s_pipelineBarrier;
static void VKAPI_PTR FillBuffer(VkCommandBuffer cmd, VkBuffer buffer, VkDeviceSize offset, VkDeviceSize size, u32 value)
{
	s_countsFilled.Add(value);
	s_fillBuffer(cmd, buffer, offset, size, value);
}
static PFN_vkCreateComputePipelines s_createCompute;
static PFN_vkCreateGraphicsPipelines s_createGraphics;
static VkResult VKAPI_PTR CreateCompute(VkDevice device, VkPipelineCache cache, u32 count, const VkComputePipelineCreateInfo *infos,
	const VkAllocationCallbacks *allocator, VkPipeline *pipelines)
{
	CHECK(cache && cache == gfxVk.pipelineCache, "a compute pipeline made without the cache");
	return s_createCompute(device, cache, count, infos, allocator, pipelines);
}
static VkResult VKAPI_PTR CreateGraphics(VkDevice device, VkPipelineCache cache, u32 count, const VkGraphicsPipelineCreateInfo *infos,
	const VkAllocationCallbacks *allocator, VkPipeline *pipelines)
{
	CHECK(cache && cache == gfxVk.pipelineCache, "a pipeline made without the cache");
	return s_createGraphics(device, cache, count, infos, allocator, pipelines);
}
static void VKAPI_PTR PipelineBarrier(VkCommandBuffer cmd, const VkDependencyInfo *dependency)
{
	s_memoryBarriers += dependency->memoryBarrierCount;
	s_pipelineBarrier(cmd, dependency);
}
static char s_mapped[4 << 20];

static long long Nothing() { return 0; }
static int MapNothing(const void *, void *, u32, u32, u32, D3D11_MAPPED_SUBRESOURCE *out)
{
	out->pData = s_mapped;
	return 0;
}
template <u32 Stage>
static void SetViews(const void *, u32 slot, u32 count, void *const *views)
{
	for (u32 i = 0; i < count; i++)
		s_bound.views[Stage][slot + i] = views[i];
}
template <u32 Stage>
static void SetConstantBuffers(const void *, u32 slot, u32 count, void *const *buffers)
{
	for (u32 i = 0; i < count; i++)
		s_bound.constants[Stage][slot + i] = buffers[i];
}
template <u32 Stage>
static void SetSamplers(const void *, u32 slot, u32 count, void *const *samplers)
{
	for (u32 i = 0; i < count; i++)
		s_bound.samplers[Stage][slot + i] = samplers[i];
}
// The first of the two to need a sampler makes it for both.
static int CreateSampler(const void *, const void *, void **out)
{
	CHECK(out >= dx_samplerStates && out < dx_samplerStates + 0x4000, "a sampler made elsewhere");
	*out = nullptr;
	gfxvk::sub_141D4A500((unsigned short)(out - dx_samplerStates));
	return 0;
}
template <u32 Stage>
static void SetShaderObject(const void *, void *shader, void *, u32)
{
	s_bound.shaders[Stage] = shader;
}
static void SetTargetsAndViews(const void *, u32 count, void *const *targets, void *depth, u32 first, u32 readWriteCount,
	void *const *readWrite, const u32 *counts)
{
	for (u32 i = 0; i < readWriteCount; i++)
		if (readWrite[i] && ((GfxViewObject *)readWrite[i])->view.counter && counts[i] != ~0u)
			s_countsSet.Add(counts[i]);
	for (u32 i = 0; i < 8; i++)
	{
		s_bound.targets[i] = i < count ? targets[i] : nullptr;
		s_bound.readWrite[i] = i >= first && i - first < readWriteCount ? readWrite[i - first] : nullptr;
	}
	s_bound.targetCount = count;
	s_bound.depth = depth;
}
static void SetTargetsOnly(const void *context, u32 count, void *const *targets, void *depth)
{
	SetTargetsAndViews(context, count, targets, depth, 0, 0, nullptr, nullptr);
}
static void SetVertexBuffers(const void *, u32 slot, u32 count, void *const *buffers, const u32 *strides, const u32 *offsets)
{
	for (u32 i = 0; i < count; i++)
	{
		s_bound.streams[slot + i] = buffers[i];
		s_bound.strides[slot + i] = strides[i];
		s_bound.offsets[slot + i] = offsets[i];
	}
}
static void SetIndices(const void *, void *buffer, u32, u32) { s_bound.indexBuffer = buffer; }
static void SetLayout(const void *, void *layout) { s_bound.layout = layout; }
static void SetPrimitives(const void *, u32 topology) { s_bound.topology = topology; }
static void SetBlend(const void *, void *state, const float *, u32) { s_bound.blend = state; }
static void SetDepthStencil(const void *, void *state, u32 reference) { s_bound.depthStencil = state, s_bound.stencilRef = reference; }
static void SetRasterizer(const void *, void *state) { s_bound.rasterizer = state; }
static void SetComputeReadWrite(const void *, u32 slot, u32 count, void *const *views, const u32 *counts)
{
	for (u32 i = 0; counts && i < count; i++)
		if (views[i] && ((GfxViewObject *)views[i])->view.counter && counts[i] != ~0u)
			s_countsSet.Add(counts[i]);
	for (u32 i = 0; i < count; i++)
		s_bound.computeReadWrite[slot + i] = views[i];
}
static void SetViewports(const void *, u32, const float *viewport) { memcpy(s_bound.viewport, viewport, sizeof(s_bound.viewport)); }
static void SetScissors(const void *, u32, const int *rect) { memcpy(s_bound.scissor, rect, sizeof(s_bound.scissor)); }
static const void *s_nullMethods[128];
static const void *s_nullObject = s_nullMethods;
static const void *s_deviceMethods[128];
static const void *s_deviceObject = s_deviceMethods;  // makes nothing

static void MakeDirect3D()
{
	for (u32 i = 0; i < 128; i++)
		s_nullMethods[i] = s_deviceMethods[i] = (const void *)Nothing;
	static const struct { D3D11ContextSlot slot; const void *method; } methods[] = {
		{CTX_Map, (const void *)MapNothing},
		{CTX_VSSetShaderResources, (const void *)SetViews<GFXVK_VS>}, {CTX_PSSetShaderResources, (const void *)SetViews<GFXVK_PS>},
		{CTX_DSSetShaderResources, (const void *)SetViews<GFXVK_DS>}, {CTX_CSSetShaderResources, (const void *)SetViews<GFXVK_CS>},
		{CTX_VSSetConstantBuffers, (const void *)SetConstantBuffers<GFXVK_VS>}, {CTX_PSSetConstantBuffers, (const void *)SetConstantBuffers<GFXVK_PS>},
		{CTX_GSSetConstantBuffers, (const void *)SetConstantBuffers<GFXVK_GS>}, {CTX_HSSetConstantBuffers, (const void *)SetConstantBuffers<GFXVK_HS>},
		{CTX_DSSetConstantBuffers, (const void *)SetConstantBuffers<GFXVK_DS>}, {CTX_CSSetConstantBuffers, (const void *)SetConstantBuffers<GFXVK_CS>},
		{CTX_VSSetSamplers, (const void *)SetSamplers<GFXVK_VS>}, {CTX_PSSetSamplers, (const void *)SetSamplers<GFXVK_PS>},
		{CTX_DSSetSamplers, (const void *)SetSamplers<GFXVK_DS>}, {CTX_CSSetSamplers, (const void *)SetSamplers<GFXVK_CS>},
		{CTX_VSSetShader, (const void *)SetShaderObject<GFXVK_VS>}, {CTX_PSSetShader, (const void *)SetShaderObject<GFXVK_PS>},
		{CTX_GSSetShader, (const void *)SetShaderObject<GFXVK_GS>}, {CTX_HSSetShader, (const void *)SetShaderObject<GFXVK_HS>},
		{CTX_DSSetShader, (const void *)SetShaderObject<GFXVK_DS>}, {CTX_CSSetShader, (const void *)SetShaderObject<GFXVK_CS>},
		{CTX_CSSetUnorderedAccessViews, (const void *)SetComputeReadWrite},
		{CTX_OMSetRenderTargets, (const void *)SetTargetsOnly}, {CTX_OMSetRenderTargetsAndUnorderedAccessViews, (const void *)SetTargetsAndViews},
		{CTX_IASetVertexBuffers, (const void *)SetVertexBuffers}, {CTX_IASetIndexBuffer, (const void *)SetIndices},
		{CTX_IASetInputLayout, (const void *)SetLayout}, {CTX_IASetPrimitiveTopology, (const void *)SetPrimitives},
		{CTX_OMSetBlendState, (const void *)SetBlend}, {CTX_OMSetDepthStencilState, (const void *)SetDepthStencil},
		{CTX_RSSetState, (const void *)SetRasterizer}, {CTX_RSSetViewports, (const void *)SetViewports},
		{CTX_RSSetScissorRects, (const void *)SetScissors},
	};
	for (const auto &m : methods)
		s_nullMethods[m.slot] = m.method;
	s_deviceMethods[DEV_CreateSamplerState] = (const void *)CreateSampler;
}

// What the Vulkan context has bound must be what Direct3D would have.
static void CompareBound(const char *what, const GfxContext *c)
{
	for (u32 stage = 0; stage < GFXVK_STAGES; stage++)
	{
		for (u32 slot = 0; slot < 64; slot++)
			CHECK(c->views[stage][slot] == s_bound.views[stage][slot], "%s: stage %u's t%u is %p, the original's %p", what, stage, slot,
				(void *)c->views[stage][slot], s_bound.views[stage][slot]);
		for (u32 slot = 0; slot < 16; slot++)
		{
			CHECK(c->constants[stage][slot] == s_bound.constants[stage][slot], "%s: stage %u's b%u differs", what, stage, slot);
			const GfxSamplerObject *sampler = (const GfxSamplerObject *)s_bound.samplers[stage][slot];
			CHECK(c->device.bindings[stage].samplers[slot] == (sampler ? sampler->sampler : VK_NULL_HANDLE), "%s: stage %u's s%u differs", what,
				stage, slot);
		}
		CHECK(c->device.shaders[stage] == (s_bound.shaders[stage] ? ((GfxShaderObject *)s_bound.shaders[stage])->shader : nullptr),
				"%s: stage %u's shader is %p, the original's %p", what, stage, (void *)c->device.shaders[stage], s_bound.shaders[stage]);
	}
	for (u32 i = 0; i < 8; i++)
	{
		CHECK(c->targets[i] == s_bound.targets[i], "%s: colour target %u differs", what, i);
		CHECK(c->device.color[i].view == (s_bound.targets[i] ? ((GfxTargetObject *)s_bound.targets[i])->target.view : VK_NULL_HANDLE),
			"%s: the device's colour target %u differs", what, i);
		CHECK(c->readWriteViews[GFXVK_PS][i] == s_bound.readWrite[i], "%s: the pixel shader's u%u differs", what, i);
		CHECK(c->readWriteViews[GFXVK_CS][i] == s_bound.computeReadWrite[i], "%s: the compute shader's u%u differs", what, i);
	}
	CHECK(c->depthTarget == s_bound.depth && c->device.colorCount == s_bound.targetCount, "%s: the depth target or target count differs", what);
	for (u32 i = 0; i < GFXCTX_STREAMS; i++)
	{
		const u32 stream = i == GFXCTX_INSTANCE_STREAM ? INSTANCE_STREAM : i;
		CHECK(c->streams[i] == s_bound.streams[stream] && c->streamOffsets[i] == s_bound.offsets[stream]
			&& c->streamStrides[i] == s_bound.strides[stream], "%s: vertex stream %u differs", what, stream);
	}
	CHECK(c->indexBuffer == s_bound.indexBuffer, "%s: the index buffer differs", what);
	const auto State = [](void *object) { return object ? ((GfxBlendObject *)object)->state : nullptr; };
	CHECK((const void *)c->device.vertexLayout == State(s_bound.layout), "%s: the vertex layout differs", what);
	CHECK((const void *)c->device.blend == State(s_bound.blend) && (const void *)c->device.depthStencil == State(s_bound.depthStencil)
		&& (const void *)c->device.rasterizer == State(s_bound.rasterizer) && c->device.stencilRef == s_bound.stencilRef,
		"%s: the render states differ", what);
	if (s_bound.topology)
		CHECK(c->device.topology == (s_bound.topology == 4 ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST : s_bound.topology == 5
			? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP : VK_PRIMITIVE_TOPOLOGY_PATCH_LIST), "%s: the topology differs", what);
	const float *v = s_bound.viewport;
	const VkViewport &w = c->device.viewport;
	CHECK(w.x == v[0] && w.y + w.height == v[1] && w.width == v[2] && w.height == -v[3] && w.minDepth == v[4] && w.maxDepth == v[5],
		"%s: the viewport is %g %g %g %g, the original's %g %g %g %g", what, w.x, w.y + w.height, w.width, -w.height, v[0], v[1], v[2], v[3]);
	const int *r = s_bound.scissor;
	const VkRect2D &q = c->device.scissor;
	const bool empty = r[2] <= r[0] || r[3] <= r[1];
	CHECK(empty ? !q.extent.width || !q.extent.height : q.offset.x == r[0] && q.offset.y == r[1]
		&& (int)q.extent.width == r[2] - r[0] && (int)q.extent.height == r[3] - r[1], "%s: the scissor differs", what);
}

// ---- resources ----------------------------------------------------------------------------------------------
static GfxTextureObject *MakeTexture(VkFormat format, u32 size, u32 layers, VkImageUsageFlags usage, const GfxVkPixels *pixels)
{
	GfxVkImageParms parms = {};
	parms.format = format;
	parms.width = parms.height = size;
	parms.depth = parms.mipLevels = 1;
	parms.arrayLayers = layers;
	parms.samples = VK_SAMPLE_COUNT_1_BIT;
	parms.usage = usage | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	GfxTextureObject *texture = GfxTextureObject_Create(&parms, pixels);
	CHECK(texture, "texture: %s", gfxVk.error);
	return texture;
}

static void *ViewOf(GfxTextureObject *texture, VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT)
{
	return GfxViewObject_CreateImage(texture, texture->image.format,
		texture->image.arrayLayers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D,
		texture->image.aspect & VK_IMAGE_ASPECT_DEPTH_BIT ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0,
		texture->image.arrayLayers, usage);
}

// A render target of the engine's: colours of RGBA8, a depth of D32 when asked for, `slices` of each.
static void MakeTarget(GfxRenderTarget *target, u32 surfaces, u32 size, u32 colors, u32 slices, bool depth)
{
	const VkImageUsageFlags usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_STORAGE_BIT;
	memset(target, 0, sizeof(*target));
	target->numColorRenderTargets = (unsigned short)colors;
	target->slices = (unsigned short)slices;
	target->isSceneSized = surfaces > 1;
	target->needsInitialClear = 1;
	for (u32 s = 0; s < surfaces; s++)
	{
		GfxResolutionParts *parts = &target->resolutions[s];
		parts->width = parts->height = (unsigned short)(size >> s);
		parts->depthViews = (void **)calloc(8, sizeof(void *));
		for (u32 i = 0; i < colors; i++)
		{
			GfxTextureObject *texture = MakeTexture(VK_FORMAT_R8G8B8A8_UNORM, size >> s, slices, usage, nullptr);
			parts->textures[RT_COLOR0 + i] = ViewOf(texture);
			parts->rwTextures[RT_COLOR0 + i] = ViewOf(texture, VK_IMAGE_USAGE_STORAGE_BIT);
			for (u32 slice = 0; slice < slices; slice++)
				parts->colorViews[i + slice] = GfxTargetObject_Create(texture, texture->image.format, 0, slice, 1);
			GfxObject_Release(texture);
		}
		if (depth)
		{
			GfxTextureObject *texture = MakeTexture(VK_FORMAT_D32_SFLOAT, size >> s, slices, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, nullptr);
			parts->textures[RT_DEPTH] = ViewOf(texture);
			for (u32 slice = 0; slice < slices; slice++)
				parts->depthViews[slice] = GfxTargetObject_Create(texture, texture->image.format, 0, slice, 1);
			GfxObject_Release(texture);
		}
	}
}

struct Vertices
{
	GfxMeshData mesh;
	unsigned short indices[0x400 * 6];
};
static void MakeMesh(Vertices *v, u32 quads)
{
	memset(v, 0, sizeof(*v));
	v->mesh.totalIndexCount = quads * 6;
	v->mesh.indices = v->indices;
	v->mesh.vertSize = sizeof(GfxQuadVertex);
	v->mesh.vb.total = (int)(quads * 4 * sizeof(GfxQuadVertex));
	v->mesh.ib = GfxBufferObject_Create(quads * 12, true, nullptr);
	v->mesh.vb.buffer = GfxBufferObject_Create((u32)v->mesh.vb.total, true, nullptr);
}

// ---- the same calls, both ways ------------------------------------------------------------------------------
static u64 s_random;
static u32 Random(u32 below)
{
	s_random = s_random * 6364136223846793005ull + 1442695040888963407ull;
	return (u32)(s_random >> 33) % below;
}

struct Side
{
	alignas(16) char state[STATE_ROOM];
	char constants[12][0x4000];
	unsigned long long cache[12][0x1000];
	GfxRenderTarget targets[TARGETS];
	GfxMeshData mesh;
	GfxVertexBufferState vb;
	GfxIndexBufferState ib;
	int result;
	u32 errors, errorHash;
};
static Side s_sides[2];
static char s_frontend[FRONTEND_SIZE];

static GfxContext *s_context;
GfxVkBuffer s_readback;

template <typename Call>
static void Both(const char *what, Call call)
{
	static GfxRenderTarget before[TARGETS];
	static GfxVertexBufferState vb;
	memcpy(before, s_targets, sizeof(before));
	vb = gfxBuf_dynamicVertexBuffer;
	const GfxIndexBufferState ib = unk_14A32C1E0;
	s_countsSet = s_countsFilled = {};
	for (int i = 0; i < 2; i++)
	{
		Side *side = &s_sides[i];
		memcpy(s_targets, before, sizeof(before));
		gfxBuf_dynamicVertexBuffer = vb;
		unk_14A32C1E0 = ib;
		s_errors = s_errorHash = 0;
		UseVulkan(i == 1);
		side->result = call(side->state);
		side->errors = s_errors;
		side->errorHash = s_errorHash;
		memcpy(side->targets, s_targets, sizeof(before));
		side->vb = gfxBuf_dynamicVertexBuffer;
		side->ib = unk_14A32C1E0;
	}
	UseVulkan(false);
	for (u32 at = 0; at < STATE_ROOM; at += 4)
	{
		if ((at & ~7u) == STATE_DEVICE || (at >= STATE_CONSTANT_DATA && at < STATE_CONSTANT_DATA + 12 * 8)
			|| (at >= STATE_CONSTANT_BUFFER_CACHE && at < STATE_CONSTANT_BUFFER_CACHE + 12 * 8))
			continue;
		const u32 binding = at - STATE_UAV_BINDINGS;  // a view's binding is a pointer, a byte and padding (left as it was on the stack)
		const u32 used = binding >= 8 * 16 || binding % 16 < 8 ? ~0u : binding % 16 == 8 ? 0xFF : 0;
		const u32 a = *(u32 *)(s_sides[0].state + at) & used, b = *(u32 *)(s_sides[1].state + at) & used;
		CHECK(a == b, "%s: state +%04X is %08X, the original's %08X", what, at, b, a);
		memcpy(s_sides[1].state + at, &a, 4);
	}
	CompareBound(what, s_context);
	CHECK(!memcmp(&s_countsSet, &s_countsFilled, sizeof(Counts)), "%s: counters' starting values differ", what);
	CHECK(!memcmp(s_sides[0].constants, s_sides[1].constants, sizeof(s_sides[0].constants)), "%s: constants differ", what);
	CHECK(!memcmp(s_sides[0].targets, s_sides[1].targets, sizeof(before)), "%s: render targets differ", what);
	CHECK(!memcmp(&s_sides[0].vb, &s_sides[1].vb, sizeof(vb)), "%s: the dynamic vertex buffer's use differs", what);
	CHECK(!memcmp(&s_sides[0].ib, &s_sides[1].ib, sizeof(ib)), "%s: the dynamic index buffer's use differs", what);
	CHECK(s_sides[0].result == s_sides[1].result, "%s: returned %d, the original %d", what, s_sides[1].result, s_sides[0].result);
	CHECK(s_sides[0].errors == s_sides[1].errors && s_sides[0].errorHash == s_sides[1].errorHash, "%s: errors differ", what);
}

struct Pipeline
{
	alignas(8) char bytes[TECHNIQUE_DRAW_METHOD_SIZE];
};
struct Technique
{
	alignas(8) char bytes[TECHNIQUE_STATE_MAP + 8];
};
struct Material
{
	alignas(8) char bytes[0x300];
	void *techniqueSet[16];
};
#define FIELD(object, offset) (*(void **)((object).bytes + (offset)))
#define FIELD32(object, offset) (*(unsigned int *)((object).bytes + (offset)))

static char s_litView[VIEW_LIT_TECHNIQUE + 8];
const char *unk_1486C3A80[0x10000];
// From its disassembly: the states are the technique's first, its second (flag of a draw) or its third (a decal's)
void sub_141DE9BE0(char *state, int second, int decal)
{
	const char *technique = *(const char *const *)(state + STATE_TECHNIQUE);
	const char *drawMethod = technique + TECHNIQUE_DRAW_METHODS + (u8)state[STATE_DRAW_METHOD_TYPE] * TECHNIQUE_DRAW_METHOD_SIZE;
	*(const char **)(state + STATE_PIPELINE) = drawMethod;
	const char *map = *(const char *const *)(technique + TECHNIQUE_STATE_MAP);
	R_SetStateInternal(state, *(void *const *)(map + 0x38), *(void *const *)(map + (decal ? 0x50 : second ? 0x48 : 0x40)),
		*(void *const *)(map + (!decal && second ? 0x60 : 0x58)), (u8)map[0x30]);
	R_SetShaderPipeline(state, drawMethod);
	R_SetupDrawMethodArgs(state, (u8)drawMethod[PIPELINE_ARGUMENT_COUNT], *(const MaterialShaderArgument *const *)(drawMethod + PIPELINE_ARGUMENTS));
}

static void Draw3DStateTest();  // layer_draw3d.h
static void Flares(const char *material, const GfxMeshData *mesh, u32 seed);  // layer_flares.h
static void LightingStateTest();  // layer_lighting.h
static void EffectsStateTest(); // layer_effects.h
static int StateTest(u64 seed)
{
	s_random = seed * 7919 + 1;
	MakeDirect3D();
	dx_context = &s_nullObject;
	dx_device = &s_deviceObject;
	GfxContext *context = s_context = GfxContext_Create();
	context->BeginFrame();

	MakeTarget(&s_targets[1], 1, 32, 1, 1, true);
	MakeTarget(&s_targets[2], 1, 64, 2, 1, true);
	MakeTarget(&s_targets[3], 1, 48, 1, 1, false);
	MakeTarget(&s_targets[4], 3, 128, 1, 1, true);
	MakeTarget(&s_targets[5], 1, 32, 1, 6, true);
	MakeTarget(&s_targets[6], 1, 16, 0, 1, true);
	MakeTarget(&s_targets[7], 2, 64, 4, 1, true);
	s_targets[0].resolutions[0].depthViews = (void **)calloc(8, sizeof(void *));

	enum { VIEWS = 24, IMAGES = 6 };
	static void *textures[VIEWS + 4];
	static GfxBuffer buffers[VIEWS];
	GfxTextureObject *texture = MakeTexture(VK_FORMAT_R8G8B8A8_UNORM, 4, 1, VK_IMAGE_USAGE_STORAGE_BIT, nullptr);
	for (u32 i = 0; i < VIEWS; i++)
	{
		textures[i] = i % 7 == 6 ? nullptr : ViewOf(texture);
		GfxBufferObject *buffer = GfxBufferObject_Create(64 + i * 16, i & 1, nullptr);
		buffers[i].buffer = buffer;
		buffers[i].view = i % 5 == 4 ? nullptr : GfxViewObject_CreateBuffer(buffer, VK_FORMAT_UNDEFINED, 0, 64, false);
		buffers[i].rwView = GfxViewObject_CreateBuffer(buffer, VK_FORMAT_UNDEFINED, 0, 64, true);
	}
	for (u32 i = 0; i < IMAGES; i++)
	{
		char *image = unk_150013CC0 + i * IMAGE_SIZE;
		GfxTextureObject *drawn = MakeTexture(VK_FORMAT_R8G8B8A8_UNORM, 8u << i, 1, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, nullptr);
		*(void **)(image + IMAGE_TEXTURE) = ViewOf(drawn);
		*(void **)(image + IMAGE_SECOND_TEXTURE) = ViewOf(drawn);
		image[IMAGE_USES_SECOND_TEXTURE] = (char)(i & 1);
		*(unsigned short *)(image + IMAGE_WIDTH) = *(unsigned short *)(image + IMAGE_HEIGHT) = (unsigned short)(8u << i);
		if (i != 3)
			*(void **)(image + IMAGE_TARGET_VIEW) = GfxTargetObject_Create(drawn, drawn->image.format, 0, 0, 1);
	}
	unk_1486EFA98 = unk_150013CC0;
	for (u32 i = 0; i < 2; i++)
		unk_15465FC80[i].view = ViewOf(texture);
	for (u32 i = 1; i < 0x4000; i += 5)
		dx_samplerStates[i] = nullptr;

	// materials, with everything an argument can name; the draws in this test have no shaders and are refused
	static Material materials[4];
	static Technique techniques[4];
	static Pipeline pipelines[6];
	static MaterialShaderArgument arguments[6][12];
	static char materialTextures[4][3 * MATERIAL_TEXTURE_SIZE], materialSamplers[4][24];
	static char materialConstants[6][0x50];
	static char decls[3][VERTEX_DECL_LAYOUTS + 12 * 8];
	static const char *names[16] = {"a shader"};
	static GfxStateMap stateMaps[4];
	GfxVkVertexLayout layout = {};
	for (u32 i = 0; i < 3; i++)
		for (u32 type = 0; type < 12; type++)
		{
			layout.streamCount = 1 + (i + type) % 4;
			*(void **)(decls[i] + VERTEX_DECL_LAYOUTS + type * 8) = (i + type) % 9 == 8 ? nullptr : GfxVertexLayoutObject_Get(&layout);
		}
	for (u32 i = 0; i < 6; i++)
	{
		*(void **)materialConstants[i] = buffers[i].buffer;
		*(u32 *)(materialConstants[i] + MATERIAL_CONSTANTS_SLOT) = 2 + i;
	}
	for (u32 i = 0; i < 6; i++)
	{
		Pipeline &p = pipelines[i];
		FIELD32(p, PIPELINE_TYPE) = i == 5 ? 9 : 1 + i % 4;
		FIELD(p, PIPELINE_VERTEX_DECL) = i == 4 ? nullptr : decls[i % 3];
		FIELD32(p, PIPELINE_TOPOLOGY) = i % 4 == 0 ? 4 : i % 4 == 1 ? 35 : 5;
		p.bytes[PIPELINE_CONSTANTS_VARIANT] = (char)(i & 1);
		for (u32 stage : {(u32)PIPELINE_VERTEX_SHADER, (u32)PIPELINE_PIXEL_SHADER, (u32)PIPELINE_GEOMETRY_SHADER,
			(u32)PIPELINE_TESSELLATED_VERTEX_SHADER, (u32)PIPELINE_HULL_SHADER, (u32)PIPELINE_DOMAIN_SHADER})
		{
			char *shader = (char *)calloc(1, 0x40);
			*(const char **)shader = names[0];
			if (stage != PIPELINE_VERTEX_SHADER && stage != PIPELINE_TESSELLATED_VERTEX_SHADER)
			{
				// a device shader to tell apart; without a vertex shader nothing is drawn with it
				static GfxVkShader made[64];
				static u32 count;
				GfxShaderObject *object = (GfxShaderObject *)calloc(1, sizeof(GfxShaderObject));
				object->methods = GfxQueryObject_Create()->methods;
				object->references = 1000;
				object->kind = GFXOBJ_SHADER;
				object->shader = &made[count++];
				*(void **)(shader + SHADER_OBJECT) = object;
			}
			FIELD(p, stage) = (stage / 8 + i) % 5 == 4 && stage != PIPELINE_VERTEX_SHADER && stage != PIPELINE_TESSELLATED_VERTEX_SHADER ? nullptr : shader;
		}
		static const u8 types[12] = {2, 2, 2, 3, 3, 4, 4, 4, 5, 5, 6, 6}, shaders[4] = {0, 1, 5, 6};
		p.bytes[PIPELINE_ARGUMENT_COUNT] = (char)(i == 3 ? 0 : 12 - i);
		FIELD(p, PIPELINE_ARGUMENTS) = arguments[i];
		for (u32 a = 0; a < 12; a++)
		{
			MaterialShaderArgument &arg = arguments[i][a];
			arg.type = types[a];
			arg.shader = shaders[(a + i) % 4];
			arg.dest = (unsigned short)(arg.type == 4 ? 16 * a : a);
			arg.value = arg.type == 2 || arg.type == 3 ? 100 + (a + i) % 4 : arg.type == 4 ? 1 + a : arg.type == 5 ? a + i : a % 3;
			if (arg.type == 4)
			{
				arg.pad04 = (unsigned int)(i % 2 ? 1 : 3) << 16;
				if (a == 7)
					arg.value = 0xD5u | 4u << 24;
			}
			if (i == 4 && a == 6)  // out of order: it and what follows are left out
			{
				arg.type = MTL_ARG_MATERIAL_TEXTURE;
				arg.value = 100;
			}
		}
	}
	for (u32 i = 0; i < 4; i++)
	{
		memcpy(techniques[i].bytes, &names[0], 8);
		for (u32 method = 0; method < 3; method++)
			memcpy(techniques[i].bytes + TECHNIQUE_DRAW_METHODS + method * TECHNIQUE_DRAW_METHOD_SIZE, pipelines[(i + method) % 5].bytes,
				TECHNIQUE_DRAW_METHOD_SIZE);
		for (u32 j = 0; j < 8; j++)
			stateMaps[i].blend[j] = Random(1u << 28);
		stateMaps[i].depth = Random(16);
		stateMaps[i].stencilFront = Random(1 << 13);
		stateMaps[i].flags = Random(64);
		stateMaps[i].stencilRef = (unsigned char)(i / 2);
		stateMaps[i].blendState = gfxvk::R_HW_CreateBlendState(&stateMaps[i]);
		stateMaps[i].depthStencilState = gfxvk::R_HW_CreateDepthStencilState(&stateMaps[i]);
		stateMaps[i].rasterizerState = gfxvk::R_HW_CreateRasterizerState(&stateMaps[i], i & 1);
		CHECK(stateMaps[i].blendState == gfxvk::R_HW_CreateBlendState(&stateMaps[i]), "the same blend state twice");
		FIELD(techniques[i], TECHNIQUE_STATE_MAP) = &stateMaps[i];
		Material &m = materials[i];
		FIELD(m, 0) = (void *)"a material";
		m.techniqueSet[2 + TECHNIQUE_UNLIT] = i == 3 ? nullptr : &techniques[i];
		m.techniqueSet[2 + TECHNIQUE_LIT] = i == 2 ? nullptr : &techniques[(i + 1) % 4];
		m.techniqueSet[2 + TECHNIQUE_LIT_OVERLAP] = i & 1 ? &techniques[(i + 2) % 4] : nullptr;
		m.techniqueSet[2 + TECHNIQUE_11] = i == 1 ? &techniques[0] : nullptr;
		FIELD(m, MATERIAL_TECHNIQUE_SET) = m.techniqueSet;
		m.bytes[MATERIAL_TEXTURE_COUNT] = m.bytes[MATERIAL_SAMPLER_COUNT] = 3;
		FIELD(m, MATERIAL_TEXTURES) = materialTextures[i];
		FIELD(m, MATERIAL_SAMPLERS) = materialSamplers[i];
		for (u32 t = 0; t < 3; t++)
		{
			char *entry = materialTextures[i] + t * MATERIAL_TEXTURE_SIZE;
			*(const char **)entry = unk_150013CC0 + ((i + t) % IMAGES) * IMAGE_SIZE;
			*(u32 *)(entry + MATERIAL_TEXTURE_NAME_HASH) = 100 + t;
			entry[MATERIAL_TEXTURE_REPLACEABLE] = (char)(t == 1);
			*(u32 *)(materialSamplers[i] + t * 8) = 100 + t;
			*(unsigned short *)(materialSamplers[i] + t * 8 + 4) = (unsigned short)(0x4000 | (i * 200 + t * 37));
		}
		for (u32 c = 0; c < 12 * 6 && c < (0x270 - MATERIAL_CONSTANTS) / 8; c++)
			((void **)(m.bytes + MATERIAL_CONSTANTS))[c] = c % 4 == 3 ? nullptr : materialConstants[c % 6];
	}
	unk_1486F0B78 = materials[0].bytes;
	unk_1486F0B80 = materials[1].bytes;

	static Vertices meshes[3];
	for (Vertices &v : meshes)
		MakeMesh(&v, 4);
	unk_148704980 = meshes[2].mesh;
	gfxBuf_dynamicVertexBuffer.total = 4096;
	gfxBuf_dynamicVertexBuffer.buffer = GfxBufferObject_Create(4096, true, nullptr);
	GfxBufferObject *instances[2] = {GfxBufferObject_Create(64, true, nullptr), GfxBufferObject_Create(64, false, nullptr)};
	*(void **)(s_frontend + FRONTEND_INSTANCE_STREAM) = instances[0];

	static char drawObject[DRAW_OBJECT_TEXTURES + 24];
	memcpy(drawObject + DRAW_OBJECT_TEXTURES, textures, 24);
	for (u32 i = 0; i < 16; i++)
	{
		*(const char **)(unk_145BC9F60 + i * DRAW_OBJECT_SIZE + DRAW_OBJECT_DATA) = drawObject;
		unk_145BC9F60[i * DRAW_OBJECT_SIZE + DRAW_OBJECT_FLAGS] = (char)(i & 3);
	}

	for (u32 at = 0; at < STATE_ROOM; at += 4)
		if (at < 0x1D00 || (at >= STATE_CODE_CONSTANT_VERSIONS && at < 0x2300))
			*(u32 *)(s_sides[0].state + at) = Random(3);
	for (u32 i = 0; i < 101; i++)
	{
		char *control = s_sides[0].state + STATE_CODE_IMAGE_TARGETS + i * 12;
		memset(control, 0, 12);
		STATE_FIELD(s_sides[0].state, STATE_CODE_IMAGES + i * 8) = i % 3 == 0 ? unk_150013CC0 + (i % IMAGES) * IMAGE_SIZE : nullptr;
		STATE_FIELD(s_sides[0].state, STATE_CODE_TEXTURES + i * 8) = i % 3 == 1 ? &textures[i % VIEWS] : nullptr;
		if (i % 4 == 3)
		{
			control[0] = 1;
			*(unsigned short *)(control + 2) = (unsigned short)(1 + i % 7);
			control[4] = (char)(i % 8 == 3 ? 0 : 2);
			*(int *)(control + 8) = -1;
		}
	}
	for (u32 i = 0; i < 20; i++)
		STATE_FIELD(s_sides[0].state, STATE_CODE_BUFFERS + i * 8) = i % 3 == 2 ? nullptr : &buffers[i];
	STATE_FIELD(s_sides[0].state, STATE_FRONTEND) = s_frontend;
	STATE_FIELD(s_sides[0].state, STATE_BACKEND_DATA) = s_frontend;
	*(float *)(s_sides[0].state + STATE_DEPTH_RANGE) = 1.0f;
	STATE_FIELD(s_sides[0].state, STATE_COMPUTE_SHADER) = calloc(1, 64);
	for (u32 i = 0; i < 3; i++)
		((u32 *)((char *)STATE_FIELD(s_sides[0].state, STATE_COMPUTE_SHADER) + COMPUTE_SHADER_GROUP_SIZE))[i] = 4u << i;
	memcpy(s_sides[1].state, s_sides[0].state, STATE_ROOM);
	for (int side = 0; side < 2; side++)
	{
		for (u32 i = 0; i < 12; i++)
		{
			STATE_FIELD(s_sides[side].state, STATE_CONSTANT_DATA + i * 8) = s_sides[side].constants[i];
			STATE_FIELD(s_sides[side].state, STATE_CONSTANT_BUFFER_CACHE + i * 8) = s_sides[side].cache[i];
		}
		STATE_FIELD(s_sides[side].state, STATE_DEVICE) = side ? (void *)context : (void *)&s_nullObject;
	}

	static char input[STATE_INPUT_SIZE];
	memcpy(input, s_sides[0].state + STATE_INPUT, sizeof(input));
	static GfxDrawCall draws[24];
	static const GfxDrawCall *drawList[24];
	void *argumentBuffer = GfxBufferObject_Create(256, true, nullptr);
	u32 counts[64] = {};
	for (u32 step = 0; step < 6000; step++)
	{
		const u32 op = Random(30);
		counts[op]++;
		if (Random(400) == 0)
		{
			context->EndFrame();
			context->BeginFrame();
		}
		else if (Random(400) == 0)
		{
			context->Submit();  // part of the frame: nothing may come unbound
		}
		const u32 a = Random(1 << 20), b = Random(1 << 20), c = Random(1 << 20);
		switch (op)
		{
		case 0:
		case 1:
			Both("R_SetShaderTexture", [&](char *s) { R_SetShaderTexture(s, (MaterialShaderType)(a % 7), b % 64, &textures[c % VIEWS]); return 0; });
			break;
		case 2:
			Both("R_SetBuffer", [&](char *s) { R_SetBuffer(s, (MaterialShaderType)(a % 7), b % 64, &buffers[c % VIEWS]); return 0; });
			break;
		case 3:
		{
			GfxStateMap *x = &stateMaps[a % 4], *y = &stateMaps[b % 4], *z = &stateMaps[c % 4];
			Both("R_SetStateInternal", [&](char *s) { R_SetStateInternal(s, x->blendState, y->depthStencilState, z->rasterizerState, (u8)(a % 3)); return 0; });
			break;
		}
		case 4:
			Both("RB_SetRenderTarget", [&](char *s) { *(u32 *)(s + STATE_TARGET_SURFACE) = c % 2; RB_SetRenderTarget(s, (u16)(a % TARGETS)); return 0; });
			break;
		case 5:
			Both("RB_SetRenderTargetSlice", [&](char *s) { *(u32 *)(s + STATE_TARGET_SURFACE) = 0; RB_SetRenderTargetSlice(s, 5, a % 6); return 0; });
			break;
		case 6:
		{
			alignas(8) char group[0x30] = {};
			*(u16 *)group = (u16)(a % 3 ? 1 + a % 2 : 0);
			const u32 count = b % 4;
			for (u32 i = 0; i < count; i++)
			{
				*(u16 *)(group + 8 + i * 4) = (u16)(i == 1 ? 7 : 2);
				group[8 + i * 4 + 2] = 2;
			}
			*(u32 *)(group + TARGET_GROUP_COUNT) = count;
			Both("RB_SetRenderTargetCombo", [&](char *s) { *(u32 *)(s + STATE_TARGET_SURFACE) = 0; RB_SetRenderTargetCombo(s, group); return 0; });
			break;
		}
		case 7:
			Both("RB_SetImageRenderTarget", [&](char *s) { return (int)RB_SetImageRenderTarget(s, a % 9 == 8 ? (const char *)s_frontend : unk_150013CC0 + (a % IMAGES) * IMAGE_SIZE); });
			break;
		case 8:
			Both("sub_141DEE880", [&](char *s) { sub_141DEE880(s); return 0; });
			break;
		case 9:
			Both("sub_141DEE310", [&](char *s) { sub_141DEE310(s); return 0; });
			break;
		case 10:
			Both("sub_141DEE0A0", [&](char *s) { sub_141DEE0A0(s, (u16)(1 + a % 7), (u8)(b % 3 == 0 ? 0 : 2)); return 0; });
			break;
		case 11:
			Both("sub_141D4A9C0", [&](char *s) { s[STATE_NEEDS_RESET] = (char)(a % 2); sub_141D4A9C0(s); return 0; });
			break;
		case 12:
		case 13:
		{
			const int rect[8] = {(int)(a % 200) - 60, (int)(b % 200) - 60, (int)(c % 160) - 10, (int)(a / 7 % 160) - 10, (int)(a % 90), (int)(b % 90), (int)(c % 100), (int)(c % 77)};
			Both("R_FlushViewportAndScissorUnconditional", [&](char *s) {
				memcpy(s + STATE_SCISSOR_RECT, rect, 16);
				memcpy(s + STATE_VIEWPORT_RECT, rect + 4, 16);
				*(int *)(s + STATE_SCISSOR_WANTED) = (int)(a / 3 % 3);
				R_FlushViewportAndScissorUnconditional(s);
				return 0;
			});
			break;
		}
		case 14:
		{
			struct { const void *resource; long long texture; } bindings[4];
			u32 initial[4];
			for (u32 i = 0; i < 4; i++)
			{
				bindings[i].texture = (a >> i) & 1;
				bindings[i].resource = bindings[i].texture ? (const void *)&unk_15465FC80[i & 1].view : (const void *)&buffers[(b >> i) % VIEWS];
				initial[i] = c % 4 ? ~0u : i;
			}
			Both("R_SetPixelShaderUAVs", [&](char *s) {
				*(u32 *)(s + STATE_TARGET_SURFACE) = 0;
				if (*(u16 *)(s + STATE_RENDER_TARGET) >= TARGETS)
					return 0;
				R_SetPixelShaderUAVs(s, a % 6, b % 5, (const char *)bindings, a % 5 ? initial : nullptr);
				return 0;
			});
			break;
		}
		case 15:
		case 16:
			Both("R_UpdateVertexDecl and R_SetShaderPipeline", [&](char *s) {
				*(const char **)(s + STATE_MATERIAL) = a % 9 == 8 ? nullptr : materials[a % 4].bytes;
				*(const char **)(s + STATE_PIPELINE) = pipelines[b % 6].bytes;
				s[STATE_TECHNIQUE_TYPE] = (char)(c % 4);
				*(int *)(s + STATE_VERTEX_TYPE) = (int)(c % 12);
				if (a % 9 != 8)
					R_UpdateVertexDecl(s);
				R_SetShaderPipeline(s, pipelines[b % 6].bytes);
				return 0;
			});
			break;
		case 17:
		case 18:
			Both("R_SetupDrawMethodArgs", [&](char *s) {
				*(const char **)(s + STATE_MATERIAL) = materials[a % 4].bytes;
				*(const char **)(s + STATE_TECHNIQUE) = techniques[a % 4].bytes;
				*(int *)(s_frontend + BACKEND_DATA_REPLACE_TEXTURES) = (int)(c % 2);
				++*(u16 *)(s + STATE_CODE_CONSTANT_VERSIONS + (1 + b % 12) * 2);
				((float *)(s + STATE_CODE_CONSTANTS))[(b % 13) * 4] = (float)c;
				const Pipeline &p = pipelines[b % 5];
				R_SetupDrawMethodArgs(s, p.bytes[PIPELINE_ARGUMENT_COUNT], (const MaterialShaderArgument *)FIELD(p, PIPELINE_ARGUMENTS));
				return 0;
			});
			break;
		case 19:
			Both("R_FlushConstantBuffers", [&](char *s) { s[STATE_CONSTANT_DIRTY + (a % 2 ? 1 : 3)] = 1; R_FlushConstantBuffers(s); return 0; });
			break;
		case 20:
		{
			const u32 count = 1 + a % 24;
			for (u32 i = 0; i < count; i++)
			{
				GfxDrawCall *d = &draws[i];
				memset((void *)d, 0, sizeof(*d));
				d->key = (Random(8) ? 0ull : 1ull << 27) | (unsigned long long)Random(17) << 1 | Random(2);
				d->indexBuffer = meshes[Random(3)].mesh.ib;
				d->streamCount = (u16)Random(5);
				d->vertexType = (u16)Random(12);
				for (u32 j = 0; j < 3; j++)
				{
					d->vertexBuffers[j] = Random(4) ? buffers[Random(4)].buffer : nullptr;
					d->strides[j] = (int)Random(3) * 16;
				}
				d->group = (u16)(Random(12) == 0);
				if (a % 5 == 0)
				{
					d->flags = DRAW_CALL_INDIRECT;
					d->indirect.argumentBuffer = &argumentBuffer;
					d->indirect.argumentCount = (u16)Random(4);
				}
				drawList[i] = d;
			}
			GfxDrawCallList list = {s_litView, drawList, count};
			if (b % 2)
			{
				static const u8 types[] = {TECHNIQUE_UNLIT, TECHNIQUE_LIT, TECHNIQUE_LIT, TECHNIQUE_11, TECHNIQUE_NONE, TECHNIQUE_NONE};
				list.techniqueType = types[c % 6];
				list.decal = c / 6 % 3 == 0;
				s_litView[VIEW_LIT_TECHNIQUE] = (char)types[c / 18 % 6];
				unk_1486C3A80[0] = materials[a % 4].bytes, unk_1486C3A80[1] = materials[c % 4].bytes;
				for (u32 i = 0; i < count; i++)
					draws[i].group = (u16)(Random(3) ? 0xFFFF : Random(4)), draws[i].flags |= (u16)Random(2);
				GfxImageSwap *swaps = (GfxImageSwap *)(s_frontend + BACKEND_IMAGE_SWAPS);
				for (u32 i = 0; i < 4; i++)
					swaps[i] = {(short)(i + 1 < 4 ? i + 1 : -1), {}, unk_150013CC0 + Random(IMAGES) * IMAGE_SIZE, unk_150013CC0 + Random(IMAGES) * IMAGE_SIZE, nullptr};
				Both("sub_141D45D40", [&](char *s) {
					STATE_FIELD(s, STATE_BACKEND_DATA) = s_frontend;
					s[STATE_DRAW_METHOD_TYPE] = (char)(a / 4 % 3);
					*(int *)(s + STATE_UAV_OVERLAP) = (int)(a / 16 % 2);
					const int drawn = sub_141D45D40(s, &list, a % count);
					*(int *)(s + STATE_UAV_OVERLAP) = 0;
					CHECK(list.techniqueType == types[c % 6], "the list's technique type stays %d", list.techniqueType);
					return drawn;
				});
				break;
			}
			Both("sub_141D45910", [&](char *s) {
				*(const char **)(s + STATE_MATERIAL) = materials[0].bytes;
				*(const char **)(s + STATE_PIPELINE) = pipelines[c % 5].bytes;
				return sub_141D45910(s, &list, b % (count + 1));
			});
			break;
		}
		case 21:
		{
			const float color[4] = {0.5f, 0.25f, (float)a, 1};
			const int rect[4] = {(int)(a % 30), (int)(b % 30), 20, 20};
			Both("R_ClearScreenInternal", [&](char *s) {
				if (*(u16 *)(s + STATE_RENDER_TARGET) >= TARGETS || !((GfxRenderTarget *)s_targets)[*(u16 *)(s + STATE_RENDER_TARGET)].resolutions[0].width)
					return 0;
				*(u32 *)(s + STATE_TARGET_SURFACE) = 0;
				s[STATE_DRAW_METHOD_TYPE] = (char)(c % 3);
				*(int *)(s + STATE_SCISSOR_WANTED) = (int)(b / 3 % 2);
				R_ClearScreenInternal(s, (u8)(b % 8), color, 0.5f, 3, c % 3 ? nullptr : rect);
				return 0;
			});
			break;
		}
		case 22:
			Both("R_DrawQuadMesh", [&](char *s) { s[STATE_DRAW_METHOD_TYPE] = (char)(b % 3); R_DrawQuadMesh(s, materials[a % 4].bytes, &meshes[c % 3].mesh); return 0; });
			Flares(materials[a % 4].bytes, &meshes[c % 3].mesh, b);
			break;
		case 23:
			Both("R_DrawBatchedQuadMesh", [&](char *s) { s[STATE_DRAW_METHOD_TYPE] = (char)(b % 3); R_DrawBatchedQuadMesh(s, materials[a % 4].bytes, &meshes[c % 3].mesh, 2, 1); return 0; });
			break;
		case 24:
		{
			const GfxDrawPrimArgs args = {4, 2, 0, (int)(a % 3), 1, (int)(b % 2)};
			Both("R_DrawTessTechnique", [&](char *s) {
				*(int *)(tess + TESS_VERTEX_COUNT) = (int)(c % 60);
				*(const char **)(s + STATE_MATERIAL) = materials[a % 4].bytes;
				*(const char **)(s + STATE_TECHNIQUE) = techniques[a % 4].bytes;
				s[STATE_DRAW_METHOD_TYPE] = (char)(b % 3);
				R_DrawTessTechnique(s, &args);
				return 0;
			});
			break;
		}
		case 25:
			s_dvar = (int)(a % 2);
			Both("overlapping writes", [&](char *s) {
				*(u32 *)(s + STATE_TARGET_SURFACE) = 0;
				if (*(u16 *)(s + STATE_RENDER_TARGET) >= TARGETS)
					return 0;
				if (b % 2)
					sub_141DC7F90(s);
				else
					sub_141DC8040(s);
				return 0;
			});
			break;
		case 26:
			*(void **)(s_frontend + FRONTEND_INSTANCE_STREAM) = instances[a % 2];
			Both("vertex streams", [&](char *s) {
				if (b % 2)
					sub_141D45060(s, buffers[a % 4].buffer, (int)(b % 5) * 16, 16);
				else
					sub_141D45120(s, buffers[a % 3].buffer, 0, 16, buffers[b % 3].buffer, 0, 32, c % 2 ? nullptr : buffers[c % 3].buffer, 0, 8);
				sub_141DF0B10(STATE_FIELD(s, STATE_DEVICE));
				R_SetConstantBuffer(s, c % 12, &buffers[c % VIEWS]);
				return 0;
			});
			break;
		case 28:
		{
			static GfxIndexBufferState ib;
			if (!ib.buffer)
				ib = {0, 1000, GfxBufferObject_Create(2000, true, nullptr)};
			const u32 kept = (u32)unk_14A32C1E0.used;
			unk_14A32C1E0 = ib;
			unk_14A32C1E0.used = a % 7 ? (int)kept : 0;
			Both("RB_EndTessSurface", [&](char *s) {
				*(int *)(tess + TESS_VERTEX_COUNT) = (int)(c % 60);
				*(int *)(tess + TESS_INDEX_COUNT) = (int)(b % 400);
				*(int *)(tess + TESS_PRIM_TYPE) = 4;
				*(const char **)(s + STATE_MATERIAL) = materials[a % 4].bytes;
				*(const char **)(s + STATE_TECHNIQUE) = techniques[a % 4].bytes;
				s[STATE_DRAW_METHOD_TYPE] = (char)(b % 3);
				*(int *)(s + STATE_VERTEX_TYPE) = 0;
				RB_EndTessSurface(s);
				return *(int *)(tess + TESS_INDEX_COUNT) + *(int *)(tess + TESS_VERTEX_COUNT);
			});
			break;
		}
		case 29:
			Both("parts of the 2D", [&](char *s) {
				static int parts[0x1700 / 4];
				for (u32 i = 0; i < 126 * 4; i++)
					parts[i] = (int)((a * i + b) % 60);
				parts[UI_PARTS_WIDTH / 4] = parts[UI_PARTS_HEIGHT / 4] = (int)(c % 5);
				*(u32 *)(s + STATE_TARGET_SURFACE) = 0;
				*(int *)(tess + TESS_INDEX_COUNT) = 0;
				sub_141E0A690(s, a % 6 ? "commands" : nullptr, (const char *)parts, (int)(a % 3), (unsigned short)(1 + b % 3));
				return 0;
			});
			break;
		case 27:
		{
			if (step % 3)
				break;
			// the state afresh, from what a view brings; then the pointers the other operations here need
			static char view[0x300];
			view[VIEW_DRAW_METHOD_TYPE] = (char)(c % 3);
			*(char **)(s_frontend + FRONTEND_VIEW) = c % 4 ? view : nullptr;
			static const u32 fields[] = {0xF9548, 0xF9530, 0xF9568, 0xF9580, 0x96380, 0xF9558, 0xF9618};
			for (u32 i = 0; i < 7; i++)
				*(void **)(s_frontend + fields[i]) = &buffers[(a + i) % VIEWS];
			void *compute = STATE_FIELD(s_sides[0].state, STATE_COMPUTE_SHADER);
			Both("sub_141DF1770", [&](char *s) {
				sub_141DF1770(s, a % 9 ? s_frontend : nullptr, b % 3 ? input : unk_1484B11A0);
				CHECK(STATE_FIELD(s, STATE_CONSTANT_DATA + 8) == s + 0x4120 && STATE_FIELD(s, STATE_CONSTANT_DATA + 8 * 8) == s + 0x4120 + 3024 + 256
					&& !STATE_FIELD(s, STATE_CONSTANT_DATA) && STATE_FIELD(s, STATE_CONSTANT_BUFFER_CACHE + 8 * 8) == s + 0x5678 + (3024 + 256) * 2
					&& !STATE_FIELD(s, STATE_CONSTANT_BUFFER_CACHE + 9 * 8), "where the constants lie");
				return 0;
			});
			for (Side &side : s_sides)
			{
				memcpy(side.state + STATE_INPUT, input, STATE_INPUT_SIZE);
				STATE_FIELD(side.state, STATE_FRONTEND) = STATE_FIELD(side.state, STATE_BACKEND_DATA) = s_frontend;
				STATE_FIELD(side.state, STATE_COMPUTE_SHADER) = compute;
				for (u32 i = 0; i < 12; i++)
				{
					STATE_FIELD(side.state, STATE_CONSTANT_DATA + i * 8) = side.constants[i];
					STATE_FIELD(side.state, STATE_CONSTANT_BUFFER_CACHE + i * 8) = side.cache[i];
				}
				memset(side.cache, 0, sizeof(side.cache));
			}
			break;
		}
		}
	}
	Draw3DStateTest();
	LightingStateTest();
	EffectsStateTest();
	context->EndFrame();
	vk.DeviceWaitIdle(gfxVk.device);
	for (u32 op = 0; op < 30; op++)
		CHECK(counts[op], "operation %u never ran", op);
	return s_failures;
}

// ---- what the engine makes -----------------------------------------------------------------------------------
// The original's side: a Direct3D whose objects remember what they were made from.
struct Fake
{
	const void *const *methods;
	int references;
	u32 slot;                      // of the device method that made it
	Fake *resource;
	u32 desc[16];
	bool noDesc;
};
static const void *s_fakeMethods[128];
static int s_fakesLive;
static Fake *s_fakeList[1 << 14];     // the first ones made, for the start's comparison
static u32 s_fakeCount;
static u32 FakeAddRef(Fake *f) { return (u32)++f->references; }
static u32 FakeRelease(Fake *f)
{
	if (--f->references)
		return (u32)f->references;
	if (f->resource)
		FakeRelease(f->resource);
	s_fakesLive--;
	free(f);
	return 0;
}
static void FakeGetResource(Fake *f, void **out) { FakeAddRef(f->resource), *out = f->resource; }
static void FakeGetDesc(Fake *f, void *out) { memcpy(out, f->desc, sizeof(D3D11_TEXTURE2D_DESC)); }
static void FakeGetViewDesc(Fake *f, void *out) { memcpy(out, f->desc, sizeof(D3D11_UNORDERED_ACCESS_VIEW_DESC)); }
static Fake *MakeFake(u32 slot, Fake *resource, const void *desc, u32 size)
{
	Fake *f = (Fake *)calloc(1, sizeof(Fake));
	f->methods = s_fakeMethods;
	f->references = 1;
	f->slot = slot;
	f->resource = resource;
	if (resource)
		FakeAddRef(resource);
	f->noDesc = !desc;
	if (desc)
		memcpy(f->desc, desc, size);
	s_fakesLive++;
	if (s_fakeCount < sizeof(s_fakeList) / sizeof(s_fakeList[0]))
		s_fakeList[s_fakeCount++] = f;
	return f;
}
template <u32 Slot, typename Desc>
static int FakeResource(const void *, const Desc *desc, const void *, Fake **out)
{
	*out = MakeFake(Slot, nullptr, desc, sizeof(Desc));
	return 0;
}
template <u32 Slot, typename Desc>
static int FakeView(const void *, Fake *resource, const Desc *desc, Fake **out)
{
	*out = MakeFake(Slot, resource, desc, sizeof(Desc));
	return 0;
}
static int FakeQuery(const void *, const D3D11_QUERY_DESC *desc, Fake **out)
{
	*out = MakeFake(DEV_CreateQuery, nullptr, desc, sizeof(*desc));
	return 0;
}
static Fake *s_fakeSwapBuffer;
static int FakeGetBuffer(const void *, u32, const void *, Fake **out)
{
	FakeAddRef(s_fakeSwapBuffer);
	*out = s_fakeSwapBuffer;
	return 0;
}
// Copies made by each side: a hash of the levels
static u32 s_copies[2], s_copyHash[2];
static void FakeCopy(const void *, Fake *, u32 to, u32, u32, u32, Fake *, u32 from, const void *)
{
	s_copies[0]++;
	s_copyHash[0] = (s_copyHash[0] * 31 + to) * 31 + from;
}
static PFN_vkCmdCopyImage s_copyImage;
static void VKAPI_PTR CopyImage(VkCommandBuffer cmd, VkImage from, VkImageLayout fromLayout, VkImage to, VkImageLayout toLayout,
	u32 count, const VkImageCopy *copies)
{
	for (u32 i = 0; i < count; i++)
	{
		s_copies[1]++;
		s_copyHash[1] = (s_copyHash[1] * 31 + copies[i].dstSubresource.mipLevel) * 31 + copies[i].srcSubresource.mipLevel;
	}
	s_copyImage(cmd, from, fromLayout, to, toLayout, count, copies);
}

// Ours: what Vulkan was told for each view and image.
template <typename Handle, typename Info, u32 Most>
struct Made
{
	Handle handles[Most];
	Info infos[Most];
	u32 next;
	void Add(Handle handle, const Info *info) { handles[next % Most] = handle, infos[next++ % Most] = *info; }
	const Info *Find(Handle handle)
	{
		for (u32 i = 0; i < Most; i++)  // the newest: a driver gives handles out again
			if (handles[(next - 1 - i) % Most] == handle)
				return &infos[(next - 1 - i) % Most];
		return nullptr;
	}
};
struct ImageInfo
{
	VkImageCreateInfo info;
	u32 formatCount;
	VkFormat formats[4];
};
static Made<VkImageView, VkImageViewCreateInfo, 4096> s_madeViews;
static Made<VkImage, ImageInfo, 1024> s_madeImages;
static PFN_vkCreateImageView s_createImageView;
static PFN_vkCreateImage s_createImage;
static VkResult VKAPI_PTR CreateImageView(VkDevice device, const VkImageViewCreateInfo *info, const VkAllocationCallbacks *a, VkImageView *view)
{
	const VkResult result = s_createImageView(device, info, a, view);
	s_madeViews.Add(*view, info);
	return result;
}
static VkResult VKAPI_PTR CreateImage(VkDevice device, const VkImageCreateInfo *info, const VkAllocationCallbacks *a, VkImage *image)
{
	const VkResult result = s_createImage(device, info, a, image);
	ImageInfo made = {*info, 0, {}};
	if (const VkImageFormatListCreateInfo *list = (const VkImageFormatListCreateInfo *)info->pNext)
	{
		made.formatCount = list->viewFormatCount;
		memcpy(made.formats, list->pViewFormats, list->viewFormatCount * sizeof(VkFormat));
	}
	s_madeImages.Add(*image, &made);
	return result;
}

static bool IsDepth(u32 dxgi) { return dxgi == 0x13 || dxgi == 0x14 || dxgi == 0x2C || dxgi == 0x2D || dxgi == 0x2E || dxgi == 0x28 || dxgi == 0x37; }

static void CompareImage(const char *what, const Fake *want, const GfxTextureObject *got)
{
	const GfxVkImage *image = &got->image;
	const ImageInfo *made = s_madeImages.Find(image->image);
	CHECK(made, "%s: an image that wasn't made", what);
	const bool volume = want->slot == DEV_CreateTexture3D;
	D3D11_TEXTURE2D_DESC desc = *(const D3D11_TEXTURE2D_DESC *)want->desc;
	u32 depth = 1;
	if (volume)
	{
		const D3D11_TEXTURE3D_DESC *d = (const D3D11_TEXTURE3D_DESC *)want->desc;
		desc = {d->Width, d->Height, d->MipLevels, 1, d->Format, 1, 0, d->Usage, d->BindFlags, d->CPUAccessFlags, d->MiscFlags};
		depth = d->Depth;
	}
	const VkImageCreateInfo *i = &made->info;
	CHECK(i->extent.width == desc.Width && i->extent.height == desc.Height && i->extent.depth == depth && i->mipLevels == desc.MipLevels &&
		i->arrayLayers == desc.ArraySize && (i->imageType == VK_IMAGE_TYPE_3D) == volume, "%s: %ux%ux%u, %u levels, %u layers; wanted %ux%ux%u, %u, %u",
		what, i->extent.width, i->extent.height, i->extent.depth, i->mipLevels, i->arrayLayers, desc.Width, desc.Height, depth, desc.MipLevels, desc.ArraySize);
	CHECK(!(i->flags & VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT) == !(desc.MiscFlags & D3D11_RESOURCE_MISC_TEXTURECUBE), "%s: cube", what);
	const struct { u32 bind; VkImageUsageFlags usage; } uses[] = {{D3D11_BIND_SHADER_RESOURCE, VK_IMAGE_USAGE_SAMPLED_BIT},
		{D3D11_BIND_RENDER_TARGET, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT}, {D3D11_BIND_DEPTH_STENCIL, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT}};
	for (const auto &use : uses)
		CHECK(!(desc.BindFlags & use.bind) == !(i->usage & use.usage), "%s: bind flags %X, usage %X", what, desc.BindFlags, i->usage);
	const bool depthFormat = image->aspect & VK_IMAGE_ASPECT_DEPTH_BIT;
	CHECK(depthFormat == (IsDepth(desc.Format) || (desc.BindFlags & D3D11_BIND_DEPTH_STENCIL)), "%s: format %u for %u", what, i->format, desc.Format);
}

static void CompareView(const char *what, const void *wantPointer, void *gotPointer)
{
	CHECK(!wantPointer == !gotPointer, "%s: view is %p, the original's %p", what, gotPointer, wantPointer);
	if (!wantPointer || !gotPointer)
		return;
	const Fake *want = (const Fake *)wantPointer;
	GfxObject *object = (GfxObject *)gotPointer;
	if (want->slot == DEV_CreateBuffer)
	{
		CHECK(object->kind == GFXOBJ_BUFFER && ((GfxBufferObject *)object)->size == want->desc[0]
			&& ((GfxBufferObject *)object)->dynamic == (want->desc[1] == D3D11_USAGE_DYNAMIC), "%s: buffer", what);
		return;
	}
	if (want->slot == DEV_CreateQuery)
	{
		CHECK(object->kind == GFXOBJ_QUERY, "%s: query", what);
		return;
	}
	const bool target = want->slot == DEV_CreateRenderTargetView || want->slot == DEV_CreateDepthStencilView;
	CHECK(object->kind == (target ? GFXOBJ_TARGET : GFXOBJ_VIEW), "%s: kind %u", what, (u32)object->kind);
	if (!target && ((GfxViewObject *)object)->resource->kind == GFXOBJ_BUFFER)
	{
		GfxViewObject *view = (GfxViewObject *)object;
		const u32 format = want->desc[0], elements = want->desc[3], flags = want->desc[4];
		const u32 stride = want->resource->desc[5], size = format == DXGI_FORMAT_UNKNOWN ? stride : format == DXGI_FORMAT_R16G16B16A16_SNORM ? 8 : 4;
		CHECK(want->resource->slot == DEV_CreateBuffer && view->view.offset == want->desc[2] * size && view->view.range == (u64)elements * size,
			"%s: range %llu of %u elements", what, (u64)view->view.range, elements);
		CHECK(view->texels == (format == DXGI_FORMAT_R32_UINT ? VK_FORMAT_R32_UINT : format == DXGI_FORMAT_R16G16B16A16_SNORM
			? VK_FORMAT_R16G16B16A16_SNORM : VK_FORMAT_UNDEFINED), "%s: texels %u for %u", what, view->texels, format);
		CHECK((view->view.counter != nullptr) == (want->slot == DEV_CreateUnorderedAccessView && flags == D3D11_BUFFER_UAV_FLAG_COUNTER), "%s: counter", what);
		return;
	}
	GfxTextureObject *texture = target ? ((GfxTargetObject *)object)->texture : (GfxTextureObject *)((GfxViewObject *)object)->resource;
	const VkImageViewCreateInfo *got = s_madeViews.Find(target ? ((GfxTargetObject *)object)->target.view : ((GfxViewObject *)object)->view.imageView);
	CHECK(got && want->resource->slot != DEV_CreateBuffer, "%s: view", what);
	if (!got)
		return;
	CompareImage(what, want->resource, texture);
	const u32 levels = texture->image.mipLevels;
	u32 format = want->desc[0], first = 0, count = 1, mip = 0, mips = 1;
	VkImageViewType type = VK_IMAGE_VIEW_TYPE_2D;
	if (want->noDesc || format == DXGI_FORMAT_UNKNOWN)
	{
		format = want->resource->desc[4];
	}
	if (!want->noDesc && want->slot == DEV_CreateShaderResourceView)
	{
		const D3D11_SHADER_RESOURCE_VIEW_DESC *d = (const D3D11_SHADER_RESOURCE_VIEW_DESC *)want->desc;
		mip = d->Texture.MostDetailedMip;
		mips = d->Texture.MipLevels == 0xFFFFFFFF ? levels : d->Texture.MipLevels;
		switch (d->ViewDimension)
		{
		case D3D11_SRV_DIMENSION_TEXTURE2DARRAY:
			type = VK_IMAGE_VIEW_TYPE_2D_ARRAY, first = d->Texture.FirstArraySlice, count = d->Texture.ArraySize;
			break;
		case D3D11_SRV_DIMENSION_TEXTURE3D:
			type = VK_IMAGE_VIEW_TYPE_3D;
			break;
		case D3D11_SRV_DIMENSION_TEXTURECUBE:
			type = VK_IMAGE_VIEW_TYPE_CUBE, count = 6;
			break;
		case D3D11_SRV_DIMENSION_TEXTURECUBEARRAY:
			type = VK_IMAGE_VIEW_TYPE_CUBE_ARRAY, first = d->TextureCubeArray.First2DArrayFace, count = d->TextureCubeArray.NumCubes * 6;
			break;
		}
	}
	else if (want->slot == DEV_CreateUnorderedAccessView)
	{
		const D3D11_UNORDERED_ACCESS_VIEW_DESC *d = (const D3D11_UNORDERED_ACCESS_VIEW_DESC *)want->desc;
		if (d->ViewDimension == D3D11_UAV_DIMENSION_TEXTURE2DARRAY)
			type = VK_IMAGE_VIEW_TYPE_2D_ARRAY, first = d->Texture.First, count = d->Texture.Size;
		else if (d->ViewDimension == D3D11_UAV_DIMENSION_TEXTURE3D)
			type = VK_IMAGE_VIEW_TYPE_3D;
		mip = d->Texture.MipSlice;
	}
	else if (want->slot == DEV_CreateRenderTargetView && want->desc[1] == D3D11_RTV_DIMENSION_TEXTURE2DARRAY)
	{
		first = want->desc[3], count = want->desc[4];
	}
	else if (want->slot == DEV_CreateDepthStencilView && want->desc[1] == D3D11_DSV_DIMENSION_TEXTURE2DARRAY)
	{
		first = want->desc[4], count = want->desc[5];
	}
	const VkImageSubresourceRange *range = &got->subresourceRange;
	CHECK(got->viewType == type && range->baseMipLevel == mip && range->levelCount == mips && range->baseArrayLayer == first &&
		range->layerCount == count, "%s: view type %u, levels %u+%u, layers %u+%u; wanted %u, %u+%u, %u+%u", what, got->viewType,
		range->baseMipLevel, range->levelCount, range->baseArrayLayer, range->layerCount, type, mip, mips, first, count);
	const bool stencil = format == DXGI_FORMAT_X24_TYPELESS_G8_UINT || format == DXGI_FORMAT_X32_TYPELESS_G8X24_UINT;
	if (texture->image.aspect & VK_IMAGE_ASPECT_DEPTH_BIT)
	{
		CHECK(got->format == texture->image.format && range->aspectMask == (target ? texture->image.aspect : stencil ? VK_IMAGE_ASPECT_STENCIL_BIT
			: VK_IMAGE_ASPECT_DEPTH_BIT), "%s: aspect %X", what, range->aspectMask);
		CHECK((got->components.g == VK_COMPONENT_SWIZZLE_R) == stencil, "%s: stencil is read from green", what);
	}
	else
	{
		CHECK(got->format == GfxVkFormat_FromDxgi(format), "%s: format %u for %u", what, got->format, format);
		const ImageInfo *made = s_madeImages.Find(texture->image.image);
		if (got->format != texture->image.format)
			CHECK(made->info.flags & VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT, "%s: a view in another format than its image", what);
		bool listed = !made->formatCount;
		for (u32 i = 0; i < made->formatCount; i++)
			listed |= made->formats[i] == got->format;
		CHECK(listed, "%s: a view in a format the image didn't name", what);
	}
}

// A call made both ways on copies of the same structure; its fields but the pointers must come out the same, and the
// pointers must be to alike objects.
template <typename T, typename Call>
static void BothMake(const char *what, T sides[2], Call call, std::initializer_list<u32> pointers)
{
	u32 statistics[2], hash[2], errors[2];
	s_copies[0] = s_copies[1] = s_copyHash[0] = s_copyHash[1] = 0;
	for (int i = 0; i < 2; i++)
	{
		s_statistics = s_statisticsHash = s_errors = s_errorHash = 0;
		UseVulkan(i == 1);
		dx_device = i ? (void *)s_context : (void *)&s_deviceObject;
		dx_context = i ? (void *)s_context : (void *)&s_nullObject;
		call(&sides[i], i);
		statistics[i] = s_statistics, hash[i] = s_statisticsHash, errors[i] = s_errors;
	}
	UseVulkan(false);
	CHECK(statistics[0] == statistics[1] && hash[0] == hash[1], "%s: the memory statistics differ (%u reports, %u)", what, statistics[0], statistics[1]);
	CHECK(errors[0] == errors[1], "%s: %u errors, the original %u: %s", what, errors[1], errors[0], gfxVk.error);
	CHECK(s_copies[0] == s_copies[1] && s_copyHash[0] == s_copyHash[1], "%s: %u copies, the original %u", what, s_copies[1], s_copies[0]);
	T plain[2];
	memcpy(plain, sides, sizeof(plain));
	for (u32 at : pointers)
	{
		char name[128];
		snprintf(name, sizeof(name), "%s +%X", what, at);
		CompareView(name, *(void **)((char *)&sides[0] + at), *(void **)((char *)&sides[1] + at));
		for (int i = 0; i < 2; i++)
			*(void **)((char *)&plain[i] + at) = nullptr;
	}
	CHECK(!memcmp(&plain[0], &plain[1], sizeof(T)), "%s: the engine's own fields differ", what);
}

static void ReleaseBoth(void *a, void *b)
{
	if (a)
		FakeRelease((Fake *)a);
	GfxObject_Release((GfxObject *)b);
}

// Reads one slice of one level back and compares it with the pixels it should have.
static void CheckLevel(const char *what, GfxTextureObject *texture, u32 level, u32 slice, const u8 *want, u32 size)
{
	GfxContext *context = s_context;
	context->device.EndPass();
	GfxVkImage *image = &texture->image;
	const VkImageLayout was = image->layout;
	GfxVkImage_Transition(context->device.Commands(), image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	VkBufferImageCopy copy = {};
	copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, slice, 1};
	copy.imageExtent = GfxVkImage_LevelExtent(image, level);
	vk.CmdCopyImageToBuffer(context->device.Commands(), image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s_readback.buffer, 1, &copy);
	GfxVkImage_Transition(context->device.Commands(), image, was);
	context->EndFrame();
	vk.DeviceWaitIdle(gfxVk.device);
	const u8 *got = (const u8 *)s_readback.allocation.mapped;
	u32 wrong = 0;
	while (wrong < size && got[wrong] == want[wrong])
		wrong++;
	CHECK(wrong == size, "%s: level %u, slice %u differs at byte %u of %u", what, level, slice, wrong, size);
	context->BeginFrame();
}

static void RememberDirect3D()
{
	MakeDirect3D();
	s_fakeMethods[UNK_AddRef] = (const void *)FakeAddRef;
	s_fakeMethods[UNK_Release] = (const void *)FakeRelease;
	s_fakeMethods[VIEW_GetResource] = (const void *)FakeGetResource;
	s_fakeMethods[TEXTURE2D_GetDesc] = (const void *)FakeGetDesc;
	s_fakeMethods[VIEW_GetDesc] = (const void *)FakeGetViewDesc;
	s_deviceMethods[DEV_CreateBuffer] = (const void *)FakeResource<DEV_CreateBuffer, D3D11_BUFFER_DESC>;
	s_deviceMethods[DEV_CreateTexture2D] = (const void *)FakeResource<DEV_CreateTexture2D, D3D11_TEXTURE2D_DESC>;
	s_deviceMethods[DEV_CreateTexture3D] = (const void *)FakeResource<DEV_CreateTexture3D, D3D11_TEXTURE3D_DESC>;
	s_deviceMethods[DEV_CreateShaderResourceView] = (const void *)FakeView<DEV_CreateShaderResourceView, D3D11_SHADER_RESOURCE_VIEW_DESC>;
	s_deviceMethods[DEV_CreateUnorderedAccessView] = (const void *)FakeView<DEV_CreateUnorderedAccessView, D3D11_UNORDERED_ACCESS_VIEW_DESC>;
	s_deviceMethods[DEV_CreateRenderTargetView] = (const void *)FakeView<DEV_CreateRenderTargetView, D3D11_RENDER_TARGET_VIEW_DESC>;
	s_deviceMethods[DEV_CreateDepthStencilView] = (const void *)FakeView<DEV_CreateDepthStencilView, D3D11_DEPTH_STENCIL_VIEW_DESC>;
	s_deviceMethods[DEV_CreateQuery] = (const void *)FakeQuery;
	s_nullMethods[CTX_CopySubresourceRegion] = (const void *)FakeCopy;
	s_createImageView = vk.CreateImageView, vk.CreateImageView = CreateImageView;
	s_createImage = vk.CreateImage, vk.CreateImage = CreateImage;
	s_copyImage = vk.CmdCopyImage, vk.CmdCopyImage = CopyImage;
}

static void Create2DTest();   // layer_2d.h
static void CreateSceneTest();   // layer_scene.h
static void Frame2DTest(GfxContext *context);
static void SceneTest(GfxContext *context);   // layer_scene.h

static int CreateTest(u64 seed)
{
	s_random = seed * 0x9E3779B97F4A7C15ull + 1;
	RememberDirect3D();
	static const void *swapMethods[32], *swapChain = swapMethods;
	swapMethods[SWAPCHAIN_GetBuffer] = (const void *)FakeGetBuffer;
	dx_swapChain = &swapChain;
	CHECK(GfxVkBuffer_Create(&s_readback, 1 << 20, VK_BUFFER_USAGE_TRANSFER_DST_BIT, GFXVK_MEMORY_SHARED), "readback");
	s_context = GfxContext_Create();
	s_context->BeginFrame();
	if (seed % 2 == 0)
		gfxVk.depth24Stencil8 = VK_FORMAT_D32_SFLOAT_S8_UINT;  // as on a GPU without a 24-bit depth
	const u32 texture = offsetof(GfxImage, texture), fallback = offsetof(GfxImage, fallbackTexture);
	static u8 pixels[1 << 21];
	for (u8 &p : pixels)
		p = (u8)Random(256);
	static const int plainFormats[] = {2, 10, 0x18, 0x17, 0x1C, 0x1D, 0x29, 0x2A, 0x31, 0x38, 0x3D, 0x57, 0x47, 0x4A, 0x4D, 0x4E, 0x50, 0x53, 0x5F, 0x62, 0x63};
	enum { PLAIN = 12, ALL = sizeof(plainFormats) / sizeof(int) };
	static const int depthFormats[] = {0x14, 0x28, 0x2D, 0x37};

	for (int round = 0; round < 400 && s_failures < 10; round++)
	{
		if (round % 50 == 49)
			s_context->EndFrame(), s_context->BeginFrame();
		const u32 size = 1u << (2 + Random(5)), wide = size << Random(2);
		const u32 levels = 1 + Random(3);
		static GfxImage images[2];
		memset(images, 0, sizeof(images));
		char what[128];
		// the image creations, each with the flags it looks at
		int format = plainFormats[Random(PLAIN)];
		unsigned int flags = (Random(3) ? 0 : IMAGE_TYPELESS) | (Random(4) ? 0 : IMAGE_KEEP_HEADER) | (Random(4) ? 0 : IMAGE_NO_GPU_TRANSFER);
		const bool canWrite = format != 0x1D && format != 0x57 && format != 0x17;
		if (canWrite && !Random(3))
			flags |= IMAGE_READ_WRITE;
		if (format == 0x17)  // typeless itself
			flags &= ~IMAGE_TYPELESS;
		const int kind = (int)Random(9);
		snprintf(what, sizeof(what), "round %d, creation %d, format %X, flags %X, %ux%u, %u levels", round, kind, format, flags, wide, size, levels);
		if (kind < 3)
		{
			const u32 slices = kind == 1 ? 1 + Random(7) : 1;
			if (kind == 2)  // a target, colour or depth
			{
				flags = (flags & ~IMAGE_TYPELESS) | IMAGE_RENDER_TARGET;
				if (format == 0x17)
					format = 0x18;
				if (Random(2))
					format = depthFormats[Random(3)];
				else if (format == 0x57)
					format = 0x1C;
			}
			else if (Random(2) && !(flags & (IMAGE_READ_WRITE | IMAGE_TYPELESS)))
				format = plainFormats[PLAIN + Random(ALL - PLAIN)];
			const u32 most = kind == 2 ? 1 : levels;
			BothMake(what, images, [&](GfxImage *image, int) { Image_Create2DTextureArray(image, wide, size, slices, most, flags, format, nullptr); }, {texture});
			// and again, larger or smaller: the levels both have move over
			if (kind == 0)
			{
				const bool grow = Random(2);
				const u32 newLevels = grow ? most + 1 : most > 1 ? most - 1 : 1, w = grow ? wide * 2 : most > 1 ? wide / 2 : wide,
					h = grow ? size * 2 : most > 1 ? size / 2 : size;
				BothMake(what, images, [&](GfxImage *image, int) { Image_Create2DTextureArray(image, w, h, slices, newLevels, flags, format, nullptr); }, {texture});
			}
		}
		else if (kind == 3)
		{
			const u32 depth = 1 + Random(8);
			BothMake(what, images, [&](GfxImage *image, int) { Image_Create3DTexture(image, wide, size, depth, levels, flags, format, nullptr); }, {texture});
		}
		else if (kind == 4)
		{
			BothMake(what, images, [&](GfxImage *image, int) { Image_CreateCubeTexture(image, size, levels, flags, format, nullptr); }, {texture});
		}
		else if (kind == 5)
		{
			const u32 cubes = 1 + Random(3);
			if (!Random(3))
				format = 0x37, flags &= ~IMAGE_READ_WRITE;
			BothMake(what, images, [&](GfxImage *image, int) { Image_CreateCubeTextureArray(image, size, levels, cubes, flags, format, nullptr); }, {texture});
		}
		else if (kind == 6)
		{
			static struct { GfxImage image; GfxRWTexture rw; } rw[2];
			memset(rw, 0, sizeof(rw));
			if (!canWrite)
				format = 0x29;
			flags = (Random(2) ? IMAGE_NO_MIPMAPS : 0) | (Random(3) == 0 ? IMAGE_3D : Random(2) ? IMAGE_ARRAY : 0);
			const u32 depth = flags & (IMAGE_3D | IMAGE_ARRAY) ? 1 + Random(6) : 1;
			for (int again = 0; again < 2; again++)
				BothMake(what, rw, [&](auto *r, int) { R_CreateRWTexture(&r->image, &r->rw, wide, size, depth, (int)levels, flags, format, "name"); },
					{texture, (u32)sizeof(GfxImage)});
			ReleaseBoth(rw[0].rw.view, rw[1].rw.view);
			ReleaseBoth(rw[0].image.texture, rw[1].image.texture);
		}
		else if (kind == 7)
		{
			format = plainFormats[Random(ALL)];
			for (GfxImage &image : images)
			{
				image.width = (unsigned short)wide, image.height = (unsigned short)size;
				image.fallbackLevel = 0, image.format = format;
				image.fallbackPixels = pixels;
			}
			const u8 level = (u8)Random(8);
			images[0].fallbackLevel = images[1].fallbackLevel = level;
			if (format >= 0x46 && (wide >> level) >= 4 && (size >> level) >= 4)
				BothMake(what, images, [&](GfxImage *image, int) { CHECK(sub_141DA50E0(image), "a fallback"); }, {fallback});
			else if (format < 0x46)
				BothMake(what, images, [&](GfxImage *image, int) { CHECK(sub_141DA50E0(image), "a fallback"); }, {fallback});
			images[0].fallbackPixels = images[1].fallbackPixels = nullptr;
			CHECK(!gfxvk::sub_141DA50E0(&images[1]), "a fallback from nothing");
			ReleaseBoth(images[0].fallbackTexture, images[1].fallbackTexture);
		}
		else
		{
			void *views[2] = {};
			const bool none = !Random(5);
			BothMake(what, views, [&](void **view, int) { sub_141DEBAB0(view, none ? nullptr : pixels, (int)wide, (int)size, (int)wide * 4, 0x1C); }, {0});
			ReleaseBoth(views[0], views[1]);
		}
		if (kind < 6)
			ReleaseBoth(images[0].texture, images[1].texture);

		// buffers
		static GfxBuffer buffers[2];
		memset(buffers, 0, sizeof(buffers));
		static const unsigned int bufferFlags[] = {0, GFX_BUFFER_DYNAMIC, GFX_BUFFER_IMMUTABLE, GFX_BUFFER_CONSTANT | GFX_BUFFER_DYNAMIC, GFX_BUFFER_READ_WRITE,
			GFX_BUFFER_READ_WRITE | GFX_BUFFER_COUNTER, GFX_BUFFER_READ_WRITE | GFX_BUFFER_RAW, GFX_BUFFER_READ_WRITE | GFX_BUFFER_INDIRECT,
			GFX_BUFFER_RAW, GFX_BUFFER_INDIRECT, GFX_BUFFER_IMMUTABLE | GFX_BUFFER_RAW, GFX_BUFFER_READ_WRITE | GFX_BUFFER_INDIRECT | GFX_BUFFER_COUNTER};
		const unsigned int kindOfBuffer = bufferFlags[Random(sizeof(bufferFlags) / sizeof(int))];
		const int stride = 4 * (1 + (int)Random(20)), count = 1 + (int)Random(100);
		const bool written = kindOfBuffer & GFX_BUFFER_READ_WRITE && Random(4), read = !(kindOfBuffer & GFX_BUFFER_CONSTANT) && Random(4);
		snprintf(what, sizeof(what), "round %d, buffer %X, %d of %d", round, kindOfBuffer, count, stride);
		BothMake(what, buffers, [&](GfxBuffer *buffer, int) { R_CreateGfxBuffer(buffer, kindOfBuffer, pixels, stride, count, written, read); },
			{offsetof(GfxBuffer, buffer), offsetof(GfxBuffer, rwView), offsetof(GfxBuffer, view)});
		ReleaseBoth(buffers[0].buffer, buffers[1].buffer), ReleaseBoth(buffers[0].rwView, buffers[1].rwView), ReleaseBoth(buffers[0].view, buffers[1].view);
		struct Kept { GfxBuffer words, texels; void *indices; };
		static Kept kept[2];
		const int bytes = 8 + (int)Random(500);
		snprintf(what, sizeof(what), "round %d, kept buffers of %d", round, bytes);
		BothMake(what, kept, [&](Kept *k, int) {
			const void *data = pixels;
			sub_141D7F210(nullptr, &data, &bytes);
			sub_141D7EE20(nullptr, pixels + 7, bytes, pixels, 2 * bytes);
			*k = {unk_14A32C240, unk_14A32C210, unk_14A32C238};
		}, {offsetof(Kept, words.buffer), offsetof(Kept, words.view), offsetof(Kept, texels.buffer), offsetof(Kept, texels.view), offsetof(Kept, indices)});
		for (u32 at : {(u32)offsetof(Kept, words.buffer), (u32)offsetof(Kept, words.view), (u32)offsetof(Kept, texels.buffer), (u32)offsetof(Kept, texels.view), (u32)offsetof(Kept, indices)})
			ReleaseBoth(*(void **)((char *)&kept[0] + at), *(void **)((char *)&kept[1] + at));

		// render targets
		static GfxRenderTarget targets[2];
		static void *depthViews[2][16], *slicesOf[2][16];
		memset(targets, 0, sizeof(targets));
		memset(depthViews, 0, sizeof(depthViews)), memset(slicesOf, 0, sizeof(slicesOf));
		const bool cube = !Random(4);
		const u32 slices = cube ? 6 * (1 + Random(2)) : Random(2) ? 1 : 1 + Random(9), resolution = Random(8), colors = 1 + Random(3);
		static const int colorFormats[] = {0x1C, 0x1D, 0x18, 0x0A, 0x1A, 0x29, 0x31, 0x22};
		for (int i = 0; i < 2; i++)
		{
			GfxRenderTarget *t = &targets[i];
			t->isCube = cube;
			t->slices = (unsigned short)slices;
			t->resolutions[resolution].width = (unsigned short)(cube ? size : wide), t->resolutions[resolution].height = (unsigned short)size;
		}
		targets[0].flags = targets[1].flags = Random(2) ? RENDER_TARGET_UINT_WRITES : 0;
		targets[0].depthFormat = targets[1].depthFormat = depthFormats[Random(4)];
		for (u32 c = 0; c < colors; c++)
			targets[0].colorFormat[c] = targets[1].colorFormat[c] = colorFormats[Random(8)];
		snprintf(what, sizeof(what), "round %d, target %X %X %X, flags %X, %u slices%s, depth %X", round, targets[0].colorFormat[0], targets[0].colorFormat[1],
			targets[0].colorFormat[2], targets[0].flags, slices, cube ? " of cubes" : "", targets[0].depthFormat);
		const u32 parts = resolution * (u32)sizeof(GfxResolutionParts);
		struct Whole { GfxRenderTarget target; void *depth[16], *slices[16]; };
		static Whole whole[2];
		for (int i = 0; i < 2; i++)
			whole[i].target = targets[i];
#define V(field, i) (u32)(parts + offsetof(GfxResolutionParts, field) + (i) * 8)
#define D(field, i) (u32)(offsetof(Whole, field) + (i) * 8)
		BothMake(what, whole, [&](Whole *w, int side) {
			GfxResolutionParts *p = &w->target.resolutions[resolution];
			p->depthViews = depthViews[side], p->sliceTextures[RT_DEPTH] = slicesOf[side];
			for (u32 c = 0; c < colors; c++)
				sub_141DD24F0(&w->target, (int)c, resolution);
			sub_141DD26A0(&w->target, resolution);
			memcpy(w->depth, depthViews[side], sizeof(w->depth)), memcpy(w->slices, slicesOf[side], sizeof(w->slices));
			p->depthViews = nullptr, p->sliceTextures[RT_DEPTH] = nullptr;
		}, {V(colorViews, 0), V(colorViews, 1), V(colorViews, 2), V(colorViews, 3), V(colorViews, 4), V(colorViews, 5), V(colorViews, 6), V(colorViews, 7),
			V(textures, 0), V(textures, 1), V(textures, 2), V(textures, 3), V(textures, 4), V(rwTextures, 2), V(rwTextures, 3), V(rwTextures, 4),
			D(depth, 0), D(depth, 1), D(depth, 2), D(depth, 3), D(depth, 4), D(depth, 5), D(depth, 6), D(depth, 7), D(depth, 8), D(depth, 9), D(depth, 10), D(depth, 11), D(depth, 12),
			D(slices, 0), D(slices, 1), D(slices, 2), D(slices, 3), D(slices, 4), D(slices, 5), D(slices, 6), D(slices, 7), D(slices, 8), D(slices, 9), D(slices, 10), D(slices, 11), D(slices, 12)});
	}

	// the back buffer, made again at another size
	static GfxRenderTarget back[2];
	void *buffers[2] = {};
	for (int again = 0; again < 2; again++)
	{
		vidConfig_displayWidth = 64 >> again, vidConfig_displayHeight = 32;
		const D3D11_TEXTURE2D_DESC desc = {64u >> again, 32, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, 1, 0, 0, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0, 0};
		s_fakeSwapBuffer = MakeFake(DEV_CreateTexture2D, nullptr, &desc, sizeof(desc));
		for (int i = 0; i < 2; i++)
			memset(&back[i].resolutions[0].textures, 0, sizeof(back[i].resolutions[0].textures));
		void **depths[2] = {back[0].resolutions[0].depthViews, back[1].resolutions[0].depthViews};
		BothMake("the back buffer", back, [&](GfxRenderTarget *target, int side) {
			dx_backBuffer = buffers[side];
			target->resolutions[0].depthViews = again ? depths[side] : nullptr;
			sub_141DD27B0(target);
			buffers[side] = dx_backBuffer;
			for (GfxResolutionParts &p : target->resolutions)
			{
				CHECK((again && &p != &target->resolutions[0]) || (p.depthViews == &p.depthView && p.depthViewCount == 1), "the back buffer's depth views");
				p.depthViews = nullptr;
			}
		}, {offsetof(GfxResolutionParts, textures) + RT_COLOR0 * 8, offsetof(GfxResolutionParts, colorViews), offsetof(GfxResolutionParts, depthView)});
		for (int i = 0; i < 2; i++)
			back[i].resolutions[0].depthViews = &back[i].resolutions[0].depthView;
	}

	// images from their pixels, read back; then streamed: a level more, a level less
	UseVulkan(true);
	dx_device = dx_context = s_context;
	static const struct { MapType type; int format; u32 width, height, depth, levels; } shapes[] = {
		{MAPTYPE_2D, 0x1C, 16, 8, 1, 5}, {MAPTYPE_2D, 0x47, 32, 16, 1, 6}, {MAPTYPE_2D, 0x62, 20, 12, 1, 3}, {MAPTYPE_2D_ARRAY, 0x31, 8, 8, 5, 3},
		{MAPTYPE_3D, 0x1C, 8, 4, 6, 4}, {MAPTYPE_3D, 0x3D, 5, 3, 1, 1}, {MAPTYPE_CUBE, 0x0A, 8, 8, 1, 4}, {MAPTYPE_CUBE_ARRAY, 0x1C, 4, 4, 3, 3}, {MAPTYPE_CUBE_ARRAY, 0x4D, 16, 16, 2, 3}};
	for (const auto &shape : shapes)
	{
		static GfxImage image;
		memset(&image, 0, sizeof(image));
		image.mapType = shape.type, image.format = shape.format, image.width = (unsigned short)shape.width, image.height = (unsigned short)shape.height;
		image.depth = (unsigned short)shape.depth, image.levelCount = (unsigned char)shape.levels, image.pixels = pixels;
		sub_141DA6290(&image);
		CHECK(image.texture, "an image from pixels: %s", gfxVk.error);
		GfxTextureObject *made = (GfxTextureObject *)((GfxViewObject *)image.texture)->resource;
		const u32 faces = shape.type == MAPTYPE_CUBE || shape.type == MAPTYPE_CUBE_ARRAY ? 6 : 1;
		const u32 slices = shape.type == MAPTYPE_2D_ARRAY || shape.type == MAPTYPE_CUBE_ARRAY ? shape.depth : 1;
		const u8 *at = pixels, *levelAt[8] = {};
		u32 levelSize[8] = {};
		char what[64];
		snprintf(what, sizeof(what), "map type %u, format %X", (u32)shape.type, shape.format);
		for (u32 level = 0; level < shape.levels; level++)
		{
			const VkExtent3D e = GfxVkImage_LevelExtent(&made->image, level);
			levelSize[level] = (u32)sub_141DA6B30(shape.format, e.width, e.height, e.depth), levelAt[level] = at;
			for (u32 face = 0; face < faces; face++)
				for (u32 slice = 0; slice < slices; slice++, at += levelSize[level])
					CheckLevel(what, made, level, slice * faces + face, at, levelSize[level]);
		}
		if (shape.type != MAPTYPE_2D || shape.width % 4 || shape.levels < 4)
			continue;
		Image_Create2DTextureArray(&image, shape.width * 2, shape.height * 2, 1, shape.levels + 1, 0, shape.format, nullptr);
		made = (GfxTextureObject *)((GfxViewObject *)image.texture)->resource;
		for (u32 level = 0; level < shape.levels; level++)
			CheckLevel("grown", made, level + 1, 0, levelAt[level], levelSize[level]);
		// with the frame between, so that it is the frame's own work that reads it before
		Image_Create2DTextureArray(&image, shape.width / 2, shape.height / 2, 1, shape.levels - 1, 0, shape.format, nullptr);
		Image_Create2DTextureArray(&image, shape.width / 4, shape.height / 4, 1, shape.levels - 2, IMAGE_READ_WRITE * (shape.format == 0x1C), shape.format, nullptr);
		Image_Create2DTextureArray(&image, shape.width / 2, shape.height / 2, 1, shape.levels - 1, IMAGE_READ_WRITE * (shape.format == 0x1C), shape.format, nullptr);
		made = (GfxTextureObject *)((GfxViewObject *)image.texture)->resource;
		for (u32 level = 2; level < shape.levels; level++)
			CheckLevel("streamed", made, level - 1, 0, levelAt[level], levelSize[level]);
		GfxObject_Release((GfxObject *)image.texture);
	}
	// what nothing was given for reads as zero, though its memory was used before
	for (u32 i = 0; i < 8; i++)
	{
		static const u8 zeros[64 * 64 * 4] = {};
		static GfxImage image;
		image.texture = nullptr;
		const D3D11_SUBRESOURCE_DATA init = {pixels, 256, 0};
		Image_Create2DTextureArray(&image, 64, 64, 1, 1, 0, 0x1C, i & 1 ? nullptr : &init);
		CheckLevel("new", (GfxTextureObject *)((GfxViewObject *)image.texture)->resource, 0, 0, i & 1 ? zeros : pixels, sizeof(zeros));
		GfxObject_Release((GfxObject *)image.texture);
		s_context->EndFrame(), s_context->BeginFrame();
		s_context->EndFrame(), s_context->BeginFrame();
	}
	for (u32 i = 0; i < 4; i++)
	{
		static GfxBuffer buffer;
		R_CreateGfxBuffer(&buffer, i & 1 ? GFX_BUFFER_READ_WRITE : GFX_BUFFER_IMMUTABLE, pixels, 16, 4096, i & 1, true);
		VkCommandBuffer cmd = s_context->device.Commands();
		const VkBufferCopy copy = {0, 0, 65536};
		s_context->device.EndPass();
		vk.CmdCopyBuffer(cmd, GfxBufferObject_Use((GfxBufferObject *)buffer.buffer)->buffer, s_readback.buffer, 1, &copy);
		s_context->EndFrame();
		vk.DeviceWaitIdle(gfxVk.device);
		for (u32 at = 0; at < 65536; at++)
			if (((u8 *)s_readback.allocation.mapped)[at] != (i & 1 ? 0 : pixels[at]))
			{
				CHECK(false, "a new buffer differs at byte %u", at);
				break;
			}
		s_context->BeginFrame();
		GfxObject_Release((GfxObject *)buffer.view), GfxObject_Release((GfxObject *)buffer.rwView), GfxObject_Release((GfxObject *)buffer.buffer);
		s_context->EndFrame(), s_context->BeginFrame();
		s_context->EndFrame(), s_context->BeginFrame();
	}
	// every level when none are asked for
	const D3D11_TEXTURE2D_DESC full = {20, 70, 0, 1, 0x1C, 1, 0, 0, D3D11_BIND_SHADER_RESOURCE, 0, 0};
	void *made = nullptr;
	R_CreateTexture2DEx(&full, nullptr, &made, 0);
	CHECK(made && ((GfxTextureObject *)made)->image.mipLevels == 7, "a full set of levels");
	GfxObject_Release((GfxObject *)made);

	Create2DTest();
	CreateSceneTest();

	// a target drawn to in this frame, replaced in this frame: the copy comes after the drawing
	static GfxImage image;
	memset(&image, 0, sizeof(image));
	Image_Create2DTextureArray(&image, 16, 16, 1, 1, IMAGE_RENDER_TARGET, 0x1C, nullptr);
	const float red[4] = {1, 0, 0, 1};
	s_context->device.ClearColor(&((GfxTextureObject *)((GfxViewObject *)image.texture)->resource)->image, red);
	Image_Create2DTextureArray(&image, 32, 32, 1, 2, IMAGE_RENDER_TARGET, 0x1C, nullptr);
	static u8 reds[16 * 16 * 4];
	for (u32 i = 0; i < sizeof(reds); i++)
		reds[i] = i % 4 == 0 || i % 4 == 3 ? 255 : 0;
	CheckLevel("a target's successor", (GfxTextureObject *)((GfxViewObject *)image.texture)->resource, 1, 0, reds, sizeof(reds));
	GfxObject_Release((GfxObject *)image.texture);

	// a texture this frame already reads, streamed: its copy goes ahead of the frame and must leave it as the frame found it
	memset(&image, 0, sizeof(image));
	const D3D11_SUBRESOURCE_DATA first = {pixels, 64, 0};
	Image_Create2DTextureArray(&image, 16, 16, 1, 1, 0, 0x1C, &first);
	GfxTextureObject *old = (GfxTextureObject *)((GfxViewObject *)image.texture)->resource;
	GfxVkImage_Transition(s_context->device.Commands(), &old->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	GfxVkImage_Transition(s_context->device.Commands(), &old->image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	Image_Create2DTextureArray(&image, 32, 32, 1, 2, 0, 0x1C, nullptr);
	CheckLevel("streamed while read", (GfxTextureObject *)((GfxViewObject *)image.texture)->resource, 1, 0, pixels, 1024);
	// and streamed between two frames, the old one let go of at once
	s_context->EndFrame();
	Image_Create2DTextureArray(&image, 16, 16, 1, 1, 0, 0x1C, nullptr);
	s_context->BeginFrame();
	s_context->EndFrame();
	s_context->BeginFrame();
	CheckLevel("streamed between frames", (GfxTextureObject *)((GfxViewObject *)image.texture)->resource, 0, 0, pixels, 1024);
	GfxObject_Release((GfxObject *)image.texture);
	s_context->EndFrame();
	vk.DeviceWaitIdle(gfxVk.device);
	return s_failures;
}

// ---- the window ---------------------------------------------------------------------------------------------
static PFN_vkCreateSwapchainKHR s_createSwapchain;
static PFN_vkCmdBlitImage s_blitImage;
static PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR s_surfaceCapabilities;
static PFN_vkAcquireNextImageKHR s_acquire;
static PFN_vkQueuePresentKHR s_present;
static PFN_vkQueueSubmit2 s_submit;
static VkExtent2D s_surfaceSize = {0xFFFFFFFF, 0xFFFFFFFF};  // what the window says its images must be; all ones: whatever we like
static u32 s_swapChains, s_presents, s_blits, s_submits, s_outOfDate, s_submitsAtAcquire;
static bool s_suboptimal, s_loseDevice;
static VkExtent2D s_shown;
static VkFilter s_filter;

static VkResult VKAPI_PTR CreateSwapchain(VkDevice device, const VkSwapchainCreateInfoKHR *info, const VkAllocationCallbacks *a, VkSwapchainKHR *out)
{
	VkSwapchainCreateInfoKHR readable = *info;
	readable.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;  // for the test to see what was shown
	s_swapChains++;
	return s_createSwapchain(device, &readable, a, out);
}
static VkResult VKAPI_PTR SurfaceCapabilities(VkPhysicalDevice gpu, VkSurfaceKHR surface, VkSurfaceCapabilitiesKHR *caps)
{
	const VkResult result = s_surfaceCapabilities(gpu, surface, caps);
	caps->currentExtent = s_surfaceSize;
	return result;
}
static VkResult VKAPI_PTR Acquire(VkDevice device, VkSwapchainKHR swapchain, uint64_t timeout, VkSemaphore semaphore, VkFence fence, u32 *index)
{
	s_submitsAtAcquire = s_submits;
	if (s_outOfDate)
	{
		s_outOfDate--;
		return VK_ERROR_OUT_OF_DATE_KHR;
	}
	const VkResult result = s_acquire(device, swapchain, timeout, semaphore, fence, index);
	return result == VK_SUCCESS && s_suboptimal ? VK_SUBOPTIMAL_KHR : result;
}
static VkResult VKAPI_PTR QueuePresent(VkQueue queue, const VkPresentInfoKHR *info)
{
	s_presents++;
	return s_present(queue, info);
}
static VkResult VKAPI_PTR QueueSubmit(VkQueue queue, u32 count, const VkSubmitInfo2 *submits, VkFence fence)
{
	s_submits++;
	return s_loseDevice ? VK_ERROR_DEVICE_LOST : s_submit(queue, count, submits, fence);
}
// Also copies what the window's image got to the readback buffer.
static void VKAPI_PTR BlitImage(VkCommandBuffer cmd, VkImage from, VkImageLayout fromLayout, VkImage to, VkImageLayout toLayout, u32 count,
	const VkImageBlit *blits, VkFilter filter)
{
	s_blitImage(cmd, from, fromLayout, to, toLayout, count, blits, filter);
	s_blits++;
	s_filter = filter;
	s_shown = {(u32)blits->dstOffsets[1].x, (u32)blits->dstOffsets[1].y};
	GfxVkImage image = {};
	image.image = to;
	image.aspect = VK_IMAGE_ASPECT_COLOR_BIT;
	image.layout = toLayout;
	GfxVkImage_Transition(cmd, &image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	VkBufferImageCopy copy = {};
	copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
	copy.imageExtent = {s_shown.width, s_shown.height, 1};
	vk.CmdCopyImageToBuffer(cmd, to, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s_readback.buffer, 1, &copy);
	GfxVkImage_Transition(cmd, &image, toLayout);
}

static u8 s_picture[256 * 256 * 4];
static void ResizeBackBuffer(u32 width, u32 height)
{
	vidConfig_displayWidth = (int)width, vidConfig_displayHeight = (int)height;
	sub_141DD27B0(&s_targets[RENDER_TARGET_BACK_BUFFER]);
}

// A new picture on the back buffer, presented; what the window gets must be that picture, at the window's size.
static bool ShowPicture(const char *what, u32 windowWidth, u32 windowHeight)
{
	const u32 width = (u32)vidConfig_displayWidth, height = (u32)vidConfig_displayHeight;
	for (u32 i = 0; i < width * height * 4; i++)
		s_picture[i] = (u8)Random(256);
	const GfxVkPixels pixels = {s_picture, width * 4, width * height * 4};
	GfxVkImageParms parms = {};
	parms.format = VK_FORMAT_R8G8B8A8_UNORM;
	parms.width = width, parms.height = height, parms.depth = parms.mipLevels = parms.arrayLayers = 1;
	parms.samples = VK_SAMPLE_COUNT_1_BIT;
	parms.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	GfxTextureObject *picture = GfxTextureObject_Create(&parms, &pixels);
	s_context->device.CopyImage(&((GfxTextureObject *)dx_backBuffer)->image, &picture->image);
	GfxObject_Release(picture);
	const u32 blits = s_blits, presents = s_presents, submits = s_submits;
	const u64 frame = gfxVk.frameNumber;
	memset(s_readback.allocation.mapped, 0xCC, 1 << 20);
	dx_stereoActivated = true;
	gfxvk::sub_141D46720();
	CHECK(gfxVk.frameNumber == frame + 1 && gfxVk.recording && s_context->device.Commands(), "%s: the next frame isn't open", what);
	CHECK(!dx_stereoActivated, "%s: 3D Vision", what);
	if (s_blits == blits)
	{
		CHECK(s_presents == presents && !GfxVk_LastPresented(), "%s: presented without a picture", what);
		return false;
	}
	CHECK(s_presents == presents + 1 && GfxVk_LastPresented(), "%s: not presented", what);
	CHECK(s_submitsAtAcquire > submits, "%s: the window was asked for an image before the GPU had the frame", what);
	CHECK(s_shown.width == windowWidth && s_shown.height == windowHeight && gfxVk.swap.extent.width == windowWidth
		&& gfxVk.swap.extent.height == windowHeight, "%s: shown at %ux%u", what, s_shown.width, s_shown.height);
	vk.DeviceWaitIdle(gfxVk.device);
	if (width != windowWidth || height != windowHeight)
	{
		CHECK(s_filter == VK_FILTER_LINEAR, "%s: scaled without filtering", what);
		return true;
	}
	const u8 *got = (const u8 *)s_readback.allocation.mapped;
	const bool bgr = gfxVk.swap.format.format == VK_FORMAT_B8G8R8A8_UNORM;
	for (u32 i = 0; i < width * height * 4; i++)
	{
		const u32 from = bgr && i % 4 != 3 ? i - i % 4 + 2 - i % 4 : i;
		if (got[from] != s_picture[i])
		{
			CHECK(false, "%s: byte %u is %u, drawn %u", what, i, got[from], s_picture[i]);
			break;
		}
	}
	return true;
}

static void *AskElsewhere(void *query)
{
	int result = 0x55;
	const u64 submitted = gfxVk.frameTimeline.submitted;
	const int answer = sub_141D45380(query, &result, 4);
	CHECK(answer == 1 && result == 0x55, "another thread was told %d about work the GPU doesn't have", answer);
	CHECK(gfxVk.frameTimeline.submitted == submitted, "another thread sent the frame");
	return nullptr;
}

static bool Wait(void *query, u32 size)
{
	for (u32 i = 0; i < 10000000; i++)
	{
		long long value = -1;
		const int answer = sub_141D45380(query, size ? &value : nullptr, size);
		if (answer == 0)
		{
			CHECK(value == (size == 0 ? -1ll : size == 4 ? (long long)0xFFFFFFFF00000001ull : 1), "a query's value of %u bytes is %llx", size, value);
			return true;
		}
		CHECK(answer == 1 && value == -1, "a query not there yet answered %d", answer);
	}
	return false;
}

static void QueryTest()
{
	// six meshes, each with the fence of a frame; the fences there already are kept
	static GfxMeshData meshes[6];
	unk_148705520[2] = GfxQueryObject_Create();
	void *kept = unk_148705520[2];
	sub_141DC9850(meshes, 60, 100, 32, nullptr);
	CHECK(unk_148705520[2] == kept && !((GfxQueryObject *)kept)->point, "a fence that was there");
	for (u32 i = 0; i < 6; i++)
	{
		bool zero = true;
		for (u32 at = 0; at < 4096; at++)
			zero &= !meshes[i].vb.verts[at];
		CHECK(zero && meshes[i].vb.total == 3200, "mesh %u", i);
		CHECK(Wait(unk_148705520[i], 4), "a new fence is never reached");
	}
	for (u32 i = 0; i < GPU_FENCE_COUNT; i++)
		unk_1486F0F18[i] = GfxQueryObject_Create();

	// in the frame being recorded: another thread is told to wait; this one gets the work sent, and once
	void *query = unk_148705520[0];
	sub_141D452C0(query);
	pthread_t thread;
	pthread_create(&thread, nullptr, AskElsewhere, query);
	pthread_join(thread, nullptr);
	u64 submitted = gfxVk.frameTimeline.submitted;
	CHECK(Wait(query, 4), "never reached");
	CHECK(gfxVk.frameTimeline.submitted == submitted + 1, "%llu sends for one question", gfxVk.frameTimeline.submitted - submitted);
	CHECK(Wait(query, 8) && Wait(query, 0) && gfxVk.frameTimeline.submitted == submitted + 1, "asking again sends nothing");
	// ended in a frame that is over
	sub_141D452C0(query);
	gfxvk::sub_141D46720();
	submitted = gfxVk.frameTimeline.submitted;
	CHECK(Wait(query, 4) && gfxVk.frameTimeline.submitted == submitted, "a frame sent needs no sending");
	// between frames: everything sent so far
	s_context->EndFrame();
	sub_141D452C0(query);
	CHECK(((GfxQueryObject *)query)->point == gfxVk.frameTimeline.submitted, "a point between frames");
	CHECK(Wait(query, 4), "never reached");
	s_context->BeginFrame();
	// the GPU can't be past what waits for the CPU: a timeline of our own holds it
	VkSemaphoreTypeCreateInfo type = {VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
	type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
	VkSemaphoreCreateInfo info = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
	info.pNext = &type;
	VkSemaphore gate;
	vk.CreateSemaphore(gfxVk.device, &info, nullptr, &gate);
	VkSemaphoreSubmitInfo held = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
	held.semaphore = gate;
	held.value = 1;
	held.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	VkSubmitInfo2 submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
	submit.waitSemaphoreInfoCount = 1;
	submit.pWaitSemaphoreInfos = &held;
	s_submit(gfxVk.queue, 1, &submit, VK_NULL_HANDLE);
	void *fences[3];
	unk_1486F0F58 = GPU_FENCE_COUNT - 2;
	for (void *&fence : fences)
		sub_141393620(nullptr, &fence);
	CHECK(fences[0] == unk_1486F0F18[6] && fences[1] == unk_1486F0F18[7] && fences[2] == unk_1486F0F18[0] && unk_1486F0F58 == 1, "the ring of fences");
	submitted = gfxVk.frameTimeline.submitted;
	int data = 7;
	CHECK(sub_141361CA0(nullptr, &fences[0]) == 1 && sub_141361CA0(nullptr, &fences[2]) == 1 && sub_141D45380(fences[1], &data, 4) == 1 && data == 7,
		"a fence the GPU isn't at");
	CHECK(gfxVk.frameTimeline.submitted == submitted + 1, "asked three times, sent once");
	PFN_vkSignalSemaphore signal = (PFN_vkSignalSemaphore)vk.GetDeviceProcAddr(gfxVk.device, "vkSignalSemaphore");
	VkSemaphoreSignalInfo open = {VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO};
	open.semaphore = gate;
	open.value = 1;
	signal(gfxVk.device, &open);
	CHECK(Wait(fences[2], 4) && !sub_141361CA0(nullptr, &fences[0]) && !sub_141361CA0(nullptr, &fences[1]), "the fences are passed");
	// loads go round a few batches: one still with the GPU is waited for before it is filled again
	held.value = 2;
	s_submit(gfxVk.queue, 1, &submit, VK_NULL_HANDLE);
	static struct { PFN_vkSignalSemaphore signal; VkSemaphore gate; volatile bool open; } later;
	later = {signal, gate, false};
	pthread_create(&thread, nullptr, [](void *) -> void * {
		usleep(200000);
		later.open = true;
		VkSemaphoreSignalInfo info = {VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO};
		info.semaphore = later.gate;
		info.value = 2;
		later.signal(gfxVk.device, &info);
		return nullptr;
	}, nullptr);
	GfxBufferObject *loaded[GFXVK_LOADS + 1];
	for (u32 i = 0; i <= GFXVK_LOADS; i++)
	{
		CHECK(i == GFXVK_LOADS || !later.open, "a load waited for the GPU");
		loaded[i] = GfxBufferObject_Create(64, false, s_picture);
		GfxVk_FlushLoads();
	}
	CHECK(later.open, "a batch of loads was filled again while the GPU had it");
	pthread_join(thread, nullptr);
	for (GfxBufferObject *buffer : loaded)
		GfxObject_Release(buffer);
	void *none = nullptr;
	CHECK(!sub_141361CA0(nullptr, &none), "no fence is a passed one");
	vk.DeviceWaitIdle(gfxVk.device);
	vk.DestroySemaphore(gfxVk.device, gate, nullptr);
}

// The window changes size: the original's steps, but for the calls to Direct3D's swap chain.
static void ResizeTest()
{
	static GfxRenderTarget made[2][RENDER_TARGET_COUNT];
	static char logs[2][sizeof(s_log)];
	u32 statistics[2];
	static const void *fake = s_nullMethods;
	void *context = dx_context, *swapChain = dx_swapChain;
	for (u32 round = 0; round < 5; round++)
	{
		for (int side = 0; side < 2; side++)
		{
			gfx_renderTargetState = made[side];
			memset(made[side], 0, sizeof(made[side]));
			GfxTextureObject *texture = MakeTexture(VK_FORMAT_R8G8B8A8_UNORM, 8, 1, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, nullptr);
			for (u32 i = 0; i < RENDER_TARGET_COUNT; i++)
			{
				GfxRenderTarget *target = &made[side][i];
				target->numColorRenderTargets = 1;
				target->fromImage = i % 7 == 5;
				target->flags = i % 9 == 8 ? RENDER_TARGET_KEEP : 0;
				for (u32 j = 0; j < 2; j++)
				{
					target->resolutions[j].width = 8;
					target->resolutions[j].textures[RT_COLOR0] = ViewOf(texture);
					target->resolutions[j].colorViews[0] = GfxTargetObject_Create(texture, texture->image.format, 0, 0, 1);
					target->resolutions[j].depthViews = &target->resolutions[j].depthView;
				}
			}
			vidConfig_displayWidth = 64, vidConfig_displayHeight = 64;
			s_windowWidth = round == 1 ? 80 : 64, s_windowHeight = round == 2 ? 80 : 64;
			s_messages = 3;
			dx_windowHwnd = round == 3 ? nullptr : (HWND)1;
			dx_backBuffer = texture;
			dx_videoChangeCallback = round == 4 ? nullptr : +[](bool changed) { Log("changed %d;", changed); };
			dx_context = side ? context : (void *)&fake;
			dx_swapChain = side ? swapChain : (void *)&fake;
			s_statistics = s_statisticsHash = 0;
			s_log[0] = 0;
			gfxVk.swap.stale = false;
			side ? gfxvk::sub_141DAD0C0() : ::sub_141DAD0C0();
			statistics[side] = s_statistics * 31 + s_statisticsHash;
			memcpy(logs[side], s_log, sizeof(s_log));
			if (round == 3)
				CHECK(dx_backBuffer == texture && !gfxVk.swap.stale, "a resize without a window");
			else
				CHECK(!dx_backBuffer && gfxVk.swap.stale == (side == 1), "after a resize: %p", dx_backBuffer);
			// what is kept still has its views, everything else has been let go of
			for (u32 i = 0; i < RENDER_TARGET_COUNT; i++)
			{
				const bool kept = i % 7 == 5 || i % 9 == 8 || round == 3;
				CHECK((made[side][i].resolutions[1].textures[RT_COLOR0] != nullptr) == kept && made[side][i].numColorRenderTargets == (kept ? 1 : 0),
					"target %u after a resize", i);
			}
		}
		CHECK(!strcmp(logs[0], logs[1]) && statistics[0] == statistics[1], "a resize, round %u:\n%s\nthe original's:\n%s", round, logs[1], logs[0]);
	}
	CHECK(strstr(logs[1], "parms, back buffer 0;store;translate;dispatch;quit;translate;dispatch;translate;dispatch;targets 32 32 64 64 1 0;5010;BFA0;"),
		"a resize's steps: %s", logs[1]);
	gfx_renderTargetState = s_targets;
	dx_context = context;
	dx_swapChain = swapChain;
}

// The built-in low latency mode around frames the GPU is slow with, handed to a render thread as the game's are
// (r_latency.cpp): each keeps its number to its present, the pacer hears of every one, and the main thread comes to wait before
// it begins a frame instead of at the hand-over.
static char s_frontEnds[2];
static sem_t s_handed, s_ready;
static u64 s_numbers[2];                  // the frame in each, 0 for a picture without a number
static const char *s_published;           // null: the end
static void *RenderThread(void *)
{
	const float color[4] = {0, 1, 0, 1};
	for (;;)
	{
		sem_wait(&s_handed);
		const char *frontEnd = s_published;
		if (!frontEnd)
			return nullptr;
		const u32 which = (u32)(frontEnd - s_frontEnds);
		R_VkFrameDrawn(&s_frontEnds[!which]);
		CHECK(!gfxVk.latency.drawn, "the other buffer's frame is this one");
		R_VkFrameDrawn(frontEnd);
		R_VkFrameDrawn(frontEnd);  // from each part of the frame
		const u64 number = s_numbers[which], before = gfxVk.latency.presented;
		CHECK(gfxVk.latency.drawn == number, "frame %llu drawn as %llu", number, gfxVk.latency.drawn);
		for (u32 k = 0; k < 12; k++)
			s_context->device.ClearColor(&((GfxTextureObject *)dx_backBuffer)->image, color);
		gfxvk::sub_141D46720();
		CHECK(number ? gfxVk.latency.presented == number : gfxVk.latency.presented > before, "frame %llu presented as %llu", number, gfxVk.latency.presented);
		CHECK(!gfxVk.latency.drawn, "a frame's number stays");
		sem_post(&s_ready);
	}
}

static void HandOver(u32 which, u64 number)
{
	R_VkRenderThreadWait(false);
	sem_wait(&s_ready);
	R_VkRenderThreadWait(true);
	R_VkFrameHandedOver(&s_frontEnds[which]);
	s_numbers[which] = number;
	s_published = &s_frontEnds[which];
	sem_post(&s_handed);
}

static void LatencyTest()
{
	static const int s_mode = 1, s_off = 0;
	s_realClock = true;
	r_lowLatency = (const dvar_t *)&s_mode;
	R_VkFrameStart();  // before it is started: nothing
	CHECK(!gfxVk.latency.mode, "a mode without the renderer");
	R_VkInitLatency();
	sem_init(&s_handed, 0, 0);
	sem_init(&s_ready, 0, 1);
	pthread_t thread;
	pthread_create(&thread, nullptr, RenderThread, nullptr);
	u32 which = 0;
	for (u32 i = 0; i < 120; i++)
	{
		R_VkFrameStart();
		CHECK(gfxVk.latency.mode == GFXVK_LATENCY_BUILT_IN, "mode %u", gfxVk.latency.mode);
		HandOver(which ^= 1, gfxVk.latency.number);
		for (u32 k = 0; i % 40 == 39 && k < 3; k++)
			HandOver(which ^= 1, 0);  // more pictures in the same frame, as a loading screen's
	}
	CHECK(s_paced > 60, "the pacer waited %u times", s_paced);
	r_lowLatency = (const dvar_t *)&s_off;
	const u32 paced = s_paced;
	R_VkFrameStart();
	CHECK(!gfxVk.latency.mode && s_paced == paced, "off, but it waits");
	sem_wait(&s_ready);
	s_published = nullptr;
	sem_post(&s_handed);
	pthread_join(thread, nullptr);
	R_VkShutdownLatency();
	s_realClock = false;
}

static int PresentTest(u64 seed)
{
	s_random = seed * 104729 + 3;
	MakeDirect3D();
	s_createSwapchain = vk.CreateSwapchainKHR, vk.CreateSwapchainKHR = CreateSwapchain;
	s_blitImage = vk.CmdBlitImage, vk.CmdBlitImage = BlitImage;
	s_surfaceCapabilities = vk.GetPhysicalDeviceSurfaceCapabilitiesKHR, vk.GetPhysicalDeviceSurfaceCapabilitiesKHR = SurfaceCapabilities;
	s_acquire = vk.AcquireNextImageKHR, vk.AcquireNextImageKHR = Acquire;
	s_present = vk.QueuePresentKHR, vk.QueuePresentKHR = QueuePresent;
	s_submit = vk.QueueSubmit2, vk.QueueSubmit2 = QueueSubmit;
	UseVulkan(true);
	dx_device = dx_context = s_context = GfxContext_Create();
	s_context->BeginFrame();
	CHECK(GfxVkBuffer_Create(&s_readback, 1 << 20, VK_BUFFER_USAGE_TRANSFER_DST_BIT, GFXVK_MEMORY_SHARED), "readback");
	ResizeBackBuffer(64, 48);
	CHECK(!ShowPicture("before there is a window", 0, 0), "shown without a window");
	CHECK(GfxVk_AttachWindow(nullptr), "the window: %s", gfxVk.error);
	CHECK(!ShowPicture("before there is a swap chain", 0, 0), "shown without a swap chain");
	dx_swapChain = GfxSwapChainObject_Create();
	for (u32 i = 0; i < 7; i++)
		CHECK(ShowPicture("a frame", 64, 48), "not shown");
	CHECK(s_swapChains == 1, "%u swap chains for seven frames", s_swapChains);
	VkPresentModeKHR modes[16];
	u32 count = 16;
	vk.GetPhysicalDeviceSurfacePresentModesKHR(gfxVk.gpu, gfxVk.swap.surface, &count, modes);
	bool immediate = false;
	for (u32 i = 0; i < count; i++)
		immediate |= modes[i] == VK_PRESENT_MODE_IMMEDIATE_KHR;
	CHECK(immediate == (gfxVk.swap.presentMode == VK_PRESENT_MODE_IMMEDIATE_KHR), "V-Sync off presents in mode %d", gfxVk.swap.presentMode);
	s_vsync = 1;
	for (u32 i = 0; i < 3; i++)
		CHECK(ShowPicture("V-Sync", 64, 48), "not shown");
	CHECK(gfxVk.swap.presentMode == VK_PRESENT_MODE_FIFO_KHR && s_swapChains == 2, "V-Sync on presents in mode %d", gfxVk.swap.presentMode);
	s_vsync = 0;
	CHECK(ShowPicture("V-Sync off again", 64, 48) && gfxVk.swap.presentMode != VK_PRESENT_MODE_FIFO_KHR, "V-Sync stayed on");

	// the game's size changes and the window takes any; then the window has a size of its own
	ResizeBackBuffer(200, 100);
	CHECK(ShowPicture("larger", 200, 100) && ShowPicture("larger", 200, 100) && s_swapChains == 4, "%u swap chains", s_swapChains);
	s_surfaceSize = {100, 50};
	s_outOfDate = 1;
	CHECK(ShowPicture("a smaller window", 100, 50) && s_swapChains == 5, "a window that changed shows the frame at once");
	CHECK(ShowPicture("a smaller window", 100, 50) && s_swapChains == 5, "and keeps its swap chain");
	s_surfaceSize = {200, 100};
	s_outOfDate = 2;
	CHECK(!ShowPicture("a window still changing", 200, 100), "shown in a window that changed twice");
	CHECK(ShowPicture("a window that settled", 200, 100), "not shown");
	const u32 before = s_swapChains;
	s_suboptimal = true;
	CHECK(ShowPicture("an image that no longer fits quite", 200, 100) && s_swapChains == before, "not shown");
	s_suboptimal = false;
	CHECK(ShowPicture("the one after", 200, 100) && s_swapChains == before + 1, "the swap chain isn't made again");
	s_surfaceSize = {0, 0};
	s_outOfDate = 1;
	for (u32 i = 0; i < 4; i++)
		CHECK(!ShowPicture("minimised", 0, 0) && !gfxVk.swap.swapchain && s_swapChains == before + 1, "minimised");
	s_surfaceSize = {200, 100};
	for (u32 i = 0; i < 4; i++)
		CHECK(ShowPicture("back again", 200, 100) && s_swapChains == before + 2, "not back");

	QueryTest();
	ResizeTest();
	ResizeBackBuffer(64, 48);
	s_surfaceSize = {64, 48};
	CHECK(ShowPicture("after a resize", 64, 48), "not shown");
	CHECK(!s_errors, "%u errors", s_errors);
	// swap chains replaced while the GPU is at work on them
	for (u32 i = 0; i < 24; i++)
	{
		s_vsync = i / 3 % 2;
		const float color[4] = {0, 1, 0, 1};
		s_context->device.ClearColor(&((GfxTextureObject *)dx_backBuffer)->image, color);
		gfxvk::sub_141D46720();
	}
	s_vsync = 0;
	ResizeBackBuffer(2048, 2048);
	s_surfaceSize = {512, 512};
	LatencyTest();
	ResizeBackBuffer(64, 48);
	s_surfaceSize = {64, 48};
	s_outOfDate = 1;
	CHECK(ShowPicture("V-Sync off at last", 64, 48), "not shown");
	// everything let go of comes back, however the frames were cut up
	const u64 inUse = GfxVkMemory_BytesInUse();
	for (u32 i = 0; i < 20; i++)
	{
		for (u32 part = 0; part < i; part++)
			s_context->Submit();
		CHECK(ShowPicture("in parts", 64, 48), "not shown");
	}
	for (const GfxVkFrame &frame : gfxVk.frames)
		CHECK(frame.partCount <= 21 && frame.partCapacity <= 24, "%u command buffers for %u parts", frame.partCapacity, frame.partCount);
	CHECK(GfxVkMemory_BytesInUse() == inUse, "memory in use went from %llu to %llu", inUse, GfxVkMemory_BytesInUse());

	vk.DeviceWaitIdle(gfxVk.device);
	void *query = unk_148705520[0];
	sub_141D452C0(query);
	s_loseDevice = true;
	gfxvk::sub_141D46720();
	CHECK(gfxVk.lost && s_errors == 1, "a lost GPU: %u errors", s_errors);
	CHECK(sub_141D45380(query, nullptr, 0) == 0, "the game waits for a GPU that is gone");
	return s_failures;
}

// ---- scenes -------------------------------------------------------------------------------------------------
static const char *s_folder;
static char *ReadShader(const char *name, unsigned int *length)
{
	char path[1024];
	snprintf(path, sizeof(path), "%s/%s.dxbc", s_folder, name);
	FILE *in = fopen(path, "rb");
	if (!in)
		printf("no %s\n", path), exit(1);
	char *data = (char *)malloc(1 << 16);
	*length = (unsigned int)fread(data, 1, 1 << 16, in);
	fclose(in);
	return data;
}

// A shader as the fastfile loaders leave it: name, bytecode at +0x18, its length, and the device object they made.
static char *LoadProgram(const char *name, MaterialShaderProgramLoad **program, char **shader, void (*load)())
{
	char *made = (char *)calloc(1, 0x40);
	unsigned int length;
	*(const char **)made = name;
	*(void **)(made + 0x18) = ReadShader(name, &length);
	*(unsigned int *)(made + 0x20) = length;
	MaterialShaderProgramLoad *header = (MaterialShaderProgramLoad *)calloc(1, sizeof(MaterialShaderProgramLoad));
	header->bytecode = *(void **)(made + 0x18);
	header->length = length;
	*program = header;
	*shader = made;
	unk_14F93C388 = *(char **)(made + 0x18);
	load();
	CHECK(*(void **)(made + SHADER_OBJECT), "%s: %s", name, gfxVk.error);
	return made;
}

struct Scene
{
	Material material;
	Technique technique;
	GfxStateMap stateMap;
	MaterialShaderArgument arguments[8];
	char textures[MATERIAL_TEXTURE_SIZE], samplers[8];
	MaterialVertexDeclaration decl;
	char constants[0x50];
};

// A material drawing with a vertex and a pixel shader: texture 100 with sampler 100 of `image`, the target's size (code
// constant 1) in constant buffer 1, the clear colour (code constant 0x16) in buffer 3 as the tint.
static void MakeScene(Scene *scene, const char *vs, const char *ps, const char *image, u32 blend, u32 depth)
{
	memset(scene, 0, sizeof(*scene));
	char *method = scene->technique.bytes + TECHNIQUE_DRAW_METHODS;
	unk_147C790D0 = method;
	*(int *)(method + PIPELINE_TYPE) = 1;
	*(int *)(method + PIPELINE_TOPOLOGY) = 4;
	*(char **)(method + PIPELINE_VERTEX_SHADER) = LoadProgram(vs, &unk_147C79BA0, &unk_147C79A68, gfxvk::sub_1414A6F20);
	*(char **)(method + PIPELINE_PIXEL_SHADER) = LoadProgram(ps, &unk_147C79498, &unk_147C799A8, gfxvk::sub_1414A6FF0);
	scene->decl.vertexInputCount = 3;
	scene->decl.vertexInputs[0] = 0;
	scene->decl.vertexInputs[1] = 1;
	scene->decl.vertexInputs[2] = 2;
	MaterialVertexDeclaration *decl = &scene->decl;
	gfxvk::Load_BuildVertexDecl(&decl);
	CHECK(decl->layouts[0] && !decl->layouts[1], "vertex layouts: %p %p", decl->layouts[0], decl->layouts[1]);
	*(MaterialVertexDeclaration **)(method + PIPELINE_VERTEX_DECL) = decl;
	MaterialShaderArgument *arg = scene->arguments;
	*arg++ = {MTL_PIXEL_SHADER, MTL_ARG_MATERIAL_TEXTURE, 0, 0, 100, 0};
	*arg++ = {MTL_PIXEL_SHADER, MTL_ARG_MATERIAL_SAMPLER, 0, 0, 100, 0};
	*arg++ = {MTL_VERTEX_SHADER, MTL_ARG_CODE_CONSTANT, 0, 1u << 16, 1, 0};
	*arg++ = {MTL_PIXEL_SHADER, MTL_ARG_CODE_CONSTANT, 16, 3u << 16, CODE_CONSTANT_CLEAR_COLOR, 0};
	method[PIPELINE_ARGUMENT_COUNT] = 4;
	*(void **)(method + PIPELINE_ARGUMENTS) = scene->arguments;
	scene->stateMap.blend[0] = blend | 0xF000000;
	scene->stateMap.depth = depth;
	scene->stateMap.blendState = gfxvk::R_HW_CreateBlendState(&scene->stateMap);
	scene->stateMap.depthStencilState = gfxvk::R_HW_CreateDepthStencilState(&scene->stateMap);
	scene->stateMap.rasterizerState = gfxvk::R_HW_CreateRasterizerState(&scene->stateMap, 1);
	FIELD(scene->technique, TECHNIQUE_STATE_MAP) = &scene->stateMap;
	FIELD(scene->material, 0) = (void *)"scene";
	scene->material.techniqueSet[2 + TECHNIQUE_UNLIT] = &scene->technique;
	FIELD(scene->material, MATERIAL_TECHNIQUE_SET) = scene->material.techniqueSet;
	scene->material.bytes[MATERIAL_TEXTURE_COUNT] = scene->material.bytes[MATERIAL_SAMPLER_COUNT] = 1;
	*(const char **)scene->textures = image;
	*(u32 *)(scene->textures + MATERIAL_TEXTURE_NAME_HASH) = 100;
	FIELD(scene->material, MATERIAL_TEXTURES) = scene->textures;
	*(u32 *)scene->samplers = 100;
	*(u16 *)(scene->samplers + 4) = 1 << 5 | 1 << 7;  // point, clamped
	FIELD(scene->material, MATERIAL_SAMPLERS) = scene->samplers;
	// the material's own constants, for the pixel shader's slot 4: added to the colour
	static const float added[4] = {0, 0, 0.2f, 0};
	*(void **)scene->constants = GfxBufferObject_Create(16, false, added);
	*(u32 *)(scene->constants + MATERIAL_CONSTANTS_SLOT) = 4;
	((void **)(scene->material.bytes + MATERIAL_CONSTANTS + 2 * 16))[TECHNIQUE_UNLIT * 6] = scene->constants;
}

static void SetTint(char *state, float r, float g, float b, float a)
{
	const float tint[4] = {r, g, b, a};
	memcpy(state + STATE_CODE_CONSTANTS + CODE_CONSTANT_CLEAR_COLOR * 16, tint, 16);
	++*(u16 *)(state + STATE_CODE_CONSTANT_VERSIONS + CODE_CONSTANT_CLEAR_COLOR * 2);
}

static u8 s_pixels[256 * 256 * 4];
static const char *s_scene;
static void ReadTarget(GfxContext *context, u32 target, u32 slice)
{
	GfxTargetObject *view = (GfxTargetObject *)s_targets[target].resolutions[0].colorViews[slice];
	GfxVkImage *image = &view->texture->image;
	context->device.EndPass();
	GfxVkImage_Transition(context->device.Commands(), image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
	VkBufferImageCopy copy = {};
	copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, slice, 1};
	copy.imageExtent = image->extent;
	vk.CmdCopyImageToBuffer(context->device.Commands(), image->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s_readback.buffer, 1, &copy);
	context->EndFrame();
	vk.DeviceWaitIdle(gfxVk.device);
	memcpy(s_pixels, s_readback.allocation.mapped, image->extent.width * image->extent.height * 4);
	context->BeginFrame();
}

static void Pixel(u32 size, u32 x, u32 y, int r, int g, int b, int a, const char *what)
{
	const u8 *p = s_pixels + (y * size + x) * 4;
	const int want[4] = {r, g, b, a};
	for (int i = 0; i < 4; i++)
		if (abs(p[i] - want[i]) > 1)
		{
			CHECK(false, "%s, %s at %u,%u: %u %u %u %u, expected %d %d %d %d", s_scene, what, x, y, p[0], p[1], p[2], p[3], r, g, b, a);
			return;
		}
}

static void SceneTest(GfxContext *context);  // layer_scene.h
static void BlurTest(GfxContext *context);   // layer_draw3d.h
static void FlareTest(GfxContext *context);  // layer_flares.h
static void LightingTest(GfxContext *context);  // layer_lighting.h
static void FXAATest(GfxContext *context);   // layer_effects.h
static void CaptureTest(GfxContext *context);   // layer_capture.h
static int DrawTest(const char *folder)
{
	s_folder = folder;
	UseVulkan(true);
	GfxContext *context = GfxContext_Create();
	dx_device = dx_context = context;
	context->BeginFrame();
	CHECK(GfxVkBuffer_Create(&s_readback, sizeof(s_pixels), VK_BUFFER_USAGE_TRANSFER_DST_BIT, GFXVK_MEMORY_SHARED), "readback");
	const u64 start = GfxVkMemory_BytesInUse();
	(void)start;

	// render targets as the engine makes them
	static const struct { u32 size, slices; bool depth; } targets[] = {{64, 1, true}, {32, 1, false}, {16, 6, true}, {8, 1, false}, {64, 1, true}};
	for (u32 i = 0; i < 5; i++)
	{
		GfxRenderTarget *target = &s_targets[i + 1];
		GfxResolutionParts *parts = &target->resolutions[0];
		target->numColorRenderTargets = 1;
		target->slices = (unsigned short)targets[i].slices;
		target->needsInitialClear = 1;
		target->colorFormat[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
		target->depthFormat = DXGI_FORMAT_D32_FLOAT;
		parts->width = parts->height = (unsigned short)targets[i].size;
		parts->depthViews = (void **)calloc(8, sizeof(void *));
		parts->sliceTextures[RT_DEPTH] = (void **)calloc(8, sizeof(void *));
		sub_141DD24F0(target, 0, 0);
		if (targets[i].depth)
			sub_141DD26A0(target, 0);
	}
	s_targets[0].resolutions[0].depthViews = (void **)calloc(8, sizeof(void *));
	for (u32 i : {1u, 3u, 8u})
	{
		const D3D11_BUFFER_DESC desc = {s_constantBufferSize[i], D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
		gfxvk::R_CreateBufferEx(&desc, nullptr, &dx_constantBuffers[i], 0);
	}
	gfxvk::sub_141DAB1C0(context);

	// a 2x2 texture: red, green / blue, white
	static const u8 texels[16] = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255};
	const GfxVkPixels pixels = {texels, 8, 16};
	GfxTextureObject *texture = MakeTexture(VK_FORMAT_R8G8B8A8_UNORM, 2, 1, 0, &pixels);
	char *image = unk_150013CC0;
	*(void **)(image + IMAGE_TEXTURE) = ViewOf(texture);
	GfxObject_Release(texture);  // the view keeps it

	static Side side;
	char *state = side.state;
	for (u32 i = 0; i < 12; i++)
	{
		STATE_FIELD(state, STATE_CONSTANT_DATA + i * 8) = side.constants[i];
		STATE_FIELD(state, STATE_CONSTANT_BUFFER_CACHE + i * 8) = side.cache[i];
	}
	STATE_FIELD(state, STATE_DEVICE) = context;
	STATE_FIELD(state, STATE_FRONTEND) = STATE_FIELD(state, STATE_BACKEND_DATA) = s_frontend;
	*(void **)(s_frontend + FRONTEND_INSTANCE_STREAM) = GfxBufferObject_Create(4096, true, nullptr);
	*(float *)(state + STATE_DEPTH_RANGE) = 1.0f;
	for (u32 i = 0; i < 32; i++)
		*(u16 *)(state + STATE_CODE_CONSTANT_VERSIONS + i * 2) = 1;

	*(int *)(state + STATE_SCISSOR_SET) = 1;  // the device starts with an empty scissor, as Direct3D's does: this drops it
	sub_141DEE430(state);

	static Scene opaque, additive, fromTarget;
	const u32 add = 2u << 2 | 1u << 6 | 2u << 9 | 2u << 13 | 1u << 17 | 2u << 20;  // one, add, one
	MakeScene(&opaque, "layer_vs", "layer_ps", image, 0, 1 | 4 << 1);                // depth written, greater-equal
	MakeScene(&additive, "layer_vs", "layer_ps", image, add, 0);
	MakeScene(&fromTarget, "layer_vs", "layer_ps", image, 0, 0);
	CHECK(*(void **)(*(char **)(opaque.technique.bytes + TECHNIQUE_DRAW_METHODS + PIPELINE_VERTEX_SHADER) + SHADER_OBJECT)
		== *(void **)(*(char **)(additive.technique.bytes + TECHNIQUE_DRAW_METHODS + PIPELINE_VERTEX_SHADER) + SHADER_OBJECT),
		"the same bytecode made two shaders");
	unk_1486F0B80 = fromTarget.material.bytes;
	unk_1486F0B78 = fromTarget.material.bytes;
	static Vertices quad, batch, whole;
	MakeMesh(&quad, 1);
	MakeMesh(&batch, 0x400);
	MakeMesh(&whole, 1);
	unk_148704980 = whole.mesh;
	unk_148704980.indices = whole.indices;

	for (u32 frame = 0; frame < 4; frame++)
	{
		const float grey[4] = {0.2f, 0.4f, 0.6f, 1};
		s_scene = "quads";
		RB_SetRenderTarget(state, 0);
		RB_SetRenderTarget(state, 1);
		R_ClearScreenInternal(state, CLEAR_COLOR | CLEAR_DEPTH, grey, 0.0f, 0, nullptr);
		// one mesh written twice in a frame: the first draw keeps the vertices it was recorded with
		SetTint(state, 1, 1, 1, 1);
		quad.mesh.vb.used = 0;
		R_SetQuadMesh(&quad.mesh, 0, 0, 32, 32, 0, 0, 1, 1);
		R_DrawQuadMesh(state, opaque.material.bytes, &quad.mesh);
		SetTint(state, 0.5f, 0.5f, 0.5f, 1);
		quad.mesh.vb.used = 0;
		R_SetQuadMesh(&quad.mesh, 32, 32, 32, 32, 0, 0, 1, 1);
		const u32 drawn = context->device.drawCount;
		if (frame % 2)
			context->Submit();  // the GPU gets the first quad now; the rest of the frame goes on as it was
		R_DrawQuadMesh(state, opaque.material.bytes, &quad.mesh);
		CHECK(context->device.drawCount == drawn + 1, "the frame's draws are counted over its parts");
		if (frame % 2)
			context->Submit(), context->Submit();
		R_DrawQuadMesh(state, additive.material.bytes, &quad.mesh);
		ReadTarget(context, 1, 0);
		Pixel(64, 8, 8, 255, 0, 51, 255, "first quad, red texel");
		Pixel(64, 24, 8, 0, 255, 51, 255, "first quad, green texel");
		Pixel(64, 8, 24, 0, 0, 255, 255, "first quad, blue texel");
		Pixel(64, 40, 40, 255, 0, 102, 255, "second quad, drawn and added");
		Pixel(64, 40, 8, 51, 102, 153, 255, "the clear");

		s_scene = "batched quads and scissor";
		batch.mesh.vb.used = 0;
		R_InitBatchedQuadMesh(&batch.mesh);
		batch.mesh.vb.used = 0;
		const unsigned int first = R_BeginUpdateBatchedQuadMesh(&batch.mesh, 3);
		for (u32 i = 0; i < 3; i++)
			R_UpdateBatchedQuadMesh(&batch.mesh, (int)(first + i), (float)i * 16, 48, 16, 16, 0.6f, 0.6f, 1, 1);
		sub_141DC64A0(&batch.mesh);
		SetTint(state, 0, 1, 0, 1);
		const int scissor[4] = {8, 48, 40, 8};
		memcpy(state + STATE_SCISSOR_RECT, scissor, 16);
		*(int *)(state + STATE_SCISSOR_WANTED) = 1;
		state[STATE_VIEWPORT_CHANGED] = 1;
		R_DrawBatchedQuadMesh(state, additive.material.bytes, &batch.mesh, 2, (int)first + 1);
		*(int *)(state + STATE_SCISSOR_WANTED) = 0;
		state[STATE_VIEWPORT_CHANGED] = 1;
		ReadTarget(context, 1, 0);
		Pixel(64, 12, 50, 51, 102, 153, 255, "the quad left out");
		Pixel(64, 20, 50, 51, 255, 204, 255, "inside the scissor");
		Pixel(64, 20, 60, 51, 102, 153, 255, "below the scissor");

		s_scene = "a target read by the next pass";
		RB_SetRenderTarget(state, 2);
		R_ClearScreenInternal(state, CLEAR_COLOR, grey, 0, 0, nullptr);
		*(void **)(unk_150013CC0 + IMAGE_SIZE + IMAGE_TEXTURE) = s_targets[1].resolutions[0].textures[RT_COLOR0];
		*(const char **)fromTarget.textures = unk_150013CC0 + IMAGE_SIZE;
		SetTint(state, 1, 1, 1, 1);
		quad.mesh.vb.used = 0;
		R_SetQuadMesh(&quad.mesh, 0, 0, 32, 32, 0, 0, 1, 1);
		R_DrawQuadMesh(state, fromTarget.material.bytes, &quad.mesh);
		ReadTarget(context, 2, 0);
		Pixel(32, 4, 4, 255, 0, 102, 255, "red, half the size");
		Pixel(32, 20, 4, 51, 102, 204, 255, "the clear, half the size");

		s_scene = "a clear of part of a target";
		whole.mesh.vb.used = 0;
		R_SetQuadMesh(&unk_148704980, 0, 0, 32, 32, 0.6f, 0.6f, 1, 1);
		*(const char **)fromTarget.textures = image;
		const float orange[4] = {1, 0.5f, 0, 1};
		const int part[4] = {16, 16, 16, 16};
		*(int *)(state + STATE_SCISSOR_WANTED) = 0;
		R_ClearScreenInternal(state, CLEAR_COLOR, orange, 0, 0, part);
		// as in the original, a scissor stays wanted on that rectangle until something says otherwise (B0114)
		*(int *)(state + STATE_SCISSOR_WANTED) = 0;
		state[STATE_VIEWPORT_CHANGED] = 1;
		ReadTarget(context, 2, 0);
		Pixel(32, 24, 24, 255, 128, 51, 255, "inside");
		Pixel(32, 4, 4, 255, 0, 102, 255, "outside");

		s_scene = "slices";
		for (u32 slice = 0; slice < 6; slice += 5)
		{
			const float color[4] = {(float)slice / 5, 1, 0, 1};
			RB_SetRenderTargetSlice(state, 3, slice);
			R_ClearScreenInternal(state, CLEAR_COLOR | CLEAR_DEPTH, color, 1.0f, 0, nullptr);
		}
		ReadTarget(context, 3, 0);
		Pixel(16, 3, 3, 0, 255, 0, 255, "slice 0");
		ReadTarget(context, 3, 5);
		Pixel(16, 3, 3, 255, 255, 0, 255, "slice 5");

		s_scene = "depth";
		RB_SetRenderTarget(state, 0);
		RB_SetRenderTarget(state, 1);
		// quads are drawn at depth 0: nearer than nothing behind them only when the buffer holds 0 (the test is "greater or equal")
		R_ClearScreenInternal(state, CLEAR_COLOR | CLEAR_DEPTH, grey, 0.5f, 0, nullptr);
		R_DrawQuadMesh(state, opaque.material.bytes, &quad.mesh);
		ReadTarget(context, 1, 0);
		Pixel(64, 8, 8, 51, 102, 153, 255, "hidden by the depth buffer");

		s_scene = "depth written, channels left out, an empty viewport";
		R_ClearScreenInternal(state, CLEAR_COLOR | CLEAR_DEPTH, grey, 0.0f, 0, nullptr);
		static Scene nearer, redOnly;
		if (!frame)
		{
			MakeScene(&nearer, "layer_vs", "layer_ps", image, 0, 2 << 1);  // only where greater: 0.5 is over the clear's 0, not over the first quad's 0.75
			MakeScene(&redOnly, "layer_vs", "layer_ps", image, 0, 0);
			redOnly.stateMap.blend[0] = 1u << 24;
			redOnly.stateMap.blendState = gfxvk::R_HW_CreateBlendState(&redOnly.stateMap);
			const GfxVkVertexLayout *layout = ((GfxVertexLayoutObject *)redOnly.decl.layouts[0])->state;
			CHECK(layout->attributeCount == 3 && layout->attributes[2].location == 2 && layout->attributes[2].offset == 20, "the layout");
			// a declaration that leaves out something the shader reads has no layout
			redOnly.decl.vertexInputCount = 2;
			MaterialVertexDeclaration short_ = redOnly.decl, *decl = &short_;
			gfxvk::Load_BuildVertexDecl(&decl);
			CHECK(!short_.layouts[0], "a layout without an input the shader reads");
		}
		*(float *)(state + STATE_DEPTH_RANGE) = *(float *)(state + STATE_DEPTH_RANGE + 4) = 0.75f;  // everything at 0.75
		memset(state + STATE_VIEWPORT_SENT, 0, 16);
		state[STATE_VIEWPORT_CHANGED] = 1;
		SetTint(state, 1, 1, 1, 1);
		R_DrawQuadMesh(state, opaque.material.bytes, &quad.mesh);
		*(float *)(state + STATE_DEPTH_RANGE) = *(float *)(state + STATE_DEPTH_RANGE + 4) = 0.5f;
		memset(state + STATE_VIEWPORT_SENT, 0, 16);
		state[STATE_VIEWPORT_CHANGED] = 1;
		SetTint(state, 0, 0, 0, 0);
		R_DrawQuadMesh(state, nearer.material.bytes, &quad.mesh);
		R_DrawQuadMesh(state, redOnly.material.bytes, &quad.mesh);
		// a viewport with no area draws nothing, not a pixel
		state[STATE_VIEWPORT_SET] = 0;
		quad.mesh.vb.used = 0;
		R_SetQuadMesh(&quad.mesh, 0, 0, 64, 64, 0, 0, 1, 1);
		const int nothing[4] = {40, 40, 0, 0};
		memcpy(state + STATE_VIEWPORT_RECT, nothing, 16);
		state[STATE_VIEWPORT_CHANGED] = 1;
		R_DrawQuadMesh(state, redOnly.material.bytes, &quad.mesh);
		R_DrawQuadMesh(state, fromTarget.material.bytes, &quad.mesh);
		state[STATE_VIEWPORT_SET] = 1;
		state[STATE_VIEWPORT_CHANGED] = 1;
		*(float *)(state + STATE_DEPTH_RANGE) = 1.0f;
		*(float *)(state + STATE_DEPTH_RANGE + 4) = 0.0f;
		quad.mesh.vb.used = 0;
		R_SetQuadMesh(&quad.mesh, 0, 0, 32, 32, 0, 0, 1, 1);
		ReadTarget(context, 1, 0);
		Pixel(64, 24, 8, 0, 255, 51, 255, "green stays: red alone was written, and the farther quad hidden");
		Pixel(64, 8, 8, 0, 0, 51, 255, "red written over");
		Pixel(64, 40, 40, 51, 102, 153, 255, "the empty viewport's corner");

		s_scene = "targets copied over others";
		sub_141D457F0(state, 1, RT_COLOR0, 5, RT_COLOR0);
		ReadTarget(context, 5, 0);
		Pixel(64, 24, 8, 0, 255, 51, 255, "the copy, green");
		Pixel(64, 40, 40, 51, 102, 153, 255, "the copy, the clear");
		// the depth buffer: 0.75 under the first quad, 0 elsewhere, so a quad at 0.5 over all of it stays out of that corner
		sub_141D457F0(state, 1, RT_DEPTH, 5, RT_DEPTH);
		RB_SetRenderTarget(state, 5);
		R_ClearScreenInternal(state, CLEAR_COLOR, grey, 0, 0, nullptr);
		*(float *)(state + STATE_DEPTH_RANGE) = *(float *)(state + STATE_DEPTH_RANGE + 4) = 0.5f;
		memset(state + STATE_VIEWPORT_SENT, 0, 16);
		state[STATE_VIEWPORT_CHANGED] = 1;
		SetTint(state, 1, 1, 1, 1);
		quad.mesh.vb.used = 0;
		R_SetQuadMesh(&quad.mesh, 0, 0, 64, 64, 0, 0, 1, 1);
		R_DrawQuadMesh(state, nearer.material.bytes, &quad.mesh);
		*(float *)(state + STATE_DEPTH_RANGE) = 1.0f;
		*(float *)(state + STATE_DEPTH_RANGE + 4) = 0.0f;
		memset(state + STATE_VIEWPORT_SENT, 0, 16);
		state[STATE_VIEWPORT_CHANGED] = 1;
		quad.mesh.vb.used = 0;
		R_SetQuadMesh(&quad.mesh, 0, 0, 32, 32, 0, 0, 1, 1);
		ReadTarget(context, 5, 0);
		Pixel(64, 8, 8, 51, 102, 153, 255, "behind the copied depth");
		Pixel(64, 40, 8, 0, 255, 51, 255, "in front of it");
		sub_141D457F0(state, 1, RT_STENCIL, 5, RT_COLOR0);  // the original faults; nothing is copied
		RB_SetRenderTarget(state, 1);

		s_scene = "constants that didn't change for some frames";
		SetTint(state, 1, 1, 1, 1);
		R_DrawQuadMesh(state, fromTarget.material.bytes, &quad.mesh);
		for (u32 i = 0; i < GFXVK_FRAMES * 2; i++)
		{
			context->EndFrame();
			vk.DeviceWaitIdle(gfxVk.device);
			context->BeginFrame();
			GfxVkUpload other;
			CHECK(GfxVkUpload_Alloc(1 << 20, 256, &other), "upload");
			memset(other.data, 0, 1 << 20);
		}
		R_ClearScreenInternal(state, CLEAR_COLOR, grey, 0.0f, 0, nullptr);
		R_DrawQuadMesh(state, fromTarget.material.bytes, &quad.mesh);
		ReadTarget(context, 1, 0);
		Pixel(64, 8, 8, 255, 0, 51, 255, "the tint and the target's size are still there");

		s_scene = "the same draw again after the frame was cut";
		R_ClearScreenInternal(state, CLEAR_COLOR | CLEAR_DEPTH, grey, 0.0f, 0, nullptr);
		SetTint(state, 0.25f, 0.25f, 0.25f, 0.5f);
		R_DrawQuadMesh(state, additive.material.bytes, &quad.mesh);
		context->Submit();  // nothing is set again: all of it has to carry over
		CHECK(context->DrawIndexed(6, 1, 0, 0, 0), "%s", gfxVk.error);
		ReadTarget(context, 1, 0);
		Pixel(64, 8, 8, 179, 102, 255, 255, "added twice");
		Pixel(64, 40, 40, 51, 102, 153, 255, "the clear");
		SetTint(state, 1, 1, 1, 1);

		s_scene = "constants written again between two draws, bound once";
		static Scene rewritten;
		if (!frame)
		{
			MakeScene(&rewritten, "layer_vs", "layer_ps", image, 0, 0);
			*(void **)rewritten.constants = GfxBufferObject_Create(16, true, nullptr);
		}
		for (u32 i = 0; i < 2; i++)
		{
			float *added = (float *)GfxBufferObject_Map(*(GfxBufferObject **)rewritten.constants, true);
			added[0] = added[1] = added[3] = 0;
			added[2] = i ? 0.6f : 0.4f;
			quad.mesh.vb.used = 0;
			R_SetQuadMesh(&quad.mesh, i * 32.0f, 0, 32, 32, 0, 0, 1, 1);
			R_DrawQuadMesh(state, rewritten.material.bytes, &quad.mesh);
		}
		quad.mesh.vb.used = 0;
		R_SetQuadMesh(&quad.mesh, 0, 0, 32, 32, 0, 0, 1, 1);
		ReadTarget(context, 1, 0);
		Pixel(64, 8, 8, 255, 0, 102, 255, "the first draw's");
		Pixel(64, 40, 8, 255, 0, 153, 255, "the second draw's");

		s_scene = "tess vertices and prepared draws";
		R_ClearScreenInternal(state, CLEAR_COLOR | CLEAR_DEPTH, grey, 0.0f, 0, nullptr);
		if (!gfxBuf_dynamicVertexBuffer.buffer)
		{
			gfxBuf_dynamicVertexBuffer.total = 6 * TESS_VERTEX_SIZE;  // room for one quad: the second starts over
			gfxBuf_dynamicVertexBuffer.buffer = GfxBufferObject_Create(6 * TESS_VERTEX_SIZE, true, nullptr);
		}
		SetTint(state, 1, 1, 1, 1);
		*(const char **)(state + STATE_TECHNIQUE) = opaque.technique.bytes;
		*(const char **)(state + STATE_MATERIAL) = opaque.material.bytes;
		*(int *)(tess + TESS_VERTEX_COUNT) = 4;
		for (u32 i = 0; i < 2; i++)
		{
			GfxQuadVertex *v = (GfxQuadVertex *)tess;
			for (u32 corner = 0; corner < 4; corner++)
			{
				const float right = corner == 1 || corner == 2, down = corner >= 2;
				v[corner] = {{(float)i * 32 + right * 16, down * 16, 0, 1}, 0xFFFFFFFF, {right, down}, 0};
			}
			const GfxDrawPrimArgs args = {4, 2, 0, 0, 0, 1};
			R_DrawTessTechnique(state, &args);
		}
		static GfxDrawCall draws[2];
		const GfxDrawCall *list[2] = {&draws[0], &draws[1]};
		static void *arguments;
		if (!arguments)
		{
			const u32 indirect[10] = {0, 0, 0, 0, 0, 6, 1, 6, 0, 0};
			arguments = GfxBufferObject_Create(sizeof(indirect), false, indirect);
		}
		batch.mesh.vb.used = 0;
		const unsigned int at = R_BeginUpdateBatchedQuadMesh(&batch.mesh, 2);
		R_UpdateBatchedQuadMesh(&batch.mesh, (int)at, 0, 48, 16, 16, 0, 0, 1, 1);
		R_UpdateBatchedQuadMesh(&batch.mesh, (int)at + 1, 48, 48, 16, 16, 0, 0, 1, 1);
		sub_141DC64A0(&batch.mesh);
		for (GfxDrawCall &d : draws)
		{
			memset((void *)&d, 0, sizeof(d));
			d.indexBuffer = batch.mesh.ib;
			d.vertexBuffers[0] = batch.mesh.vb.buffer;
			d.strides[0] = sizeof(GfxQuadVertex);
			d.streamCount = 1;
		}
		draws[0].direct = {6, 1, 0, 0, 0};
		draws[1].flags = DRAW_CALL_INDIRECT;
		draws[1].indirect.argumentBuffer = &arguments;
		draws[1].indirect.firstArgument = 1;
		draws[1].indirect.argumentCount = 1;
		const GfxDrawCallList calls = {nullptr, list, 2};
		CHECK(sub_141D45910(state, &calls, 0) == 1 && sub_141D45910(state, &calls, 1) == 1, "the draws run");
		ReadTarget(context, 1, 0);
		Pixel(64, 4, 4, 255, 0, 51, 255, "first tess quad");
		Pixel(64, 36, 4, 255, 0, 51, 255, "second tess quad");
		Pixel(64, 4, 52, 255, 0, 51, 255, "prepared draw");
		Pixel(64, 60, 60, 255, 255, 255, 255, "indirect draw");

		s_scene = "compute, then a draw that reads what it wrote";
		static Scene readsBuffer;
		static GfxBuffer written;
		static char *computeShader;
		if (!computeShader)
		{
			MakeScene(&readsBuffer, "layer_vs", "layer_buffer_ps", image, 0, 0);
			readsBuffer.arguments[4] = {MTL_PIXEL_SHADER, MTL_ARG_CODE_BUFFER, 1, 0, 0, 0};
			readsBuffer.technique.bytes[TECHNIQUE_DRAW_METHODS + PIPELINE_ARGUMENT_COUNT] = 5;
			GfxBufferObject *buffer = GfxBufferObject_Create(64, false, nullptr);
			written.buffer = buffer;
			written.view = GfxViewObject_CreateBuffer(buffer, VK_FORMAT_UNDEFINED, 0, 64, false);
			written.rwView = GfxViewObject_CreateBuffer(buffer, VK_FORMAT_UNDEFINED, 0, 64, false);
			computeShader = (char *)calloc(1, 0x40);
			for (u32 i = 0; i < 3; i++)
				((u32 *)(computeShader + COMPUTE_SHADER_GROUP_SIZE))[i] = 1;
			unsigned int length;
			char *code = ReadShader("layer_cs", &length);
			*(void **)computeShader = GfxShaderObject_Get(GFXVK_CS, code, length);
			CHECK(*(void **)computeShader, "layer_cs: %s", gfxVk.error);
			STATE_FIELD(state, STATE_CODE_BUFFERS) = &written;
		}
		STATE_FIELD(state, STATE_COMPUTE_SHADER) = computeShader;
		context->SetShader(GFXVK_CS, *(GfxShaderObject **)computeShader);
		context->SetReadWriteView(GFXVK_CS, 0, (GfxViewObject *)written.rwView, ~0u);
		s_memoryBarriers = 0;
		for (u32 pass = 0; pass < 2; pass++)
		{
			// each dispatch adds 0.25 to the four words the pixel shader reads; the frame's first starts from 0 (sync by b3)
			SetTint(state, pass ? 0.25f : 0, 0, pass ? 1.0f : 0, 0);
			const MaterialShaderArgument tint = {MTL_COMPUTE_SHADER, MTL_ARG_CODE_CONSTANT, 16, 3u << 16, CODE_CONSTANT_CLEAR_COLOR, 0};
			R_SetupDrawMethodArgs(state, 1, &tint);
			R_DispatchComputeShader(state, 1, 1, 1);
			if (pass)
				R_DispatchComputeShader(state, 1, 1, 1);
		}
		CHECK(s_memoryBarriers == 2, "%u barriers between three dispatches", s_memoryBarriers);
		RB_SetRenderTarget(state, 2);
		R_DrawQuadMesh(state, readsBuffer.material.bytes, &quad.mesh);
		CHECK(s_memoryBarriers == 3, "%u barriers before the draw", s_memoryBarriers);
		ReadTarget(context, 2, 0);
		Pixel(32, 12, 12, 128, 128, 128, 128, "the buffer's value");
		s_memoryBarriers = 0;
		sub_141DC7F90(state);
		R_DispatchComputeShader(state, 1, 1, 1);
		R_DispatchComputeShader(state, 1, 1, 1);
		CHECK(!s_memoryBarriers, "%u barriers between overlapping dispatches", s_memoryBarriers);
		sub_141DC8040(state);
		context->SetReadWriteView(GFXVK_CS, 0, nullptr, ~0u);
		*(const char **)(state + STATE_MATERIAL) = nullptr;
	}
	Frame2DTest(context);
	SceneTest(context);
	BlurTest(context);
	FlareTest(context);
	LightingTest(context);
	FXAATest(context);
	CaptureTest(context);
	context->EndFrame();
	vk.DeviceWaitIdle(gfxVk.device);
	return s_failures;
}

extern bool g_noVulkan;
extern const char *g_cacheFolder;
#include "disk_cache.h"
#include "layer_start.h"
#include "layer_2d.h"
#include "layer_scene.h"
#include "layer_draw3d.h"
#include "layer_flares.h"
#include "layer_lighting.h"
#include "layer_effects.h"
#include "layer_capture.h"
#include "layer_latch.h"

int main(int argc, char **argv)
{
	if (argc != 3)
		return 2;
	PrepareRedirects();
	if (!strcmp(argv[1], "start"))  // makes its own device
	{
		const int failures = StartTest(strtoull(argv[2], nullptr, 0));
		printf("start %s: %s\n", argv[2], failures ? "FAILED" : "ok");
		fflush(stdout);
		_exit(failures ? 1 : 0);
	}
	GfxVkInitParms parms = {};
	parms.validation = true;
	parms.presents = !strcmp(argv[1], "present");
	if (!GfxVk_Init(&parms))
	{
		printf("%s\n", gfxVk.error);
		return 1;
	}
	s_fillBuffer = vk.CmdFillBuffer;
	vk.CmdFillBuffer = FillBuffer;
	s_pipelineBarrier = vk.CmdPipelineBarrier2;
	vk.CmdPipelineBarrier2 = PipelineBarrier;
	s_createCompute = vk.CreateComputePipelines;
	vk.CreateComputePipelines = CreateCompute;
	s_createGraphics = vk.CreateGraphicsPipelines;
	vk.CreateGraphicsPipelines = CreateGraphics;
	// test_layer.py runs the drawing twice: the second time with the shaders the first one left
	char folder[1024];
	snprintf(folder, sizeof(folder), "%s/cache", argv[2]);
	if (!strcmp(argv[1], "draw"))
		g_cacheFolder = folder;
	GfxVkDiskCache_Open();
	const int failures = !strcmp(argv[1], "latch") ? LatchTest() : !strcmp(argv[1], "state") ? StateTest(strtoull(argv[2], nullptr, 0))
		: !strcmp(argv[1], "create") ? CreateTest(strtoull(argv[2], nullptr, 0))
		: !strcmp(argv[1], "present") ? PresentTest(strtoull(argv[2], nullptr, 0)) : DrawTest(argv[2]);
	GfxVkDiskCache_Close();
	const GfxVkDiskCacheCounts counts = GfxVkDiskCache_Counts();
	printf("cache: %u loaded, %u written, %u dropped, %u pipelines\n", counts.shadersLoaded, counts.shadersWritten, counts.shadersDropped, gfxVk.pipelinesMade);
	printf("%s %s: %s\n", argv[1], argv[2], failures ? "FAILED" : "ok");
	fflush(stdout);
	_exit(failures ? 1 : 0);  // what the engine keeps for good is not freed
}
