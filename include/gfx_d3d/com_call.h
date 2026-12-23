// gfx_d3d/com_call.h: calling Direct3D 11 / DXGI COM methods from reconstructed code.
//
// Build environment, not game source: the reconstruction is built without the Windows SDK, so instead of d3d11.h
// it calls methods through the object's vtable by slot number. The behaviour is the original's
// `obj->lpVtbl->Method(obj, ...)`: load the vtable from the object, call the slot with the object as the first
// argument. Ported from ghosts-decomp. Each slot below is checked against a call in the Store build (the address
// given), or is a public position the original never uses (marked "public").
#pragma once

template <typename R, typename... A>
inline R ComCall(const void *object, unsigned int slot, A... args)
{
	typedef R (*Method)(const void *, A...);
	return ((Method)(*(void *const *const *)object)[slot])(object, args...);
}

// IUnknown
enum IUnknownSlot : unsigned int
{
	UNK_QueryInterface = 0,  // 141DAB2AF `call [rax]`
	UNK_AddRef = 1,
	UNK_Release = 2,         // 141DAB36D `call [rax+0x10]`
};

// IDXGIObject
enum DXGIObjectSlot : unsigned int
{
	OBJECT_GetParent = 6,  // 141DAB2CD `call [rax+0x30]`
};

// IDXGIDevice1
enum DXGIDevice1Slot : unsigned int
{
	DEVICE1_SetMaximumFrameLatency = 12,  // 141DAACD1 `call [r8+0x60]`
};

// IDXGIAdapter
enum DXGIAdapterSlot : unsigned int
{
	ADAPTER_EnumOutputs = 7,  // 141DAC0A1 `call [rax+0x38]`
	ADAPTER_GetDesc = 8,      // 141DAAA60 `call [rax+0x40]`
};

// IDXGIFactory
enum DXGIFactorySlot : unsigned int
{
	FACTORY_MakeWindowAssociation = 8,  // 141DAB362 `call [rax+0x40]`
	FACTORY_EnumAdapters1 = 12,         // 141DAA830 `call [rax+0x60]`
	FACTORY_CreateSwapChain = 10,       // 1423F3CE0 (window procedure, message 0x8042) `call [rax+0x50]`
	FACTORY5_CheckFeatureSupport = 28,  // public (IDXGIFactory5)
};

// IDXGIOutput
enum DXGIOutputSlot : unsigned int
{
	OUTPUT_GetDesc = 7,  // 141DAB3AE `call [rax+0x38]`
	OUTPUT_GetDisplayModeList = 8,            // 141DAA903 `call [rax+0x40]`
	OUTPUT_GetGammaControlCapabilities = 13,  // 141D46220 `call [rax+0x68]`
	OUTPUT_SetGammaControl = 14,              // 141D46220 `call [rax+0x70]`
};

// IDXGISwapChain (0-17), IDXGISwapChain2 (29-35)
enum DXGISwapChainSlot : unsigned int
{
	SWAPCHAIN_Present = 8,                     // 1423F3CE0 (message 0x8043) `call [rax+0x40]`
	SWAPCHAIN_GetBuffer = 9,                   // 141DD27B0 `call [rax+0x48]`
	SWAPCHAIN_SetFullscreenState = 10,         // 1423F3CE0 (message 0x8044) `call [rax+0x50]`
	SWAPCHAIN_GetFullscreenState = 11,         // 141DAB447 `call [rax+0x58]`
	SWAPCHAIN_ResizeBuffers = 13,              // 141DAD29B `call [r10+0x68]`
	SWAPCHAIN_ResizeTarget = 14,               // 141DAC790 `call [rax+0x70]`
	SWAPCHAIN_GetContainingOutput = 15,        // 141DAB39A `call [rax+0x78]`
	SWAPCHAIN2_SetMaximumFrameLatency = 31,    // public
	SWAPCHAIN2_GetFrameLatencyWaitableObject = 33,  // public
};

// ID3D11Device
enum D3D11DeviceSlot : unsigned int
{
	DEV_CreateBuffer = 3,                // 141DAB4F9 `call [r10+0x18]`
	DEV_CreateTexture2D = 5,             // 141DA8BBE `call [rax+0x28]`
	DEV_CreateTexture3D = 6,             // 141DA5DAF `call [rax+0x30]`
	DEV_CreateShaderResourceView = 7,    // 141D7EFCE `call [rax+0x38]`
	DEV_CreateUnorderedAccessView = 8,   // 141D7F198 `call [rax+0x40]`
	DEV_CreateRenderTargetView = 9,      // 141DD25B8 `call [r10+0x48]`
	DEV_CreateDepthStencilView = 10,     // 141DD2729 `call [rax+0x50]`
	DEV_CreateInputLayout = 11,          // 141DC52CA `call [r10+0x58]`
	DEV_CreateVertexShader = 12,         // 1414A6FD8 `call [r10+0x60]`
	DEV_CreateGeometryShader = 13,       // 1414A7398 `call [r10+0x68]`
	DEV_CreatePixelShader = 15,          // 1414A7058 `call [r10+0x78]`
	DEV_CreateHullShader = 16,           // 1414A71F8 `call [r10+0x80]`
	DEV_CreateDomainShader = 17,         // 1414A72C8 `call [r10+0x88]`
	DEV_CreateComputeShader = 18,        // 1414A74AE `call [rax+0x90]`
	DEV_CreateBlendState = 20,           // 141DEDA6E `call [rax+0xa0]`
	DEV_CreateDepthStencilState = 21,    // 141DEDD6A `call [rax+0xa8]`
	DEV_CreateRasterizerState = 22,      // 141DEDFDB `call [rax+0xb0]`
	DEV_CreateSamplerState = 23,         // 141D4A75E `call [rax+0xb8]`
	DEV_CreateQuery = 24,                // 141DC98BD `call [rax+0xc0]`
	DEV_GetDeviceRemovedReason = 39,     // 141D4689C `call [rdx+0x138]`
};

// ID3D11View, ID3D11Texture2D
enum D3D11ResourceSlot : unsigned int
{
	VIEW_GetResource = 7,        // 141DA5A80 `call [rax+0x38]`
	VIEW_GetDesc = 8,            // 14156BEF1 `call [rax+0x40]`
	RESOURCE_GetType = 7,        // 141DE8137 `call [rax+0x38]`
	TEXTURE2D_GetDesc = 10,      // 141DA5A8E `call [rax+0x50]`
};

// The AMD driver's extension device (unk_1486F0E78): the creation methods with one more argument, how the resource is
// shared between GPUs.
enum AmdExtDeviceSlot : unsigned int
{
	AMD_CreateBuffer = 5,        // 141DA8CBF `call [rax+0x28]`
	AMD_CreateTexture2D = 7,     // 141DA8B8C `call [rax+0x38]`
	AMD_CreateTexture3D = 8,     // 141DA5D5C `call [rax+0x40]`
};

// Another of the AMD driver's extension interfaces (unk_1486F0E68). Names by use: between the two, compute passes that
// write the same views do not wait for each other.
enum AmdExtUavSlot : unsigned int
{
	AMD_BeginUAVOverlap = 3,     // 141DC801B `jmp [rax+0x18]`
	AMD_EndUAVOverlap = 4,       // 141DC8081 `jmp [rax+0x20]`
};

// ID3D11Asynchronous
enum D3D11AsynchronousSlot : unsigned int
{
	ASYNC_GetDataSize = 7,       // 141D4541D `call [rax+0x38]`
};

// ID3D11DeviceContext
enum D3D11ContextSlot : unsigned int
{
	CTX_VSSetConstantBuffers = 7,    // 141D8001A `call [rax+0x38]`
	CTX_PSSetShaderResources = 8,    // 141DEE220 `jmp [rax+0x40]`
	CTX_PSSetShader = 9,             // 141DE9AB8 `call [rax+0x48]`
	CTX_PSSetSamplers = 10,          // 141DF0B88 `call [rax+0x50]`
	CTX_VSSetShader = 11,            // 141DE9A7B `call [rax+0x58]`
	CTX_Map = 14,                    // 141DF1E8C `call [rax+0x70]`
	CTX_Unmap = 15,                  // 141DF1EAB `call [rax+0x78]`
	CTX_PSSetConstantBuffers = 16,   // 141D8002E `call [rax+0x80]`
	CTX_IASetInputLayout = 17,       // 141DE9B58 `call [rax+0x88]`
	CTX_IASetVertexBuffers = 18,     // 141DED6CF `call [rbx+0x90]`
	CTX_IASetIndexBuffer = 19,       // 141D4AA27 `call [rax+0x98]`
	CTX_DrawIndexedInstanced = 20,   // 141DC6A35 `call [rax+0xa0]`
	CTX_GSSetConstantBuffers = 22,   // 141D80045 `call [rax+0xb0]`
	CTX_GSSetShader = 23,            // 141DE949F `call [rax+0xb8]`
	CTX_IASetPrimitiveTopology = 24, // 141DE9A50 `call [rax+0xc0]`
	CTX_Begin = 27,                  // 141D6AF59 `call [rax+0xd8]`
	CTX_End = 28,                    // 141D45336 `call [rax+0xe0]`
	CTX_GetData = 29,                // 141D4543B `call [rax+0xe8]`
	CTX_VSSetShaderResources = 25,   // 141DEE232 `jmp [rax+0xc8]`
	CTX_VSSetSamplers = 26,          // 141DF0C28 `call [rax+0xd0]`
	CTX_OMSetRenderTargets = 33,     // 141DEF4FA `call [rax+0x108]`
	CTX_OMSetRenderTargetsAndUnorderedAccessViews = 34,  // 141DEEEDE `call [r10+0x110]`
	CTX_OMSetBlendState = 35,        // 141D45235 `call [rax+0x118]`
	CTX_OMSetDepthStencilState = 36, // 141D45268 `call [rax+0x120]`
	CTX_DrawIndexedInstancedIndirect = 39,  // 141D45C99 `call [r9+0x138]`
	CTX_Dispatch = 41,               // 141DED7E3 `jmp [r10+0x148]`
	CTX_DispatchIndirect = 42,       // 141D5DA68 `call [rax+0x150]`
	CTX_RSSetState = 43,             // 141D4528D `call [rax+0x158]`
	CTX_RSSetViewports = 44,         // 141D4A7F3 `call [rax+0x160]`
	CTX_RSSetScissorRects = 45,      // 141DEE4BD `call [rax+0x168]`
	CTX_CopySubresourceRegion = 46,  // 141DA5BAC `call r10` ([rax+0x170])
	CTX_CopyResource = 47,           // 141D458D7 `call [rax+0x178]`
	CTX_UpdateSubresource = 48,      // public
	CTX_ClearRenderTargetView = 50,  // 141DEF5F3 `call [rax+0x190]`
	CTX_ClearUnorderedAccessViewUint = 51,  // 141D5CB6C `call [rax+0x198]`
	CTX_ClearDepthStencilView = 53,  // 141DEF922 `call [rax+0x1a8]`
	CTX_ResolveSubresource = 57,     // 141DE823F `call r10` ([rax+0x1c8])
	CTX_ExecuteCommandList = 58,     // 141D4AAF3 `call [rax+0x1d0]`
	CTX_HSSetShader = 60,            // 141DE9AE0 `call [rax+0x1e0]`
	CTX_HSSetConstantBuffers = 62,   // 141D80073 `call [rax+0x1f0]`
	CTX_DSSetShaderResources = 63,   // 141DEE248 `jmp [rax+0x1f8]`
	CTX_DSSetShader = 64,            // 141DE9AF4 `call [rax+0x200]`
	CTX_DSSetSamplers = 65,          // 141DF0CC8 `call [rax+0x208]`
	CTX_DSSetConstantBuffers = 66,   // 141D8005C `call [rax+0x210]`
	CTX_CSSetShaderResources = 67,   // 141DEE25E `jmp [rax+0x218]`
	CTX_CSSetSamplers = 70,          // 141DF1F78 `call [rax+0x230]`
	CTX_CSSetConstantBuffers = 71,   // 141D80099 `jmp [rax+0x238]`
	CTX_CSSetUnorderedAccessViews = 68,  // 1415824E0 `call [rax+0x220]`
	CTX_CSSetShader = 69,                // 14158254B `call [rax+0x228]`
	CTX_OMGetRenderTargets = 89,     // public
	CTX_ClearState = 110,                       // 141DAD310 `call [rax+0x370]`
	CTX_FinishCommandList = 114,     // 141D905CE `call [rax+0x390]`
	CTX_Flush = 111,                 // 141DAD2A9 `call [rax+0x378]`
};

// What ID3D11DeviceContext::Map is asked for and what it gives back (d3d11.h).
enum D3D11_MAP
{
	D3D11_MAP_READ = 1,
	D3D11_MAP_WRITE = 2,
	D3D11_MAP_WRITE_DISCARD = 4,       // the buffer's old contents are dropped
	D3D11_MAP_WRITE_NO_OVERWRITE = 5,  // the old contents stay; the caller writes only what is not in use
};

struct D3D11_MAPPED_SUBRESOURCE
{
	void *pData;
	unsigned int RowPitch;
	unsigned int DepthPitch;
};

// The state descriptions the device is asked to create (d3d11.h).
struct D3D11_RENDER_TARGET_BLEND_DESC
{
	int BlendEnable;
	unsigned int SrcBlend;
	unsigned int DestBlend;
	unsigned int BlendOp;
	unsigned int SrcBlendAlpha;
	unsigned int DestBlendAlpha;
	unsigned int BlendOpAlpha;
	unsigned char RenderTargetWriteMask;
};

struct D3D11_BLEND_DESC
{
	int AlphaToCoverageEnable;
	int IndependentBlendEnable;
	D3D11_RENDER_TARGET_BLEND_DESC RenderTarget[8];
};

struct D3D11_DEPTH_STENCILOP_DESC
{
	unsigned int StencilFailOp;
	unsigned int StencilDepthFailOp;
	unsigned int StencilPassOp;
	unsigned int StencilFunc;
};

struct D3D11_DEPTH_STENCIL_DESC
{
	int DepthEnable;
	unsigned int DepthWriteMask;
	unsigned int DepthFunc;
	int StencilEnable;
	unsigned char StencilReadMask;
	unsigned char StencilWriteMask;
	D3D11_DEPTH_STENCILOP_DESC FrontFace;
	D3D11_DEPTH_STENCILOP_DESC BackFace;
};

struct D3D11_RASTERIZER_DESC
{
	unsigned int FillMode;
	unsigned int CullMode;
	int FrontCounterClockwise;
	int DepthBias;
	float DepthBiasClamp;
	float SlopeScaledDepthBias;
	int DepthClipEnable;
	int ScissorEnable;
	int MultisampleEnable;
	int AntialiasedLineEnable;
};

enum
{
	D3D11_BLEND_ZERO = 1,
	D3D11_BLEND_ONE = 2,
	D3D11_BLEND_OP_ADD = 1,
	D3D11_FILL_WIREFRAME = 2,
	D3D11_FILL_SOLID = 3,
};
