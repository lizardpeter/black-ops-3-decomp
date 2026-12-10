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
// +0x0410  the render target's size as floats (width, height) and its reciprocal (+0x418); +0x6A0 the viewport's
//          half size in target units (x, -y, 0, 1) and +0x6B0 its centre (x, y, 0, 0): shader constants, each with
//          a version counter (u16 at +0x20C2, +0x2114, +0x2116) bumped when written
// +0x1D40  which of a render target's surfaces is in use, for targets that have several (the target's +0xA8A)
// +0x1DD8  cleared when the device's bindings are reset
// +0x22D8  the viewport rectangle (x, y, width, height); +0x22E8 the scissor rectangle; used unless +0x22FC is 1,
//          when the viewport is the whole of +0x2300 x +0x2304
// +0x5670  the viewport's depth range: maximum, then minimum (+0x5674)
// +0x8098  the viewport rectangle last sent to the device; +0x80A8 the scissor rectangle last sent (x, y, width,
//          height, valid while +0x80B8 is set); +0x80BC nonzero when the scissor is wanted
// +0x8104  set when the device's bindings must be reset before drawing
// +0x22C0, +0x22FC-+0x2308  the viewport in force: +0x22FC set, +0x2300 width, +0x2304 height, +0x2308 changed
// +0x3FF0  the unordered-access views bound with the render targets: first slot, count (+0x3FF4), and the view
//          pointers handed to the device (+0x4078)
// +0x40B8  the device this state draws with (ID3D11DeviceContext: the immediate one, or a worker's deferred one)
// +0x40D0  the vertex streams bound: three buffers, then three strides (+0x40E8) and three offsets (+0x40F4);
//          +0x4100 stream 15's buffer, +0x4108 its stride, +0x410C its offset
// +0x80B8  nonzero while a scissor rectangle is set; +0x80C0 the render target in use (u16 index); +0x80D0 the
//          image drawn to when the target is an image
// +0x80F0  the frontend data being drawn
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
	STATE_TARGET_SIZE = 0x410,
	STATE_TARGET_SIZE_INVERSE = 0x418,
	STATE_VIEWPORT_HALF_SIZE = 0x6A0,
	STATE_VIEWPORT_CENTRE = 0x6B0,
	STATE_TARGET_SIZE_VERSION = 0x20C2,
	STATE_VIEWPORT_HALF_SIZE_VERSION = 0x2114,
	STATE_VIEWPORT_CENTRE_VERSION = 0x2116,
	STATE_TARGET_SURFACE = 0x1D40,
	STATE_RESET_COUNTER = 0x1DD8,
	STATE_VIEWPORT_RECT = 0x22D8,
	STATE_SCISSOR_RECT = 0x22E8,
	STATE_INDEX_BUFFER = 0x40C0,
	STATE_DEPTH_RANGE = 0x5670,
	STATE_VIEWPORT_SENT = 0x8098,
	STATE_SCISSOR_SENT = 0x80A8,
	STATE_SCISSOR_WANTED = 0x80BC,
	STATE_NEEDS_RESET = 0x8104,
	SHADER_TYPES = 7,
	TARGET_SURFACE_TEXTURES = 0x60,       // a surface's textures (8 bytes each), as bound through R_SetShaderTexture
	DXGI_FORMAT_R16_UINT = 0x39,
	STATE_VIEWPORT_X = 0x22C0,
	STATE_VIEWPORT_SET = 0x22FC,
	STATE_VIEWPORT_WIDTH = 0x2300,
	STATE_VIEWPORT_HEIGHT = 0x2304,
	STATE_VIEWPORT_CHANGED = 0x2308,
	STATE_UAV_START = 0x3FF0,
	STATE_UAV_COUNT = 0x3FF4,
	STATE_UAV_BINDINGS = 0x3FF8,         // per view, 16 bytes: the resource and (a byte at +8) whether it is a texture
	STATE_UAV_VIEWS = 0x4078,
	UAV_SLOTS = 8,
	TARGET_GROUP_DEPTH = 0,               // a render target group: u16 depth target id (0: none)
	TARGET_GROUP_COLORS = 8,              // per colour target, 4 bytes: u16 target id, u8 texture index (2 = view 0)
	TARGET_GROUP_COUNT = 0x28,            // u32 colour target count
	GROUP_RENDER_TARGET = 1,              // the id the state records while a group is bound
	STATE_DEVICE = 0x40B8,
	STATE_STREAM_BUFFERS = 0x40D0,
	STATE_STREAM_STRIDES = 0x40E8,
	STATE_STREAM_OFFSETS = 0x40F4,
	STATE_INSTANCE_STREAM_BUFFER = 0x4100,
	STATE_INSTANCE_STREAM_STRIDE = 0x4108,
	STATE_INSTANCE_STREAM_OFFSET = 0x410C,
	STATE_SCISSOR_SET = 0x80B8,
	STATE_RENDER_TARGET = 0x80C0,
	STATE_TARGET_COUNT = 0x80C4,
	STATE_TARGET_IMAGE = 0x80D0,
	STATE_FRONTEND = 0x80F0,
	FRONTEND_INSTANCE_STREAM = 0xF9520,   // the buffer bound as vertex stream 15 (4 bytes per element)
	INSTANCE_STREAM = 15,
	RENDER_TARGET_SIZE = 0xAE0,           // an entry of gfx_renderTargetState
	RENDER_TARGET_COLOR_COUNT = 0xA80,    // u16: how many colour views the target binds
	RENDER_TARGET_HAS_SURFACES = 0xA8A,
	TARGET_SURFACE_VIEWS = 8,             // eight colour render-target views
	TARGET_SURFACE_DEPTH_VIEWS = 0x48,    // pointer to the depth-stencil views, one per slice
	STATE_TARGET_SLICE = 0x80C8,
	TARGET_SURFACE_SIZE = 0x150,          // +0x00 width, +0x02 height (u16), +0x04 cleared once (multi-GPU), +0x08 view
	TARGET_SURFACE_CLEARED = 4,
	TARGET_SURFACE_VIEW = 8,
	IMAGE_SIZE = 0x178,                   // an entry of unk_150013CC0
	IMAGE_COUNT = 0x201,
	IMAGE_WIDTH = 0xC4,
	IMAGE_HEIGHT = 0xC6,
	IMAGE_TARGET_VIEW = 0x168,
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
void sub_141DEE430(char *state);
void sub_141DED680(char *state, int firstStream, int lastStream);
bool RB_SetImageRenderTarget(char *state, const char *image);
void RB_ClearRenderTargetForMultiGpu(char *state, unsigned short renderTarget);

extern char unk_150013CC0[];  // 0x201 images of 0x178 bytes; an image's render-target view is at +0x168
void sub_141DECF50(void *device, unsigned int slot);
void sub_141DECF20(void *device, unsigned int slot);
void sub_141DEE880(char *state);
void sub_141DEE310(char *state);
void sub_141DEE0A0(char *state, unsigned short renderTarget, unsigned char texture);
void sub_141D4A9C0(char *state);
void sub_141DEE500(char *state, const int *rect);
void sub_141DEE620(char *state);

extern char unk_1486F0DA7;  // nonzero while the device's bindings may be reset (141D4A9C0)
void sub_141DEEA80(char *state, const void *texture);
void sub_141DEEC00(char *state, unsigned short renderTarget);
void sub_141DEECD0(char *state, unsigned short renderTarget);
void sub_141DEEF70(char *state, unsigned short renderTarget, unsigned int slice);

extern const unsigned char unk_142ED1490[];  // per render target: 1 when its viewport is always the whole target
extern unsigned int unk_1430FACB0[];         // the initial counts passed with unordered-access views
void sub_141DEF180(char *state, const char *group);
void sub_141DEFA50(char *state, unsigned int startSlot, unsigned int count, const char *bindings,
	const unsigned int *initialCounts);

extern unsigned int unk_1487D9AC0[];  // the initial counts used when 141DEFA50 is given none
