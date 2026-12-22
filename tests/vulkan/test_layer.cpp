// Tests of the Vulkan versions of the renderer's device-layer functions (enhanced/gfx_vk/layer_*.cpp), run by
// tests/vulkan/test_layer.py on this machine's Vulkan driver under the validation layer, without the game.
//
//   test_layer state <seed>     random calls, each made of the original's reconstruction (against a Direct3D that does
//                               nothing) and of the Vulkan version: after every call both render states must hold the same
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
#include <unistd.h>

#include "database/db_load.h"
#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/r_resource_desc.h"
#define private public  // the test compares what the device was told
#include "layer.h"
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
	STATE_SIZE = 0x9000,
	FRONTEND_SIZE = 0xF9540,
};
static GfxRenderTarget s_targets[TARGETS];
void *gfx_renderTargetState = s_targets;
void *dx_device, *dx_context, *dx_backBuffer, *dx_swapChain;
void *dx_constantBuffers[12];
void *dx_samplerStates[0x4000];
int dx_vendor, dx_gpuCount = 1;
bool dx_nvapiInitialized;
void *unk_1486F0E68, *unk_1486F0E78;
extern const unsigned int s_constantBufferSize[12];
const unsigned int s_constantBufferSize[12] = {0, 3024, 944, 256, 144, 160, 1040, 240, 2016, 65520, 61152, 65472};
char unk_150013CC0[IMAGE_COUNT * IMAGE_SIZE];
GfxMeshData unk_148704980;
const char *unk_1486F0B78, *unk_1486F0B80, *unk_1486EFA98;
GfxImageWithRWTexture unk_15465FC80[2];
char unk_154896E7A, unk_1486F0DA7 = 1;
extern const unsigned char unk_142ED1490[];
const unsigned char unk_142ED1490[TARGETS] = {0, 1, 1, 1, 0, 1, 0, 1};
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
static int s_dvar;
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
bool Dvar_GetBool(const dvar_t *) { return s_dvar != 0; }
int Dvar_GetInt(const dvar_t *) { return s_dvar; }
int NvAPI_D3D11_BeginUAVOverlap(void *) { return 0; }
int NvAPI_D3D11_EndUAVOverlap(void *) { return 0; }
const char *sub_141DA7680(int) { return ""; }
void sub_141D6E5F0(void *, unsigned char) {}
int sub_141DD3730(void *, int) { return 0; }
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
	X(R_DrawQuadMesh) X(R_DrawBatchedQuadMesh) X(R_DrawTessTechnique)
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
	void *views[GFXVK_STAGES][64], *constants[GFXVK_STAGES][16], *shaders[GFXVK_STAGES];
	void *targets[8], *depth, *readWrite[8];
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
		{CTX_VSSetShader, (const void *)SetShaderObject<GFXVK_VS>}, {CTX_PSSetShader, (const void *)SetShaderObject<GFXVK_PS>},
		{CTX_GSSetShader, (const void *)SetShaderObject<GFXVK_GS>}, {CTX_HSSetShader, (const void *)SetShaderObject<GFXVK_HS>},
		{CTX_DSSetShader, (const void *)SetShaderObject<GFXVK_DS>},
		{CTX_OMSetRenderTargets, (const void *)SetTargetsOnly}, {CTX_OMSetRenderTargetsAndUnorderedAccessViews, (const void *)SetTargetsAndViews},
		{CTX_IASetVertexBuffers, (const void *)SetVertexBuffers}, {CTX_IASetIndexBuffer, (const void *)SetIndices},
		{CTX_IASetInputLayout, (const void *)SetLayout}, {CTX_IASetPrimitiveTopology, (const void *)SetPrimitives},
		{CTX_OMSetBlendState, (const void *)SetBlend}, {CTX_OMSetDepthStencilState, (const void *)SetDepthStencil},
		{CTX_RSSetState, (const void *)SetRasterizer}, {CTX_RSSetViewports, (const void *)SetViewports},
		{CTX_RSSetScissorRects, (const void *)SetScissors},
	};
	for (const auto &m : methods)
		s_nullMethods[m.slot] = m.method;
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
			CHECK(c->constants[stage][slot] == s_bound.constants[stage][slot], "%s: stage %u's b%u differs", what, stage, slot);
		if (stage != GFXVK_CS)
			CHECK(c->device.shaders[stage] == (s_bound.shaders[stage] ? ((GfxShaderObject *)s_bound.shaders[stage])->shader : nullptr),
				"%s: stage %u's shader is %p, the original's %p", what, stage, (void *)c->device.shaders[stage], s_bound.shaders[stage]);
	}
	for (u32 i = 0; i < 8; i++)
	{
		CHECK(c->targets[i] == s_bound.targets[i], "%s: colour target %u differs", what, i);
		CHECK(c->device.color[i].view == (s_bound.targets[i] ? ((GfxTargetObject *)s_bound.targets[i])->target.view : VK_NULL_HANDLE),
			"%s: the device's colour target %u differs", what, i);
		CHECK(c->readWriteViews[GFXVK_PS][i] == s_bound.readWrite[i], "%s: the pixel shader's u%u differs", what, i);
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

static void *ViewOf(GfxTextureObject *texture)
{
	return GfxViewObject_CreateImage(texture, texture->image.format,
		texture->image.arrayLayers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D,
		texture->image.aspect & VK_IMAGE_ASPECT_DEPTH_BIT ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0,
		texture->image.arrayLayers);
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
			parts->rwTextures[RT_COLOR0 + i] = ViewOf(texture);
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
	alignas(16) char state[STATE_SIZE];
	char constants[12][0x4000];
	unsigned long long cache[12][0x1000];
	GfxRenderTarget targets[TARGETS];
	GfxMeshData mesh;
	GfxVertexBufferState vb;
	int result;
	u32 errors, errorHash;
};
static Side s_sides[2];
static char s_frontend[FRONTEND_SIZE];

static GfxContext *s_context;

template <typename Call>
static void Both(const char *what, Call call)
{
	static GfxRenderTarget before[TARGETS];
	static GfxVertexBufferState vb;
	memcpy(before, s_targets, sizeof(before));
	vb = gfxBuf_dynamicVertexBuffer;
	s_countsSet = s_countsFilled = {};
	for (int i = 0; i < 2; i++)
	{
		Side *side = &s_sides[i];
		memcpy(s_targets, before, sizeof(before));
		gfxBuf_dynamicVertexBuffer = vb;
		s_errors = s_errorHash = 0;
		UseVulkan(i == 1);
		side->result = call(side->state);
		side->errors = s_errors;
		side->errorHash = s_errorHash;
		memcpy(side->targets, s_targets, sizeof(before));
		side->vb = gfxBuf_dynamicVertexBuffer;
	}
	UseVulkan(false);
	for (u32 at = 0; at < STATE_SIZE; at += 4)
	{
		if ((at & ~7u) == STATE_DEVICE || (at >= STATE_CONSTANT_DATA && at < STATE_CONSTANT_DATA + 12 * 8)
			|| (at >= STATE_CONSTANT_BUFFER_CACHE && at < STATE_CONSTANT_BUFFER_CACHE + 12 * 8))
			continue;
		const u32 a = *(u32 *)(s_sides[0].state + at), b = *(u32 *)(s_sides[1].state + at);
		CHECK(a == b, "%s: state +%04X is %08X, the original's %08X", what, at, b, a);
		memcpy(s_sides[1].state + at, &a, 4);
	}
	CompareBound(what, s_context);
	CHECK(!memcmp(&s_countsSet, &s_countsFilled, sizeof(Counts)), "%s: counters' starting values differ", what);
	CHECK(!memcmp(s_sides[0].constants, s_sides[1].constants, sizeof(s_sides[0].constants)), "%s: constants differ", what);
	CHECK(!memcmp(s_sides[0].targets, s_sides[1].targets, sizeof(before)), "%s: render targets differ", what);
	CHECK(!memcmp(&s_sides[0].vb, &s_sides[1].vb, sizeof(vb)), "%s: the dynamic vertex buffer's use differs", what);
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

	for (u32 at = 0; at < STATE_SIZE; at += 4)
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
	memcpy(s_sides[1].state, s_sides[0].state, STATE_SIZE);
	for (int side = 0; side < 2; side++)
	{
		for (u32 i = 0; i < 12; i++)
		{
			STATE_FIELD(s_sides[side].state, STATE_CONSTANT_DATA + i * 8) = s_sides[side].constants[i];
			STATE_FIELD(s_sides[side].state, STATE_CONSTANT_BUFFER_CACHE + i * 8) = s_sides[side].cache[i];
		}
		STATE_FIELD(s_sides[side].state, STATE_DEVICE) = side ? (void *)context : (void *)&s_nullObject;
	}

	static GfxDrawCall draws[24];
	static const GfxDrawCall *drawList[24];
	void *argumentBuffer = GfxBufferObject_Create(256, true, nullptr);
	u32 counts[64] = {};
	for (u32 step = 0; step < 6000; step++)
	{
		const u32 op = Random(27);
		counts[op]++;
		if (Random(400) == 0)
		{
			context->EndFrame();
			context->BeginFrame();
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
			const GfxDrawCallList list = {nullptr, drawList, count};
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
		}
	}
	context->EndFrame();
	vk.DeviceWaitIdle(gfxVk.device);
	for (u32 op = 0; op < 27; op++)
		CHECK(counts[op], "operation %u never ran", op);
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

static GfxVkBuffer s_readback;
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

static int DrawTest(const char *folder)
{
	s_folder = folder;
	UseVulkan(true);
	GfxContext *context = GfxContext_Create();
	dx_device = dx_context = context;
	context->BeginFrame();
	CHECK(GfxVkBuffer_Create(&s_readback, sizeof(s_pixels), VK_BUFFER_USAGE_TRANSFER_DST_BIT, true), "readback");
	const u64 start = GfxVkMemory_BytesInUse();
	(void)start;

	MakeTarget(&s_targets[1], 1, 64, 1, 1, true);
	MakeTarget(&s_targets[2], 1, 32, 1, 1, false);
	MakeTarget(&s_targets[3], 1, 16, 1, 6, true);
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
		R_DrawQuadMesh(state, opaque.material.bytes, &quad.mesh);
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
	context->EndFrame();
	vk.DeviceWaitIdle(gfxVk.device);
	return s_failures;
}

int main(int argc, char **argv)
{
	if (argc != 3)
		return 2;
	PrepareRedirects();
	GfxVkInitParms parms = {};
	parms.validation = true;
	if (!GfxVk_Init(&parms))
	{
		printf("%s\n", gfxVk.error);
		return 1;
	}
	s_fillBuffer = vk.CmdFillBuffer;
	vk.CmdFillBuffer = FillBuffer;
	s_pipelineBarrier = vk.CmdPipelineBarrier2;
	vk.CmdPipelineBarrier2 = PipelineBarrier;
	const int failures = !strcmp(argv[1], "state") ? StateTest(strtoull(argv[2], nullptr, 0)) : DrawTest(argv[2]);
	printf("%s %s: %s\n", argv[1], argv[2], failures ? "FAILED" : "ok");
	fflush(stdout);
	_exit(failures ? 1 : 0);  // what the engine keeps for good is not freed
}
