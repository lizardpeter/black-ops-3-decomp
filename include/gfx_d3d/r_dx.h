// gfx_d3d/r_dx.h (reconstructed: only what reconstructed code uses so far)
//
// The renderer's Direct3D state. In IW's engines these are members of the `dx` globals struct; the Store build's
// layout of that struct isn't worked out yet, so each member reconstructed code uses is its own symbol, at its
// address in the original (records/names.tsv). Interface pointers are typed void: calls go through
// gfx_d3d/com_call.h.
#pragma once

#include <winuser.h>

#include "win32/win_input.h"  // win_hWnd, win_hRawInputWnd, sys_quitEvent

extern void *dx_device;          // ID3D11Device
extern void *dx_context;         // ID3D11DeviceContext (immediate)
extern void *dx_swapChain;       // IDXGISwapChain, made by the window procedure (message 0x8042)
extern void *dx_backBuffer;      // ID3D11Texture2D, the swap chain's buffer 0 (141DD27B0)
extern void *dx_constantBuffers[12];
extern void *dx_samplerStates[];  // ID3D11SamplerState*, by the engine's sampler state index; made on first use (141D4A500)
extern int dx_vendor;            // 1 NVIDIA, 2 AMD, 3 Intel (141DAA790, from the adapter's VendorId)
extern int dx_gpuCount;          // GPUs rendering alternate frames (NVIDIA SLI / AMD CrossFire), 1 without
extern int dx_remoteScreenUpdateNesting;  // > 0 while the render thread draws a loading screen (141DCD4D0)
extern bool dx_nvapiInitialized;
extern bool dx_afrIndexRepeated;
extern void *dx_stereoHandle;    // NvAPI StereoHandle, or null
extern bool dx_stereoActivated;
extern int dx_desktopWidth;      // GetSystemMetrics(SM_CXSCREEN) when the swap chain was made
extern int dx_desktopHeight;
extern int dx_monitorWidth;      // the size of the monitor the swap chain is on
extern int dx_monitorHeight;
extern bool dx_monitorSizeKnown;
extern bool dx_needVideoChange;  // the next video check (141DAC790) applies the mode: set when fullscreen failed
extern bool dx_needFullscreen;     // back into exclusive fullscreen when the window is in front again
extern bool dx_changingVideoMode;  // 141DAC790 is at work: the window procedure leaves the size alone
extern bool dx_needResize;         // the swap chain's buffers no longer fit: 141DAD0C0 is due
extern bool dx_movingWindow;       // the window is being moved out of fullscreen: its size isn't the player's doing

// The AMD driver's extension device (made when dx_vendor is 2): its own CreateBuffer (vtable +0x28) takes a fifth
// argument, how the buffer is shared between GPUs.
extern void *unk_1486F0E78;
extern void *unk_1486F0E68;  // another of its interfaces, for overlapping writes
int NvAPI_D3D11_BeginUAVOverlap(void *device);  // 14002ED80
int NvAPI_D3D11_EndUAVOverlap(void *device);    // 14002EF00
const char *sub_141DA7680(int hr);                      // the name of an HRESULT, "UNKNOWN" when not known
void sub_141D6E5F0(void *resource, unsigned char sync);  // NVIDIA with more GPUs than one: NvAPI resource hint
void R_CreateBufferEx(const void *desc, const void *initialData, void **buffer, int amdTransfer);  // 141DA8C50

// Records a resource's size in the graphics memory statistics of one category (2 index buffers, 3 other
// buffers, ...), under critical section 0x67.
enum GfxMemoryCategory
{
	MEMORY_TEXTURES = 0,  // recorded under the texture's view
	MEMORY_RENDER_TARGETS = 1,
	MEMORY_INDEX_BUFFERS = 2,
	MEMORY_BUFFERS = 3,
};
void sub_141DD34C0(void *resource, const void *desc, int category);
void sub_141DD3220(void *view, const void *textureDesc, int category);  // the same for a 2D texture, by its view
void sub_141DD3340(void *view, const void *textureDesc);                // the same for a 3D texture
int sub_141DD3730(void *resource, int category);  // one reference less: the references left; at 0 the record is dropped

// A buffer the shaders use, with its views, and the data and size it was made from (gfx_d3d/r_buffers.cpp; the name is
// the PS4 builds').
struct GfxBuffer
{
	void *buffer;        // +0x00 ID3D11Buffer
	void *rwView;        // +0x08 ID3D11UnorderedAccessView, or null
	void *view;          // +0x10 ID3D11ShaderResourceView, or null
	const void *data;    // +0x18
	int size;            // +0x20 in bytes
};
extern GfxBuffer unk_14A32C210;  // 16-bit integers, made by 141D7EE20 along with the index buffer at 14A32C238
extern GfxBuffer unk_14A32C240;  // made by 141D7F210
extern void *unk_14A32C238;  // ID3D11Buffer: the index buffer 141D7EE20 makes
void sub_141D7EE20(void *unused, const void *data, int size, const void *indexData, int indexSize);

