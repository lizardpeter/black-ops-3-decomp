// gfx_vk/layer.h: the renderer's device-layer functions on Vulkan.
//
// Each function in namespace gfxvk is the Vulkan version of the engine function of the same name (docs/vulkan.md, "The
// seam"): the same bookkeeping in the engine's own structures, then the drawing done with our device instead of Direct3D.
// When the game starts with Vulkan, the loader points the originals at these (tools/runtime_link.py: the table
// t7_vulkan_redirects); with Direct3D none of this runs. They are written from the enhanced build's versions, so the fixes
// recorded in records/patches.tsv are in them.
//
// What isn't carried over: the calls that only told Direct3D's driver something Vulkan has no need of (its vendor
// extensions for several GPUs, its lock around the immediate context when no commands are recorded).
#pragma once

#include "gfx_context.h"
#include "vk_platform.h"

#include "cinematic/cinematic_mp4.h"
#include "gfx_d3d/r_buffers.h"
#include "gfx_d3d/r_capture.h"
#include "gfx_d3d/r_code_image.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_image.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_material.h"
#include "gfx_d3d/r_meshdata.h"
#include "gfx_d3d/r_rendertarget.h"
#include "gfx_d3d/r_state.h"
#include "gfx_d3d/rb_query.h"
#include "gfx_d3d/rb_shade.h"

struct GfxShadowTileList;
struct GlassRenderer;
struct Glasses;

namespace gfxvk
{
// r_state.cpp
void R_SetShaderTexture(char *state, MaterialShaderType type, unsigned int slot, const void *texture);
void R_SetBuffer(char *state, MaterialShaderType type, unsigned int slot, const void *buffer);
void R_DispatchComputeShader(char *state, unsigned int x, unsigned int y, unsigned int z);
void sub_141DED7F0(char *state, unsigned int x, unsigned int y, unsigned int z);
void R_SetStateInternal(char *state, void *blendState, void *depthStencilState, void *rasterizerState,
	unsigned char stencilRef);
void sub_141D4A790(void *device, const int *rect, float maxDepth, float minDepth);
void sub_141DEFC00(void *device, unsigned int slot);
void sub_141DECF50(void *device, unsigned int slot);
void sub_141DECF20(void *device, unsigned int slot);
void sub_141DEE430(char *state);
void sub_141DED680(char *state, int firstStream, int lastStream);
bool RB_SetImageRenderTarget(char *state, const char *image);
void sub_141DEE310(char *state);
void sub_141DEE0A0(char *state, unsigned short renderTarget, unsigned char texture);
void sub_141D4A9C0(char *state);
void R_FlushViewportAndScissorUnconditional(char *state);
void RB_SetRenderTarget(char *state, unsigned short renderTarget);
void RB_SetRenderTargetSlice(char *state, unsigned short renderTarget, unsigned int slice);
void RB_SetRenderTargetCombo(char *state, const char *group);
void R_SetPixelShaderUAVs(char *state, unsigned int startSlot, unsigned int count, const char *bindings,
	const unsigned int *initialCounts);
int sub_141D45910(char *state, const GfxDrawCallList *list, unsigned int index);
int sub_141D45D40(char *state, GfxDrawCallList *list, unsigned int index);
void *R_HW_CreateBlendState(const GfxStateMap *stateMap);
void *R_HW_CreateDepthStencilState(const GfxStateMap *stateMap);
void *R_HW_CreateRasterizerState(const GfxStateMap *stateMap, unsigned char depthClip);
void R_ClearScreenInternal(char *state, unsigned char whichToClear, const float *color, float depth, unsigned char stencil,
	const int *viewport);
void sub_141DC7F90(char *state);
void sub_141DC8040(char *state);

// r_shade.cpp
void R_UpdateVertexDecl(char *state);
void R_SetShaderPipeline(char *state, const char *pipeline);
void R_SetupDrawMethodArgs(char *state, int argCount, const MaterialShaderArgument *arg);

// r_state_utils.cpp, r_constantbuffers.cpp, r_init.cpp
void R_FlushConstantBuffers(char *state);
void sub_141DF1D00(char *state);
void sub_141DF0B10(void *device);
void sub_141DF0BB0(void *device);
void sub_141DF0C50(void *device);
void sub_141DF1F00(void *device);
void sub_141D4A500(unsigned short samplerState);
void R_SetConstantBuffer(char *state, unsigned int slot, const void *buffer);
void sub_141DAB1C0(void *context);

// r_meshdata.cpp, rb_shade.cpp
void sub_141DC63A0(GfxMeshData *mesh);
void sub_141DC64A0(GfxMeshData *mesh);
void sub_141DC6570(GfxMeshData *mesh, unsigned char noOverwrite);
void sub_141DC65F0(GfxMeshData *mesh, unsigned char noOverwrite);
void R_SetQuadMesh(GfxMeshData *quadMesh, float x, float y, float w, float h, float s0, float t0, float s1, float t1);
void R_InitBatchedQuadMesh(GfxMeshData *mesh);
void R_DrawQuadMesh(char *state, const char *material, const GfxMeshData *quadMesh);
void R_DrawBatchedQuadMesh(char *state, const char *material, const GfxMeshData *quadMesh, int quadCount, int firstQuad);
void R_DrawTessTechnique(char *state, const GfxDrawPrimArgs *args);
void RB_EndTessSurface(char *state);

// r_buffers.cpp, r_material.cpp, db_load.cpp
void R_CreateBufferEx(const void *desc, const void *initialData, void **buffer, int amdTransfer);
void sub_141D7EC90(GfxBuffer *buffer, const void *data, unsigned int size);
void *sub_141D7EDA0(GfxBuffer *buffer, void *context);
void Load_BuildVertexDecl(MaterialVertexDeclaration **mtlVertDecl);
void sub_1414A6F20();
void sub_1414A6FF0();
void sub_1414A70C0();
void sub_1414A7190();
void sub_1414A7260();
void sub_1414A7330();
void sub_1414A7400();
void sub_1414A86A0();
void R_CreateGfxBuffer(GfxBuffer *buffer, unsigned int flags, const void *data, int stride, int count, bool readWrite,
	bool shaderRead);
void R_CreateRWTexture(GfxImage *image, GfxRWTexture *rwTexture, unsigned int width, unsigned int height, unsigned int depth,
	int levelCount, unsigned int flags, int format, const char *name);
void sub_141D7F210(void *unused, const void *const *data, const int *size);
void sub_141D7EE20(void *unused, const void *data, int size, const void *indexData, int indexSize);

// r_image.cpp
void R_CreateTexture2DEx(const D3D11_TEXTURE2D_DESC *desc, const D3D11_SUBRESOURCE_DATA *init, void **texture, int amdTransfer);
bool sub_141DA50E0(GfxImage *image);
void *sub_141DA5840(int width, int height, unsigned int arraySize, unsigned int levelCount, unsigned int flags, int format,
	const D3D11_SUBRESOURCE_DATA *init);
void Image_Create2DTextureArray(GfxImage *image, unsigned int width, unsigned int height, unsigned int arraySize,
	unsigned int levelCount, unsigned int flags, int format, const D3D11_SUBRESOURCE_DATA *init);
void Image_Create3DTexture(GfxImage *image, unsigned int width, unsigned int height, unsigned int depth, unsigned int levelCount,
	unsigned int flags, int format, const D3D11_SUBRESOURCE_DATA *init);
void Image_CreateCubeTexture(GfxImage *image, unsigned int size, unsigned int levelCount, unsigned int flags, int format,
	const D3D11_SUBRESOURCE_DATA *init);
void Image_CreateCubeTextureArray(GfxImage *image, unsigned int size, unsigned int levelCount, unsigned int cubeCount,
	unsigned int flags, int format, const D3D11_SUBRESOURCE_DATA *init);
void sub_141DA6290(GfxImage *image);
void sub_141D6F000(GfxImage *image, int step, void *view, void *newLevel);
void sub_141D6F310(const GfxStreamedCubes *streamed, unsigned char loaded);
void sub_141DA7180(void *unused, GfxImage *image, int x, int y, int firstSlice, GfxImage *from, int firstLevel, int unused1, int unused2,
	int unused3, int width, int height, int sliceCount, int levelCount);
void sub_141D9C510();
void sub_141DEBAB0(void **view, const void *pixels, int width, int height, int rowPitch, int format);

// r_code_image.cpp, cinematic_mp4.cpp: images the code makes, and films'
GfxCodeImage *R_CodeImage_Create(unsigned int width, unsigned int height, int format, unsigned int flags, const char *name);
void sub_141363B90(Mp4Image *image, unsigned int width, unsigned int height, int format, int usage);
void sub_141364C90(const Mp4Image *staging, Mp4Image *image, const char *pixels, size_t rowBytes, unsigned long long rows);

// r_rendertarget_pc.cpp
void sub_141DD2200(GfxRenderTarget *target, unsigned char part, unsigned int resolution);
void sub_141DD24F0(GfxRenderTarget *target, int color, unsigned int resolution);
void sub_141DD26A0(GfxRenderTarget *target, unsigned int resolution);
void sub_141DD27B0(GfxRenderTarget *target);

// r_cmdbuf.cpp, r_fence.cpp, r_present.cpp: the frame
void sub_141DF0CF0(char *state, char *frontEnd, const void *input);
void sub_141D457F0(char *state, unsigned short from, unsigned char fromPart, unsigned short to, unsigned char toPart);
void sub_141D452C0(void *query);
int sub_141D45380(void *query, void *data, unsigned int size);
void sub_141393620(void *context, void **fence);
int sub_141361CA0(void *context, void *const *fence);
void sub_141DC9850(GfxMeshData *meshes, int indexCount, int vertCount, int vertSize, void *unused);
void sub_141D46720();
void sub_141D46220();
void sub_141DAD0C0();

// rb_backend.cpp: the 2D, and the end of a frame
void sub_141E0A690(char *state, const char *commands, const char *parts, int which, unsigned short renderTarget);
void sub_141D46E40();
void sub_1414E03E0();
void sub_141D469A0(void *unused, unsigned int flags, void *unused2);
bool RB_SetUIStencilState(char *state, unsigned char write, unsigned char stencilRef);
void RB_DrawOcclusionQuerySprite(char *state, OcclusionQuery *occlusionQuery);  // rb_query.cpp

// r_device.cpp, r_startup.cpp, r_init.cpp: the start
void sub_141DAA790();
HRESULT sub_141DAB250(const GfxWindowParms *wndParms);
bool sub_141DAB5A0(const GfxWindowParms *wndParms);
bool sub_141DA7EB0();
bool FontCache_Init();
void R_InitLightingTextures(unsigned int index, unsigned int width, unsigned int height);
void R_InitLitFog(unsigned int index, unsigned int width, unsigned int height);
void FxComputeRender_Init_Size(unsigned int index, unsigned int width, unsigned int height);
void sub_141DC9950();
void R_InitLightingData();
void sub_141E07710();
void sub_141DA9270(int *x, int *y, int *width, int *height);
void sub_141DA94D0();
void sub_141DAC020();

// r_videomode.cpp, win_wndproc.cpp: the window from then on, and the end
void sub_141DAC790();
void sub_141DAD310();
long long sub_1423F3CE0(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

// r_capture.cpp: pictures in and out
bool sub_1426848D0(int width, int height, int unknown08, int unknown0C, int unknown34, int unknown38, float unknown48);
void sub_142685220(unsigned char *out, int width, int height, float x, float y, float regionWidth, float regionHeight, int tileX, int tileY,
	void *unused, char filtered);
bool sub_141DE80C0(int unusedX, int unusedY, int width, int height, int unusedSize, unsigned char *out);
void sub_1423771C0(void *unused, GfxThumbnail *thumbnail);
void *Gfx_LoadTextureFromPng(const char *path);
void sub_14241BB40(char *model, const UgcModelFile *file, unsigned long long size);
bool sub_141DCC390();  // r_settings.cpp
void *GlassRenderer_Construct(GlassRenderer *self, const Glasses *glasses);  // glass_renderer.cpp

// rb_draw3d.cpp
void RB_RenderVolumetricLights(char *state, const char *data, const char *viewInfo, unsigned char mode);
void RB_RenderDownsampledDepthForVolumetricsAfterOIT(char *state, char *data, const char *viewInfo);
void RB_PrepareVolumetricLightingData(char *state, char *data, const char *viewInfo);
void RB_ApplyVolumetricLights(char *state, char *data, const char *viewInfo);
void RB_StandardDrawCommands(char *state, char *data, char *viewInfo);

// fx_lens_flares_manager.cpp
void DrawMesh(char *state, const char *viewInfo, const char *const *material, const GfxMeshData *mesh, unsigned int instanceId, unsigned int sourceIndex);
class FxLensFlaresManager  // the engine's: only this method draws
{
public:
	void KickOffVisibilityQueries(const char *viewInfo, char *state);
};

// rb_postfx.cpp, rb_lighting.cpp, rb_sunshadow.cpp
void RB_SetDeferredLightingConstants(char *state, const char *viewInfo);
void RB_GpuCullLights(char *state, const char *viewInfo);
void RB_SetTexturesForDeferred(char *state, const char *viewInfo, unsigned short gbufferRenderTarget);
void sub_141D5BF40(char *state, const char *data, const char *viewInfo, unsigned short gbufferRenderTarget);
void RB_DeferredLighting(char *state, char *data, const char *viewInfo);
void RB_CreateVisionLutCS(char *state, const char *viewInfo);
void RB_SetForwardLightingConstants(char *state, const char *viewInfo);
void sub_141D62430(char *state, const char *viewInfo);
void sub_141D6FB00(char *state, const GfxShadowTileList *tiles, unsigned int perElement);
void RB_SunShadowCacheUpdate(char *state, char *data, void *unused, const char *viewInfo, int part);

// rb_antialias.cpp, fx_compute_render.cpp, r_oit.cpp
void RB_FxFXAA(char *state, const char *viewInfo);
bool sub_141D636C0(char *state, const char *viewInfo);
void sub_141D63D80(char *state, char *viewInfo);
void FxComputeRender_DispatchLmapGen(char *state, const char *viewInfo);
void FxComputeRender_Dispatch(char *state, const char *viewInfo);
void R_OIT_Apply(char *state, const char *viewInfo);

// ---- shared by these files ----------------------------------------------------------------------------------
#define STATE_FIELD(state, offset) (*(void **)((state) + (offset)))

inline GfxContext *Context(char *state)
{
	return GfxObject_As<GfxContext>(STATE_FIELD(state, STATE_DEVICE));
}

// The four shader types the engine binds textures, buffers and samplers for; false for the others, which it only records.
inline bool StageOf(unsigned int shaderType, GfxVkStage *stage)
{
	switch (shaderType)
	{
	case MTL_VERTEX_SHADER:
		*stage = GFXVK_VS;
		return true;
	case MTL_PIXEL_SHADER:
		*stage = GFXVK_PS;
		return true;
	case MTL_DOMAIN_SHADER:
		*stage = GFXVK_DS;
		return true;
	case MTL_COMPUTE_SHADER:
		*stage = GFXVK_CS;
		return true;
	default:
		return false;
	}
}

unsigned int ListMonitors(DISPLAY_DEVICEA *monitors);  // DX_MAX_MONITORS at most
bool CurrentMode(const char *device, DEVMODEA *mode);
bool WindowMonitor(HWND window, MONITORINFOEXA *info);
void SetIndexBuffer(char *state, void *buffer);
void SetStreams(char *state, void *buffer0, int offset0, int stride0, void *buffer1, int stride1, void *buffer2, int stride2);
void *LevelWriteView(void *view, int format, u32 level);  // of the 2D texture a view is of, as another format or a level of it
void CopyCapture(void *targetView);  // the finished frame, to where the video capture reads it
void SetupTechniqueDraw(char *state);  // R_SetupTechniqueDraw, which the exe has inline in each function that draws
}
