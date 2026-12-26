// gfx_d3d/r_state.h (reconstructed: only what reconstructed code uses so far)
#pragma once

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_image.h"
#include "gfx_d3d/r_meshdata.h"
#include "universal/com_math.h"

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
// +0x1D60  the material being drawn (its first pointer is its name); +0x1D78 the shader pipeline in use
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
	STATE_MATERIAL = 0x1D60,
	STATE_PIPELINE = 0x1D78,
	STATE_TECHNIQUE = 0x1D70,            // the technique being drawn
	STATE_DRAW_METHOD_TYPE = 0x1D98,     // a byte: which of the technique's shader pipelines to use
	STATE_BLEND_STATE = 0x1D80,
	STATE_VERTEX_TYPE = 0x40C8,          // the vertex format of what is being drawn (an index)
	STATE_INPUT_LAYOUT = 0x4110,         // the input layout last set
	STATE_TECHNIQUE_TYPE = 0x1D68,       // a byte: which of the material's techniques is being drawn
	STATE_PIXEL_SHADER = 0x1DA0,         // the shaders last set, as the pipeline's pointers: pixel, vertex, geometry,
	STATE_VERTEX_SHADER = 0x1DA8,        // then the tessellated pipelines' vertex, hull and domain shaders
	STATE_GEOMETRY_SHADER = 0x1DB0,
	STATE_TESS_VERTEX_SHADER = 0x1DB8,
	STATE_HULL_SHADER = 0x1DC0,
	STATE_DOMAIN_SHADER = 0x1DC8,
	STATE_PIPELINE_TYPE = 0x1DD8,        // the type of the pipeline last set (also STATE_RESET_COUNTER's field)
	STATE_SHADER_CHANGED = 0x1DDC,       // a byte per shader, in the order above: set when it changes
	MATERIAL_CONSTANTS = 0x30,           // per technique type (0x30 bytes each) and pipeline variant: the domain
	                                     // shader's constant buffer at +0x00, the vertex shader's at +0x10, the
	                                     // pixel shader's at +0x20
	MATERIAL_CONSTANTS_SLOT = 0x40,      // in such a constant buffer: the slot it binds to (its buffer is first)
	SHADER_OBJECT = 0x10,                // in a shader: the device's shader object
	PIPELINE_TOPOLOGY = 0x10,
	PIPELINE_PIXEL_SHADER = 0x20,
	PIPELINE_GEOMETRY_SHADER = 0x28,
	PIPELINE_HULL_SHADER = 0x38,
	PIPELINE_DOMAIN_SHADER = 0x40,
	PIPELINE_ARGUMENT_COUNT = 0x48,      // a byte
	PIPELINE_ARGUMENTS = 0x50,           // the shader arguments R_SetupDrawMethodArgs sets
	PIPELINE_CONSTANTS_VARIANT = 0x4A,   // a byte: which of the material's constant buffers this pipeline uses
	PIPELINE_TYPE = 0,                    // a shader pipeline: int type (1 vertex + pixel, 2 tessellated,
	                                     // 3 tessellated with a geometry shader, 4 vertex + geometry + pixel)
	PIPELINE_VERTEX_DECL = 8,             // the vertex declaration: an input layout per vertex type from +0x18
	PIPELINE_VERTEX_SHADER = 0x18,        // the shaders start with a pointer to their name
	PIPELINE_TESSELLATED_VERTEX_SHADER = 0x30,
	VERTEX_DECL_LAYOUTS = 0x18,
	STATE_DEPTH_STENCIL_STATE = 0x1D88,
	STATE_RASTERIZER_STATE = 0x1D90,
	STATE_COMPUTE_SHADER = 0x1DD0,
	STATE_SAMPLERS = 0x2310,             // u16 sampler state per shader type (0x20 bytes each) and slot (16)
	STATE_CODE_CONSTANTS = 0x400,        // vec4 per code constant (PS4: input.consts)
	STATE_CODE_CONSTANT_VERSIONS = 0x20C0,  // u16 per code constant, bumped when it is written (PS4: constVersions)
	STATE_CODE_IMAGES = 0x1150,          // GfxImage pointers by code texture (PS4: input.codeImages), 101 of them;
	STATE_CODE_TEXTURES = 0x1478,        // the three arrays follow one another. PC indexes from 0x18 on are the
	STATE_CODE_IMAGE_TARGETS = 0x17A0,   // PS4's + 2. 12 bytes per code texture: a render target to read instead
	                                     // of an image (PS4: codeImageRenderTargetControl): u8 enable, u16 target
	                                     // id at +2, u8 part (0 depth, 2 colour 0, ...) at +4, int at +8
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
	STATE_UAV_OVERLAP = 0x80E8,           // set between 141DC7F90 and 141DC8040
	CODE_CONSTANT_CLEAR_COLOR = 0x16,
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
void R_SetStateInternal(char *state, void *blendState, void *depthStencilState, void *rasterizerState,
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
void R_FlushViewportAndScissorUnconditional(char *state);

// What R_ClearScreenInternal clears
enum
{
	CLEAR_DEPTH = 1,
	CLEAR_STENCIL = 2,
	CLEAR_COLOR = 4,
	CLEAR_COLOR1 = 8,  // the target's second colour alone; CLEAR_COLOR is then ignored
};
extern GfxMeshData unk_148704980;  // the quad they are drawn with
extern const char *unk_1486F0B78;  // the material that clears depth
extern const char *unk_1486F0B80;  // the material that clears colour
void R_ClearScreenInternal(char *state, unsigned char whichToClear, const float *color, float depth,
	unsigned char stencil, const int *viewport);  // 141DEF640

struct GfxImageWithRWTexture
{
	GfxImage image;
	void *view;  // ID3D11UnorderedAccessView
};
extern GfxImageWithRWTexture unk_15465FC80[2];
extern char unk_154896E7A;
void sub_141DC7F90(char *state);
void sub_141DC8040(char *state);
void sub_141DC86D0();

extern char unk_1486F0DA7;  // nonzero while the device's bindings may be reset (141D4A9C0)
void sub_141DEEA80(char *state, const void *texture);
void sub_141DEEC00(char *state, unsigned short renderTarget);
void RB_SetRenderTarget(char *state, unsigned short renderTarget);
void RB_SetRenderTargetSlice(char *state, unsigned short renderTarget, unsigned int slice);

extern const unsigned char unk_142ED1490[];  // per render target: 1 when its viewport is always the whole target
extern unsigned int unk_1430FACB0[];         // the initial counts passed with unordered-access views
void RB_SetRenderTargetCombo(char *state, const char *group);
void R_SetPixelShaderUAVs(char *state, unsigned int startSlot, unsigned int count, const char *bindings,
	const unsigned int *initialCounts);

extern unsigned int unk_1487D9AC0[];  // the initial counts used when 141DEFA50 is given none
void R_UpdateVertexDecl(char *state);

extern const char *const unk_142ECCA30[];  // the vertex types' names ("generic", ...), by index
void R_SetShaderPipeline(char *state, const char *pipeline);
void sub_141D45060(char *state, void *buffer, int offset, int stride);
void sub_141D45120(char *state, void *buffer0, unsigned long long unused0, int stride0, void *buffer1,
	unsigned long long unused1, int stride1, void *buffer2, unsigned long long unused2, int stride2);
void RB_Set2D(char *state);  // 141DF1950

// One thing a shader pipeline needs set before it draws: a texture, sampler, constant or buffer of the material or
// of the engine ("code"), for one shader type's slot. The PS4 builds name the type; field names describe use.
struct MaterialShaderArgument
{
	unsigned char shader;   // +0x00 MaterialShaderType
	unsigned char type;     // +0x01 MaterialShaderArgumentType; a pipeline's arguments are sorted by it
	unsigned short dest;    // +0x02 the slot
	unsigned int pad04;
	unsigned int value;     // +0x08 a name hash (material texture, sampler) or an index (code texture, buffer)
	unsigned int pad0C;
};

enum MaterialShaderArgumentType
{
	MTL_ARG_MATERIAL_TEXTURE = 2,
	MTL_ARG_MATERIAL_SAMPLER = 3,
	MTL_ARG_CODE_CONSTANT = 4,
	MTL_ARG_CODE_TEXTURE = 5,
	MTL_ARG_CODE_BUFFER = 6,
};

enum
{
	STATE_BACKEND_DATA = 0x1D58,          // pointer; its int at +0xF9518 replaces flagged material textures
	BACKEND_IMAGE_SWAPS = 0x96390,        // GfxImageSwap: what single draws have in place of their material's images
	VIEW_LIT_TECHNIQUE = 0xB0DA8,         // a byte
	STATE_CODE_BUFFERS = 0x1C60,          // GfxBuffer pointers, by code buffer index
	BACKEND_DATA_REPLACE_TEXTURES = 0xF9518,
	MATERIAL_TEXTURE_COUNT = 0x270,       // a byte
	MATERIAL_SAMPLER_COUNT = 0x271,       // a byte
	MATERIAL_TEXTURES = 0x280,            // pointer to entries of 0x20 bytes
	MATERIAL_SAMPLERS = 0x288,            // pointer to entries of 8 bytes: int name hash, u16 sampler state
	MATERIAL_TEXTURE_SIZE = 0x20,
	MATERIAL_TEXTURE_IMAGE = 0x00,
	MATERIAL_TEXTURE_NAME_HASH = 0x08,
	MATERIAL_TEXTURE_REPLACEABLE = 0x1E,  // a byte
	IMAGE_USES_SECOND_TEXTURE = 0xA4,     // a byte: the image's texture is the one at +0xB0, not +0xA8
	IMAGE_TEXTURE = 0xA8,
	IMAGE_SECOND_TEXTURE = 0xB0,
	SAMPLER_STATE_MASK = 0x3FFF,
};

extern const char *unk_1486EFA98;  // the image drawn in place of a replaceable material texture
void R_SetupDrawMethodArgs(char *state, int argCount, const MaterialShaderArgument *args);  // 141DE8E10
void R_SetShaderConstantFromCode(char *state, const MaterialShaderArgument *arg);  // 141DE8AF0

enum
{
	CODE_CONSTANT_FIRST_MATRIX = 0xD5,          // code constants from here on are matrix rows (R_GetCodeMatrix)
	STATE_MATRIX_VERSIONS = 0x228A,             // u16 per matrix (four code constants)
	STATE_CONSTANT_BUFFER_CACHE = 0x8038,       // per constant buffer: what each 4-byte slot last held (8 bytes each)
	TARGET_SURFACE_SLICE_TEXTURES = 0x100,      // per part: pointer to a texture per slice
};

// The code textures by name, for the error when one is used unset: entries of 0x20 bytes (name, index at +8, and a
// pointer at +0x10 that must be null for the entry to count), ending with a null name.
extern const char *const unk_142ED04C0[];
void R_SetShaderTextureFromCode(char *state, MaterialShaderType shader, unsigned int dest, unsigned int source);

// One prepared draw, as 141D45910 runs it. Names describe use; the type's own name is unknown.
struct GfxDrawCall
{
	unsigned long long key;      // +0x00 bit 0 and bits 1-18: an object (index + 1) whose textures the vertex shader
	                             //       reads; bits 27-42: draws run together only while this stays the same
	void *indexBuffer;           // +0x08
	void *vertexBuffers[3];      // +0x10
	int strides[3];              // +0x28
	unsigned short streamCount;  // +0x34 0-3: how many of the vertex buffers are used (0: none are set)
	unsigned short vertexType;   // +0x36
	unsigned short group;        // +0x38 draws run together only while this and `flags` stay the same
	unsigned short flags;        // +0x3A bit 1: an indirect draw
	int pad3C;
	union
	{
		struct
		{
			unsigned int indexCount;     // +0x40
			unsigned int instanceCount;  // +0x44
			unsigned int startIndex;     // +0x48
			int baseVertex;              // +0x4C
			unsigned int startInstance;  // +0x50
		} direct;
		struct
		{
			void *const *argumentBuffer;    // +0x40 points at the ID3D11Buffer holding the draws' arguments
			unsigned short firstArgument;   // +0x48 arguments are 20 bytes each
			unsigned short argumentCount;   // +0x4A
		} indirect;
	};
};

// Names descriptive
struct GfxImageSwap
{
	short next;                  // in the same list, or -1. GfxDrawCall::group is the first
	char unknown02[0x16];
	const char *image;           // +0x18
	const char *replacement;     // +0x20
	void *unknown28;
};
static_assert(sizeof(GfxImageSwap) == 0x30, "GfxImageSwap");

struct GfxDrawCallList
{
	const char *view;                 // its technique type for lit draws is at +0xB0DA8
	const GfxDrawCall *const *draws;  // +0x08
	unsigned int count;               // +0x10
	int cameraView;                   // +0x14 used when the list has no view
	int needResolve;                  // +0x18
	int needDepthResolve;             // +0x1C
	int decal;                        // +0x20 which of the technique's states: see 141DE9BE0
	unsigned char techniqueType;      // +0x24 TECHNIQUE_NONE: the ones that have a lit technique are drawn with it
};
int sub_141D45D40(char *state, GfxDrawCallList *list, unsigned int index);
void sub_141DE9BE0(char *state, int second, int decal);  // sets the technique's states, shaders and arguments
extern const char *unk_1486C3A80[];                      // materials, by a draw's key

enum
{
	DRAW_CALL_SECOND_STATES = 1,     // GfxDrawCall::flags: the technique's second states
	DRAW_CALL_INDIRECT = 2,
	DRAW_OBJECT_SIZE = 0x70,         // an entry of unk_145BC9F60
	DRAW_OBJECT_DATA = 0x08,         // pointer: three textures for the vertex shader at +0x40, +0x48 and +0x50
	DRAW_OBJECT_FLAGS = 0x64,        // a byte: bit 1 says the textures are to be bound
	DRAW_OBJECT_TEXTURES = 0x40,
	INDIRECT_ARGUMENT_SIZE = 20,     // D3D11_DRAW_INDEXED_INSTANCED_INDIRECT_ARGS
};

extern char unk_145BC9F60[];  // objects of 0x70 bytes that draws name by index (see DRAW_OBJECT_*)
int sub_141D45910(char *state, const GfxDrawCallList *list, unsigned int index);

// Where a material's techniques and their render states are (offsets into Material, its technique set, a technique
// and a technique's state map; field names as in the PS4 builds).
enum
{
	MATERIAL_TECHNIQUE_SET = 0x278,
	TECHNIQUE_SET_TECHNIQUES = 0x10,  // pointers, by technique type
	TECHNIQUE_UNLIT = 5,
	TECHNIQUE_LIT = 6,                // or the view's own
	TECHNIQUE_LIT_OVERLAP = 7,        // 5 or 6 between 141DC7F90 and 141DC8040, if the material has it
	TECHNIQUE_11 = 11,                // 6 for a material without it
	TECHNIQUE_NONE = 0xFF,
	TECHNIQUE_DRAW_METHODS = 0x08,    // shader pipelines of 0x58 bytes, by the state's draw method type
	TECHNIQUE_DRAW_METHOD_SIZE = 0x58,
	TECHNIQUE_STATE_MAP = 0x2C8,
	STATE_MAP_STENCIL_REF = 0x30,     // a byte
	STATE_MAP_BLEND_STATE = 0x38,
	STATE_MAP_DEPTH_STENCIL_STATE = 0x40,
	STATE_MAP_RASTERIZER_STATE = 0x58,
};

// Makes the state's technique ready to draw with: picks its draw method (shader pipeline) for the state's draw
// method type, sets the technique's render states, the pipeline's shaders and their arguments, and the input
// layout. The exe has these steps inline in each function that draws a technique.
static inline void R_SetupTechniqueDraw(char *state)
{
	const char *technique = *(const char **)(state + STATE_TECHNIQUE);
	const char *drawMethod = technique + TECHNIQUE_DRAW_METHODS
		+ (unsigned long long)*(unsigned char *)(state + STATE_DRAW_METHOD_TYPE) * TECHNIQUE_DRAW_METHOD_SIZE;
	*(const char **)(state + STATE_PIPELINE) = drawMethod;
	const char *stateMap = *(const char *const *)(technique + TECHNIQUE_STATE_MAP);
	R_SetStateInternal(state, *(void *const *)(stateMap + STATE_MAP_BLEND_STATE),
		*(void *const *)(stateMap + STATE_MAP_DEPTH_STENCIL_STATE),
		*(void *const *)(stateMap + STATE_MAP_RASTERIZER_STATE), *(const unsigned char *)(stateMap + STATE_MAP_STENCIL_REF));
	R_SetShaderPipeline(state, drawMethod);
	R_SetupDrawMethodArgs(state, *(const unsigned char *)(drawMethod + PIPELINE_ARGUMENT_COUNT),
		*(const MaterialShaderArgument *const *)(drawMethod + PIPELINE_ARGUMENTS));
	R_UpdateVertexDecl(state);
}

// A technique's render states: the game's own bits and the device objects made from them. The PS4 builds name the
// type and its blendState, depthStencilState, rasterizerState and stencilRef; the bit fields are described where
// the device objects are made (R_HW_Create*State in r_state.cpp).
struct GfxStateMap
{
	unsigned int blend[8];       // +0x00 per render target; only [0] is used unless flags bit 0 is set
	unsigned int depth;          // +0x20 bit 0 depth write, bits 1-3 depth test
	unsigned int stencilFront;   // +0x24 bit 0 on, bits 1-3 pass, 4-6 fail, 7-9 depth-fail, 10-12 test, 13-20 mask
	unsigned int stencilBack;    // +0x28
	unsigned int flags;          // +0x2C bit 0 a blend state per target, 1-2 culling, 3-4 depth bias, 5 wireframe,
	                             //       6 depth clip (set by R_HW_CreateRasterizerState in its key)
	unsigned char stencilRef;    // +0x30
	void *blendState;            // +0x38
	void *depthStencilState;     // +0x40
	void *secondDepthStencilState;  // +0x48
	void *decalDepthStencilState;   // +0x50
	void *rasterizerState;       // +0x58
	void *secondRasterizerState;    // +0x60
	void *depthClipDisabledRasterizerState;  // +0x68
};
static_assert(sizeof(GfxStateMap) == 0x70, "GfxStateMap");

typedef bool GfxStateMapLess(const GfxStateMap &a, const GfxStateMap &b);
GfxStateMapLess RB_GfxStateMap_BlendStateLess;         // 141DC57D0
GfxStateMapLess RB_GfxStateMap_DepthStencilStateLess;  // 141DC5820
GfxStateMapLess RB_GfxStateMap_PrimitiveStateLess;     // 141DC5840
GfxStateMap *sub_141DEFC30(GfxStateMap *first, GfxStateMap *last, const GfxStateMap *value, GfxStateMapLess *less);
void sub_141DEFCE0(GfxStateMap *first, GfxStateMap *last, long long count, GfxStateMapLess *less);  // std::sort

// Every state object made so far, with the state map it was made from, each kept sorted by its comparator.
extern GfxStateMap unk_154895110[];  // blend states
extern unsigned int unk_1546836B8;   // how many
extern GfxStateMap unk_154893510[];  // depth-stencil states
extern unsigned int unk_1546836BC;
extern GfxStateMap unk_154891910[];  // rasterizer states
extern unsigned int unk_1546836B4;

// The game's values for these, as the device's (d3d11.h): by index.
extern const unsigned int unk_142ED1540[];  // blend factors: 12
extern const unsigned int unk_142ECC618[];  // depth tests: 6
extern const unsigned int unk_142ED1520[];  // stencil operations: 8
extern const unsigned int unk_142ED1500[];  // stencil tests: 8
extern const unsigned int unk_142ED1570[];  // culling: 4

void sub_141DED880(void *unused, const unsigned int *blend, D3D11_RENDER_TARGET_BLEND_DESC *desc);
void *R_HW_CreateBlendState(const GfxStateMap *stateMap);
void *R_HW_CreateDepthStencilState(const GfxStateMap *stateMap);
void *R_HW_CreateRasterizerState(const GfxStateMap *stateMap, unsigned char depthClip);
void R_Set3D(char *state);  // 141DF1B10
void R_SetupComputeShaderArgs(char *state);  // 141DE91B0

// Used by RB_SetForwardLightingConstants (gfx_d3d/rb_postfx.cpp).
void sub_141D5B530(char *lights, unsigned char force);  // uploads a view's light buffers
void sub_14156DE70(char *state);                        // points code textures at effect images
extern char *unk_1486C3960;   // +8: an image (code texture 7)
extern char unk_1486C3970[];  // an image (code texture 0x57 when the scene target is not read as colour)
extern char *unk_1486EFAD8;   // images for code textures 0x38 and 0x39
extern char *unk_1486EFAE0;
extern char unk_14A4FE0D0[];  // per-frame surface tables of 0xB48 bytes: code textures 0x51-0x53
extern char unk_14A4FE1E0[];
extern char unk_14A4FE758[];
extern char unk_15489DFD0[];  // an image pool: entries of 0x38 bytes, generation in the low 4 bits of +0, kind at +0x20

