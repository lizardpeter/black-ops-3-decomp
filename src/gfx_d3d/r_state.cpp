// The render thread's code matrices: the view, projection and view-projection the shaders get, derived on demand
// from the view parms R_Set3D copied into the source state. Source path assumed from the engine lineage (IW's
// R_GetCodeMatrix and R_DeriveCodeMatrix have this shape); docs/late-latch.md, "How the camera reaches the shaders".
//
// Each group of four code matrices (base, inverse, transpose, inverse-transpose) carries a version per matrix; a
// matrix is made again only when its version is behind its group's (bumped by R_Set3D, R_Set2D and the view-model
// switches). The camera-relative mode decides what the translation row holds: mode 0 moves it by the eye offset (the
// shaders get positions relative to the eye), mode 1 drops it (the gun's lists, drawn eye-relative).

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_state.h"

#define T7_SOURCE "gfx_d3d/r_state.cpp"
#include <t7_static.h>

#define SOURCE_MATRIX(source, u) ((float *)((source) + (unsigned long long)(u) * 0x40))
#define SOURCE_STAMP(source, index) (*(unsigned short *)((source) + SOURCE_STAMPS + (unsigned long long)(index) * 2))
#define SOURCE_VERSION(source, group) \
	(*(unsigned short *)((source) + SOURCE_VERSIONS + (unsigned long long)(group) * 2))
#define SOURCE_INT(source, offset) (*(const int *)((source) + (offset)))

// The original adds a vec4 of -0.0 (14C752EE0, set once by 140080310) after each first product: x + -0.0 is x for
// every x, so the literal stands in for the global.
static const float NEGATIVE_ZERO = -0.0f;

static void CopyMatrix44(const float *in, float *out)
{
	for (int i = 0; i < 16; i++)
		out[i] = in[i];
}

static void TransposeMatrix44(const float *in, float *out)
{
	for (int row = 0; row < 4; row++)
		for (int column = 0; column < 4; column++)
			out[row * 4 + column] = in[column * 4 + row];
}

// The translation row moved by the eye offset e: row3 = ((e.x * row0 + -0) + e.z * row2) + ((e.y * row1 + -0) +
// e.w * row3), lane by lane, in the order the view matrix's derivation adds them.
static void TranslateByEyeXFirst(float *m, const float *e)
{
	for (int i = 0; i < 4; i++)
	{
		float xz = (e[0] * m[i] + NEGATIVE_ZERO) + e[2] * m[8 + i];
		float yw = (e[1] * m[4 + i] + NEGATIVE_ZERO) + e[3] * m[12 + i];
		m[12 + i] = xz + yw;
	}
}

// The same with the other order of the view-projection and the group-12 matrix:
// row3 = ((e.y * row1 + -0) + e.w * row3) + ((e.x * row0 + -0) + e.z * row2).
static void TranslateByEyeYFirst(float *m, const float *e)
{
	for (int i = 0; i < 4; i++)
	{
		float xz = (e[0] * m[i] + NEGATIVE_ZERO) + e[2] * m[8 + i];
		float yw = (e[1] * m[4 + i] + NEGATIVE_ZERO) + e[3] * m[12 + i];
		m[12 + i] = yw + xz;
	}
}

// 141DED140  gfx_d3d/r_state.cpp
// Makes the base matrix of a group from the source's view parms: the view (0), the projection (4, by sub_141DECF80),
// the view-projection (8) or the matrix at +0x2080 (12), and stamps it with its group's version. The second
// parameter (the constant asked for) is not used.
void R_DeriveCodeMatrix(char *source, unsigned int sourceIndex, unsigned int baseIndex)
{
	const char *parms = source + SOURCE_VIEW_PARMS;
	const float *eye = (const float *)(source + SOURCE_EYE_OFFSET);
	if (baseIndex == 0)
	{
		float *view = SOURCE_MATRIX(source, 0);
		CopyMatrix44((const float *)parms, view);
		int mode = SOURCE_INT(source, SOURCE_CAMERA_MODE);
		if (mode == 0)
		{
			TranslateByEyeXFirst(view, eye);
		}
		else if (mode == 1)
		{
			view[12] = 0.0f;
			view[13] = 0.0f;
			view[14] = 0.0f;
		}
		SOURCE_STAMP(source, CODE_MATRIX_FIRST + 0) = SOURCE_VERSION(source, 0);
		return;
	}
	if (baseIndex == 4)
	{
		sub_141DECF80(source);
		return;
	}
	if (baseIndex == 8)
	{
		float *viewProjection = SOURCE_MATRIX(source, 8);
		if (SOURCE_INT(source, SOURCE_VIEW_MODEL_MODE) == 0x40000000)
		{
			if (SOURCE_STAMP(source, CODE_MATRIX_FIRST + 4) != SOURCE_VERSION(source, 1))
				sub_141DECF80(source);
			MatrixMultiply44((const float *)parms, SOURCE_MATRIX(source, 4), viewProjection);
		}
		else
		{
			int mode = SOURCE_INT(source, SOURCE_CAMERA_MODE);
			if (mode == 0)
			{
				CopyMatrix44((const float *)(parms + 0xC0), viewProjection);
				TranslateByEyeYFirst(viewProjection, eye);
			}
			else if (mode == 1)
			{
				float view[16];
				CopyMatrix44((const float *)parms, view);
				view[12] = 0.0f;
				view[13] = 0.0f;
				view[14] = 0.0f;
				MatrixMultiply44(view, (const float *)(parms + 0x40), viewProjection);
			}
			else
			{
				CopyMatrix44((const float *)(parms + 0xC0), viewProjection);
			}
		}
		SOURCE_STAMP(source, CODE_MATRIX_FIRST + 8) = SOURCE_VERSION(source, 2);
		return;
	}
	if (baseIndex == 12)
	{
		float *m = SOURCE_MATRIX(source, 12);
		CopyMatrix44((const float *)(source + SOURCE_MATRIX12_SOURCE), m);
		TranslateByEyeYFirst(m, eye);
		SOURCE_STAMP(source, CODE_MATRIX_FIRST + 12) = SOURCE_VERSION(source, 3);
	}
}

// 141DED4D0  gfx_d3d/r_state.cpp
// The code matrix for a code constant (0xD5 and up), from row firstRow: made again if its version is behind its
// group's. The base comes from R_DeriveCodeMatrix; of the others, the transpose of a matrix whose transpose partner is
// current is a copy, otherwise the inverse of the transpose partner (made first if needed).
const float *R_GetCodeMatrix(char *source, unsigned int sourceIndex, unsigned int firstRow)
{
	unsigned int u = sourceIndex - CODE_MATRIX_FIRST;
	unsigned short version = SOURCE_VERSION(source, u >> 2);
	if (SOURCE_STAMP(source, sourceIndex) != version)
	{
		unsigned int base = u & ~3u;
		if (SOURCE_STAMP(source, base + CODE_MATRIX_FIRST) != version)
		{
			R_DeriveCodeMatrix(source, sourceIndex, base);
			if (u == base)
				return (const float *)(source + ((unsigned long long)firstRow + (unsigned long long)u * 4) * 0x10);
		}
		float *out = SOURCE_MATRIX(source, u);
		SOURCE_STAMP(source, sourceIndex) = version;
		unsigned int transposed = u ^ 2;
		if (SOURCE_STAMP(source, transposed + CODE_MATRIX_FIRST) == version)
		{
			TransposeMatrix44(SOURCE_MATRIX(source, transposed), out);
		}
		else
		{
			unsigned int partner = u ^ 1;
			float *partnerMatrix = SOURCE_MATRIX(source, partner);
			if (SOURCE_STAMP(source, partner + CODE_MATRIX_FIRST) != version)
			{
				TransposeMatrix44(SOURCE_MATRIX(source, base), partnerMatrix);
				SOURCE_STAMP(source, partner + CODE_MATRIX_FIRST) = version;
			}
			MatrixInverse44(partnerMatrix, out);
		}
	}
	return (const float *)(source + ((unsigned long long)firstRow + (unsigned long long)u * 4) * 0x10);
}

#define STATE_PTR(state, offset) (*(void **)((state) + (offset)))

// 141DEE1E0  gfx_d3d/r_state.cpp
// Binds a texture to one slot of one shader type, unless the state already has it there. A GfxTexture starts with
// its shader view, so the texture's own address is the one-element view array the device is given. Name from the
// PS4 builds' function of this shape (R_SetShaderTexture(GfxCmdBufState*, MaterialShaderType, unsigned int,
// GfxTexture const*)). Other shader types are recorded and not bound.
void R_SetShaderTexture(char *state, MaterialShaderType type, unsigned int slot, const void *texture)
{
	long long index = (long long)type * STATE_SLOTS_PER_SHADER_TYPE + slot;
	const void **textures = (const void **)(state + STATE_TEXTURES);
	if (textures[index] == texture)
		return;
	textures[index] = texture;
	((const void **)(state + STATE_BUFFERS))[index] = nullptr;
	void *device = STATE_PTR(state, STATE_DEVICE);
	if (type == MTL_PIXEL_SHADER)
		ComCall<void>(device, CTX_PSSetShaderResources, slot, 1u, texture);
	else if (type == MTL_VERTEX_SHADER)
		ComCall<void>(device, CTX_VSSetShaderResources, slot, 1u, texture);
	else if (type == MTL_DOMAIN_SHADER)
		ComCall<void>(device, CTX_DSSetShaderResources, slot, 1u, texture);
	else if (type == MTL_COMPUTE_SHADER)
		ComCall<void>(device, CTX_CSSetShaderResources, slot, 1u, texture);
}

// 141DEE270  gfx_d3d/r_state.cpp
// The same for a buffer (the PS4 builds' R_SetBuffer): the slot's shader view is the GfxBuffer's, at +0x10.
void R_SetBuffer(char *state, MaterialShaderType type, unsigned int slot, const void *buffer)
{
	long long index = (long long)type * STATE_SLOTS_PER_SHADER_TYPE + slot;
	const void **buffers = (const void **)(state + STATE_BUFFERS);
	if (buffers[index] == buffer)
		return;
	buffers[index] = buffer;
	((const void **)(state + STATE_TEXTURES))[index] = nullptr;
	void *device = STATE_PTR(state, STATE_DEVICE);
	const void *view = (const char *)buffer + GFX_BUFFER_SRV;
	if (type == MTL_PIXEL_SHADER)
		ComCall<void>(device, CTX_PSSetShaderResources, slot, 1u, view);
	else if (type == MTL_VERTEX_SHADER)
		ComCall<void>(device, CTX_VSSetShaderResources, slot, 1u, view);
	else if (type == MTL_DOMAIN_SHADER)
		ComCall<void>(device, CTX_DSSetShaderResources, slot, 1u, view);
	else if (type == MTL_COMPUTE_SHADER)
		ComCall<void>(device, CTX_CSSetShaderResources, slot, 1u, view);
}

// Rounds an element count up to whole thread groups of the compute shader in use; a zero count stays zero (and the
// shader's group size is not read).
static unsigned int ThreadGroups(char *state, unsigned int count, unsigned int axis)
{
	if (!count)
		return 0;
	const unsigned int *groupSize = (const unsigned int *)((char *)STATE_PTR(state, STATE_COMPUTE_SHADER)
		+ COMPUTE_SHADER_GROUP_SIZE);
	return (count - 1 + groupSize[axis]) / groupSize[axis];
}

// 141DED760  gfx_d3d/r_state.cpp
// Dispatches the compute shader in use over x * y * z elements: each count is rounded up to thread groups, the dirty
// constant buffers are uploaded, then ID3D11DeviceContext::Dispatch. Name from the PS4 builds' function of this
// shape; 141DED7F0 is the same code (their R_DispatchComputeShaderAndSyncToGraphics has nothing to sync on PC), and
// which of the two addresses is which is not known.
void R_DispatchComputeShader(char *state, unsigned int x, unsigned int y, unsigned int z)
{
	x = ThreadGroups(state, x, 0);
	y = ThreadGroups(state, y, 1);
	z = ThreadGroups(state, z, 2);
	R_FlushConstantBuffers(state);
	ComCall<void>(STATE_PTR(state, STATE_DEVICE), CTX_Dispatch, x, y, z);
}

// 141DED7F0  gfx_d3d/r_state.cpp
// Instruction for instruction the same as 141DED760.
void sub_141DED7F0(char *state, unsigned int x, unsigned int y, unsigned int z)
{
	x = ThreadGroups(state, x, 0);
	y = ThreadGroups(state, y, 1);
	z = ThreadGroups(state, z, 2);
	R_FlushConstantBuffers(state);
	ComCall<void>(STATE_PTR(state, STATE_DEVICE), CTX_Dispatch, x, y, z);
}

// 141D451F0  gfx_d3d/r_state.cpp
// Sets the three state objects a draw uses, each only when it differs from what the state last set: the blend state
// (no blend factor, every sample), the depth-stencil state with its stencil reference (set again when either
// changes) and the rasterizer state.
void sub_141D451F0(char *state, void *blendState, void *depthStencilState, void *rasterizerState,
	unsigned char stencilRef)
{
	void *device = STATE_PTR(state, STATE_DEVICE);
	if (STATE_PTR(state, STATE_BLEND_STATE) != blendState)
	{
		ComCall<void>(device, CTX_OMSetBlendState, blendState, (const float *)nullptr, 0xFFFFFFFFu);
		STATE_PTR(state, STATE_BLEND_STATE) = blendState;
	}
	if (STATE_PTR(state, STATE_DEPTH_STENCIL_STATE) != depthStencilState
		|| *(unsigned int *)(state + STATE_STENCIL_REF) != stencilRef)
	{
		ComCall<void>(STATE_PTR(state, STATE_DEVICE), CTX_OMSetDepthStencilState, depthStencilState,
			(unsigned int)stencilRef);
		STATE_PTR(state, STATE_DEPTH_STENCIL_STATE) = depthStencilState;
		*(unsigned int *)(state + STATE_STENCIL_REF) = stencilRef;
	}
	if (STATE_PTR(state, STATE_RASTERIZER_STATE) != rasterizerState)
	{
		ComCall<void>(device, CTX_RSSetState, rasterizerState);
		STATE_PTR(state, STATE_RASTERIZER_STATE) = rasterizerState;
	}
}

// 141D4A790  gfx_d3d/r_state.cpp
// Sets one viewport from an integer rectangle (x, y, width, height) and a depth range. The depth arguments arrive
// maximum first.
void sub_141D4A790(void *device, const int *rect, float maxDepth, float minDepth)
{
	float viewport[6];
	viewport[0] = (float)rect[0];
	viewport[1] = (float)rect[1];
	viewport[2] = (float)rect[2];
	viewport[3] = (float)rect[3];
	viewport[4] = minDepth;
	viewport[5] = maxDepth;
	ComCall<void>(device, CTX_RSSetViewports, 1u, (const float *)viewport);
}

// 141DEFC00  gfx_d3d/r_state.cpp
// Unbinds one compute-shader resource slot.
void sub_141DEFC00(void *device, unsigned int slot)
{
	void *none = nullptr;
	ComCall<void>(device, CTX_CSSetShaderResources, slot, 1u, &none);
}

// The surface of a render target the state draws to: the target's only one, or, for a target with several
// (+0xA8A), the one the state has selected.
static char *TargetSurface(char *targets, const char *state, unsigned long long renderTarget)
{
	char *target = targets + renderTarget * RENDER_TARGET_SIZE;
	unsigned int surface = 0;
	if (target[RENDER_TARGET_HAS_SURFACES])
		surface = *(const unsigned int *)(state + STATE_TARGET_SURFACE);
	return target + (unsigned long long)surface * TARGET_SURFACE_SIZE;
}

// 141DEE430  gfx_d3d/r_state.cpp
// Drops the scissor rectangle, if one is set: the scissor is set to the whole of the target in use, then at once
// to 8192 x 8192 (B0056). Probably the PS4 builds' R_ClearScissorStruct.
void sub_141DEE430(char *state)
{
	if (!*(int *)(state + STATE_SCISSOR_SET))
		return;
	unsigned long long renderTarget = *(unsigned short *)(state + STATE_RENDER_TARGET);
	char *targets = (char *)gfx_renderTargetState;
	*(int *)(state + STATE_SCISSOR_SET) = 0;
	void *device = STATE_PTR(state, STATE_DEVICE);
	const char *surface = TargetSurface(targets, state, renderTarget);
	int rect[4];
	rect[0] = 0;
	rect[1] = 0;
	rect[2] = *(const unsigned short *)surface;
	rect[3] = *(const unsigned short *)(surface + 2);
	ComCall<void>(device, CTX_RSSetScissorRects, 1u, (const int *)rect);
	rect[0] = 0;
	rect[1] = 0;
	rect[2] = 8192;
	rect[3] = 8192;
	ComCall<void>(STATE_PTR(state, STATE_DEVICE), CTX_RSSetScissorRects, 1u, (const int *)rect);
}

// 141DED680  gfx_d3d/r_state.cpp
// Binds the state's vertex streams firstStream..lastStream (none when firstStream is negative) from its buffer,
// stride and offset arrays, then makes sure stream 15 is the frontend's per-instance buffer (4 bytes an element,
// offset 0), binding it only when the state doesn't already have it.
void sub_141DED680(char *state, int firstStream, int lastStream)
{
	if (firstStream >= 0)
	{
		long long first = firstStream;
		ComCall<void>(STATE_PTR(state, STATE_DEVICE), CTX_IASetVertexBuffers, (unsigned int)firstStream,
			(unsigned int)(lastStream - firstStream + 1), state + STATE_STREAM_BUFFERS + first * 8,
			state + STATE_STREAM_STRIDES + first * 4, state + STATE_STREAM_OFFSETS + first * 4);
	}
	void *buffer = *(void **)(*(char **)(state + STATE_FRONTEND) + FRONTEND_INSTANCE_STREAM);
	unsigned int offset = 0;
	unsigned int stride = 4;
	if (STATE_PTR(state, STATE_INSTANCE_STREAM_BUFFER) != buffer
		|| *(int *)(state + STATE_INSTANCE_STREAM_OFFSET) != 0 || *(int *)(state + STATE_INSTANCE_STREAM_STRIDE) != 4)
	{
		STATE_PTR(state, STATE_INSTANCE_STREAM_BUFFER) = buffer;
		*(unsigned long long *)(state + STATE_INSTANCE_STREAM_STRIDE) = 4;  // stride 4, offset 0
		ComCall<void>(STATE_PTR(state, STATE_DEVICE), CTX_IASetVertexBuffers, (unsigned int)INSTANCE_STREAM, 1u,
			&buffer, &stride, &offset);
	}
}

// 141DEF480  gfx_d3d/r_state.cpp
// Makes an image the only render target, with no depth buffer: the image must be one of the 0x201 in the image
// table and have a render-target view. The state's viewport becomes the image's size and is marked changed. Name
// from the PS4 builds' function of this shape (RB_SetImageRenderTarget(GfxCmdBufState*, GfxImage const*)).
bool RB_SetImageRenderTarget(char *state, const char *image)
{
	long long index = (image - unk_150013CC0) / IMAGE_SIZE;
	if (index < 0 || index > IMAGE_COUNT - 1)
		return false;
	void *view = *(void **)(unk_150013CC0 + index * IMAGE_SIZE + IMAGE_TARGET_VIEW);
	if (!view)
		return false;
	ComCall<void>(STATE_PTR(state, STATE_DEVICE), CTX_OMSetRenderTargets, 1u, &view, (void *)nullptr);
	*(state + STATE_VIEWPORT_SET) = 1;
	*(unsigned int *)(state + STATE_VIEWPORT_WIDTH) = *(const unsigned short *)(image + IMAGE_WIDTH);
	*(unsigned int *)(state + STATE_VIEWPORT_HEIGHT) = *(const unsigned short *)(image + IMAGE_HEIGHT);
	*(unsigned short *)(state + STATE_RENDER_TARGET) = 0;
	*(unsigned int *)(state + STATE_VIEWPORT_X) = 0;
	*(unsigned long long *)(state + STATE_TARGET_COUNT) = 1;
	*(const char **)(state + STATE_TARGET_IMAGE) = image;
	*(state + STATE_VIEWPORT_CHANGED) = 1;
	return true;
}

// 141DEF570  gfx_d3d/r_state.cpp
// With more than one GPU rendering alternate frames, clears a render target's surface to zero the first time it
// is asked to (so no GPU reads what another one drew), and marks the surface. Nothing with one GPU. Name from the
// PS4 builds' function of this shape (RB_ClearRenderTargetForMultiGpu(GfxCmdBufState*, GfxRenderTargetId)).
void RB_ClearRenderTargetForMultiGpu(char *state, unsigned short renderTarget)
{
	if (dx_gpuCount < 2)
		return;
	char *surface = TargetSurface((char *)gfx_renderTargetState, state, renderTarget);
	if (surface[TARGET_SURFACE_CLEARED])
		return;
	float zero[4];
	zero[0] = zero[1] = zero[2] = zero[3] = 0.0f;
	ComCall<void>(STATE_PTR(state, STATE_DEVICE), CTX_ClearRenderTargetView, *(void **)(surface + TARGET_SURFACE_VIEW),
		(const float *)zero);
	TargetSurface((char *)gfx_renderTargetState, state, renderTarget)[TARGET_SURFACE_CLEARED] = 1;
}
