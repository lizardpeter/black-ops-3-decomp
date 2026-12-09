// gfx_d3d/r_state.h (reconstructed: only what reconstructed code uses so far)
#pragma once

// The render thread's source state (IW's GfxCmdBufSourceState, here one struct with the command-buffer state): the
// layout is known by offset only, so it is passed as bytes.
//
// +0x0000  code matrices, 0x40 bytes each, indexed by code constant - 0xD5: groups of four from a base (0 view,
//          4 projection, 8 view-projection, 12 the one from +0x2080), each base followed by its inverse, transpose
//          and inverse-transpose
// +0x1DF0  the view parms copied from the viewInfo by R_Set3D (0x290 bytes: view +0x000, projection +0x040,
//          view-projection +0x0C0, origin +0x240, axis +0x250)
// +0x2080  the matrix behind code matrix 12
// +0x20C0  per code constant, the version its value was made at (u16)
// +0x228A  per matrix group, the current version (u16): view, projection, view-projection, group 12
// +0x22A0  the eye offset (vec4) camera-relative drawing subtracts
// +0x22B0  the viewInfo being drawn
// +0x22B8  the view-model mode: 1 while the gun's draw lists are drawn (depth range [0.984375, 1])
// +0x8100  the camera-relative mode: 0 world, 1 eye-relative (no view translation)
//
// The part that shadows what the device has bound (the PS4 builds' GfxCmdBufState; docs/vulkan.md, "The seam"):
// +0x1D80  the blend, depth-stencil and rasterizer state objects last set (three pointers)
// +0x1DD0  the compute shader in use: its thread-group size is three u32 at +0x18
// +0x23F0  per shader type (7) and slot (64), the GfxTexture bound; +0x31F0 the GfxBuffer bound. A slot holds one or
//          the other: setting either clears the other's entry
// +0x40B8  the device this state draws with (ID3D11DeviceContext: the immediate one, or a worker's deferred one)
// +0x5600  per constant buffer (12), the CPU copy of its contents; +0x5660 a dirty byte each
// +0x80FC  the stencil reference last set
enum
{
	STATE_BLEND_STATE = 0x1D80,
	STATE_DEPTH_STENCIL_STATE = 0x1D88,
	STATE_RASTERIZER_STATE = 0x1D90,
	STATE_COMPUTE_SHADER = 0x1DD0,
	STATE_TEXTURES = 0x23F0,
	STATE_BUFFERS = 0x31F0,
	STATE_DEVICE = 0x40B8,
	STATE_CONSTANT_DATA = 0x5600,
	STATE_CONSTANT_DIRTY = 0x5660,
	STATE_STENCIL_REF = 0x80FC,
	STATE_SLOTS_PER_SHADER_TYPE = 0x40,
	COMPUTE_SHADER_GROUP_SIZE = 0x18,
	GFX_BUFFER_SRV = 0x10,           // GfxBuffer: buffer +0x00, unordered-access view +0x08, shader view +0x10
	CONSTANT_BUFFER_COUNT = 12,
	SAMPLER_STATE_DEFAULT = 0x12,    // the sampler the reset functions put in slot 0
};

// The shader a resource is bound for (the PS4 builds' MaterialShaderType; only these four are bound through
// R_SetShaderTexture and R_SetBuffer in the Store build).
enum MaterialShaderType : int
{
	MTL_VERTEX_SHADER = 0,
	MTL_PIXEL_SHADER = 1,
	MTL_DOMAIN_SHADER = 5,
	MTL_COMPUTE_SHADER = 6,
};

enum
{
	CODE_MATRIX_FIRST = 0xD5,
	SOURCE_VIEW_PARMS = 0x1DF0,
	SOURCE_MATRIX12_SOURCE = 0x2080,
	SOURCE_STAMPS = 0x20C0,
	SOURCE_VERSIONS = 0x228A,
	SOURCE_EYE_OFFSET = 0x22A0,
	SOURCE_VIEW_INFO = 0x22B0,
	SOURCE_VIEW_MODEL_MODE = 0x22B8,
	SOURCE_CAMERA_MODE = 0x8100,
};

void MatrixMultiply44(const float *in1, const float *in2, float *out);
void MatrixInverse44(const float *in, float *out);
void MatrixForViewer(const float *origin, const float (*axis)[3], float *out);

void sub_141DECF80(char *source);
void R_DeriveCodeMatrix(char *source, unsigned int sourceIndex, unsigned int baseIndex);
const float *R_GetCodeMatrix(char *source, unsigned int sourceIndex, unsigned int firstRow);

// The device layer: every function below calls Direct3D 11 in the original (analysis/<build>/renderer).
void R_SetShaderTexture(char *state, MaterialShaderType type, unsigned int slot, const void *texture);
void R_SetBuffer(char *state, MaterialShaderType type, unsigned int slot, const void *buffer);
void R_SetConstantBuffer(char *state, unsigned int slot, const void *buffer);
void R_FlushConstantBuffers(char *state);
void sub_141DF1D00(char *state);
void R_DispatchComputeShader(char *state, unsigned int x, unsigned int y, unsigned int z);
void sub_141DED7F0(char *state, unsigned int x, unsigned int y, unsigned int z);
void sub_141D451F0(char *state, void *blendState, void *depthStencilState, void *rasterizerState,
	unsigned char stencilRef);
void sub_141D4A790(void *device, const int *rect, float maxDepth, float minDepth);
void sub_141DEFC00(void *device, unsigned int slot);
void sub_141D4A500(unsigned short samplerState);
void sub_141DF0B10(void *device);
void sub_141DF0BB0(void *device);
void sub_141DF0C50(void *device);
void sub_141DF1F00(void *device);
