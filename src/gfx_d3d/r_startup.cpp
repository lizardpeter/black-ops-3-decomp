// The renderer's start: everything it makes once and keeps (buffers, meshes, queries, the glyph cache), and the first render
// state. The original's names and source files are not known; most of their bodies are in
// gfx_d3d/r_startup_bodies.h, which the Vulkan versions share.

#include "gfx_d3d/r_startup.h"

#include <string.h>
#include <windows.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_cmdbuf.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_fence.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_rendertarget.h"
#include "gfx_d3d/r_startup_bodies.h"
#include "gfx_d3d/r_state.h"
#include "gfx_d3d/rb_backend.h"
#include "universal/dvar.h"
#include "universal/sys_critsect.h"
#include "win32/win_input.h"

struct Direct3DDevice
{
	typedef ScopedCriticalSection Lock;

	static void CreateBuffer(const D3D11_BUFFER_DESC *desc, void **buffer)
	{
		ComCall<int>(dx_device, DEV_CreateBuffer, desc, (void *)nullptr, buffer);
	}
	static void CreateStructuredView(void *buffer, unsigned int count, void **view)
	{
		D3D11_SHADER_RESOURCE_VIEW_DESC desc;
		desc.Format = DXGI_FORMAT_UNKNOWN;
		desc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
		desc.Buffer.FirstElement = 0;
		desc.Buffer.NumElements = count;
		desc.Buffer.Flags = 0;
		desc.Buffer.unused = 0;
		ComCall<int>(dx_device, DEV_CreateShaderResourceView, buffer, &desc, view);
	}
	static void CopyWhite(const GfxImage *white, const GfxImage *whiteArray, Lock *lock)
	{
		void *from = nullptr;
		void *to = nullptr;
		ComCall<void>(white->texture, VIEW_GetResource, &from);
		ComCall<void>(whiteArray->texture, VIEW_GetResource, &to);
		ScopedCriticalSection_Construct(lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
		for (unsigned int slice = 0; slice < 3; slice++)
			ComCall<void>(dx_context, CTX_CopySubresourceRegion, to, whiteArray->levelCount * slice, 0u, 0u, 0u, from, 0u,
			              (void *)nullptr);
		ComCall<unsigned long>(from, UNK_Release);
		ComCall<unsigned long>(to, UNK_Release);
	}
	static void Unlock(Lock *lock)
	{
		ScopedCriticalSection_Destruct(lock);
	}
	static void CreateGlyphStaging(unsigned int size)
	{
		D3D11_TEXTURE2D_DESC desc;
		desc.Width = size;
		desc.Height = size;
		desc.MipLevels = 1;
		desc.ArraySize = 1;
		desc.Format = DXGI_FORMAT_A8_UNORM;
		desc.SampleCount = 1;
		desc.SampleQuality = 0;
		desc.Usage = D3D11_USAGE_STAGING;
		desc.BindFlags = 0;
		desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
		desc.MiscFlags = 0;
		ComCall<int>(dx_device, DEV_CreateTexture2D, &desc, (void *)nullptr, &unk_150446E80);
	}
	static void CreateReadWriteView(GfxRWTexture *from, int format, unsigned int level, void **view)
	{
		void *texture = nullptr;
		ComCall<void>(from->view, VIEW_GetResource, &texture);
		if (!texture)
			return;
		D3D11_UNORDERED_ACCESS_VIEW_DESC desc;
		ComCall<void>(from->view, VIEW_GetDesc, &desc);
		desc.Format = (unsigned int)format;
		if (level)
			desc.Texture.MipSlice = level;
		*view = nullptr;
		ComCall<int>(dx_device, DEV_CreateUnorderedAccessView, texture, &desc, view);
		ComCall<unsigned long>(texture, UNK_Release);
	}
	static void Release(void *object)
	{
		ComCall<unsigned long>(object, UNK_Release);
	}
	static void SetTriangles()
	{
		ComCall<void>(dx_context, CTX_IASetPrimitiveTopology, 4u);
	}
};

// 141DC9950  gfx_d3d (file unknown)
// The meshes made at run time, and the buffers shaders read scene data from: a vertex buffer that numbers a million vertices;
// for each of three frames seven buffers with memory of their own; four large ones; the dynamic meshes of four sizes; the quad
// and the batched quads of the 2D passes; four scenes' pointers to their data; the frontend's buffers; thirty small constant
// buffers, whose contents are beside them. The frontend's first frame begins here.
void sub_141DC9950()
{
	startup::CreateMeshBuffers<Direct3DDevice>();
}

// 141DB2C20  gfx_d3d/r_lighting.cpp
// The frontend's: a buffer to read back from, "$whiteArray" (three slices of $white), pools of memory, and four rounds of the
// constants and arrays a view's shaders read.
void R_InitLightingData()
{
	startup::CreateFrontendBuffers<Direct3DDevice>();
}

// 141E07710  gfx_d3d (file unknown)
// Four rounds of buffers of 32-bit words for draws' data: in each of three groups one of 0x4000 words and 32 of 0x20.
void sub_141E07710()
{
	startup::CreateDrawBuffers<Direct3DDevice>();
}

// 141DA0770  gfx_d3d/r_fontcache.cpp
// The glyph cache: FreeType with memory of its own, the 2048 x 2048 texture glyphs are drawn from, and a copy the CPU writes
// them to. Made once; the glyphs are forgotten every time (141D9CA40). False when FreeType doesn't start.
bool FontCache_Init()
{
	return startup::StartFontCache<Direct3DDevice>();
}

// 141DB2630  gfx_d3d/r_lighting.cpp
// What light culling writes for a scene of this size, `index` saying which of the sizes in use it is: arrays of light, probe
// and decal lists per cell of 64 pixels, the classes of tiles of 8, and three half-size depth textures with a view of each of
// their six levels. With the first go three small ones for the exposure.
void R_InitLightingTextures(unsigned int index, unsigned int width, unsigned int height)
{
	startup::CreateLightingTextures<Direct3DDevice>(index, width, height);
}

// 141D5A390  gfx_d3d/rb_fog.cpp
// The fog's: the constants of its volumes for six frames, once, and the volume light is gathered in, for a scene of this size.
void R_InitLitFog(unsigned int index, unsigned int width, unsigned int height)
{
	startup::CreateFog<Direct3DDevice>(index, width, height);
}

// 14156BDA0  effectscore/fx_compute_render.cpp
// What compute particles are sorted into, per cell of 32 pixels: two levels of lists, and the depth of each cell with a second
// view of it as integers, for atomic writes.
void FxComputeRender_Init_Size(unsigned int index, unsigned int width, unsigned int height)
{
	startup::CreateSpriteCull<Direct3DDevice>(index, width, height);
}

// 141DA7EB0  gfx_d3d (file unknown)
// Makes what the render thread draws with. In order: the colour lookup table compute writes; particles' buffers, six of each;
// two lightmaps for sprites; the render targets; the glyph cache; the video memory statistics' and streaming's state; the
// meshes; the dynamic vertex and index buffers; noise tables; eight GPU fences; and two occlusion queries for each of forty
// coronas. False when a fence can't be made.
bool sub_141DA7EB0()
{
	if (unk_14FEB3A30.texture)
	{
		sub_141DD3730(unk_14FEB3A30.texture, MEMORY_TEXTURES);
		ComCall<unsigned long>(unk_14FEB3A30.texture, UNK_Release);
		unk_14FEB3A30.texture = nullptr;
	}
	if (unk_14FE33198)
	{
		ComCall<unsigned long>(unk_14FE33198, UNK_Release);
		unk_14FE33198 = nullptr;
	}
	memset(&unk_14FEB3A30, 0, sizeof(unk_14FEB3A30));
	unk_14FEB3A30.levelCount = 1;
	unk_14FEB3A30.streaming = 0;
	unk_14FEB3A30.name = "colorLUT3DLinear";
	Image_Setup(&unk_14FEB3A30, 32, 32, 32, 1, IMAGE_READ_WRITE | IMAGE_3D | IMAGE_NO_MIPMAPS, DXGI_FORMAT_R11G11B10_FLOAT);
	void *texture = nullptr;
	ComCall<void>(unk_14FEB3A30.texture, VIEW_GetResource, &texture);
	if (texture)
	{
		D3D11_UNORDERED_ACCESS_VIEW_DESC desc;
		desc.Format = DXGI_FORMAT_R11G11B10_FLOAT;
		desc.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE3D;
		desc.Texture.MipSlice = 0;
		desc.Texture.First = 0;
		desc.Texture.Size = 32;
		unk_14FE33198 = nullptr;
		ComCall<int>(dx_device, DEV_CreateUnorderedAccessView, texture, &desc, &unk_14FE33198);
		ComCall<unsigned long>(texture, UNK_Release);
	}
	startup::CreateParticleBuffers();
	sub_141DCDA90(vidConfig_sceneWidth, vidConfig_sceneHeight, vidConfig_displayWidth, vidConfig_displayHeight, false, false);
	FontCache_Init();
	startup::ResetStreaming();
	if (!unk_143B1F343)
		sub_141DC9950();
	startup::CreateDynamicBuffers();
	if (!unk_143B1F343)
		startup::CreateNoise();
	unk_1486F0F58 = 0;
	for (unsigned int i = 0; i < GPU_FENCE_COUNT; i++)
	{
		const D3D11_QUERY_DESC desc = {D3D11_QUERY_EVENT, 0};
		if (ComCall<int>(dx_device, DEV_CreateQuery, &desc, &unk_1486F0F18[i]) < 0)
			return false;
	}
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, 2, SCOPED_CRITSECT_NORMAL);
	for (int i = 0; i < CORONA_COUNT; i++)
	{
		for (int j = 0; j < 2; j++)
		{
			void *query = nullptr;
			const D3D11_QUERY_DESC desc = {D3D11_QUERY_OCCLUSION, 0};
			ComCall<int>(dx_device, DEV_CreateQuery, &desc, &query);
			unk_1484B08C0[i].queries[j] = query;
			unk_1484B08C0[i].asked[j] = 0;
		}
	}
	ScopedCriticalSection_Destruct(&lock);
	unk_1548A2C88 = _PMem_Alloc(0xA0000, 16, nullptr, 2);
	return true;
}

// 141DAB5A0  gfx_d3d (file unknown)
// Starts the renderer once there is a device and a window: borderless takes the monitor's size first; then everything 141DA7EB0
// makes, the video decoder's state and its thread, and the render thread's state, set to draw to the back buffer. False when
// something couldn't be made.
bool sub_141DAB5A0(const GfxWindowParms *wndParms)
{
	return startup::StartRenderer<Direct3DDevice>(wndParms);
}
