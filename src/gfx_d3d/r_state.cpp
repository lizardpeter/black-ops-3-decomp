// The render thread's code matrices: the view, projection and view-projection the shaders get, derived on demand
// from the view parms R_Set3D copied into the source state. Source path assumed from the engine lineage (IW's
// R_GetCodeMatrix and R_DeriveCodeMatrix have this shape); docs/late-latch.md, "How the camera reaches the shaders".
//
// Each group of four code matrices (base, inverse, transpose, inverse-transpose) carries a version per matrix; a
// matrix is made again only when its version is behind its group's (bumped by R_Set3D, RB_Set2D and the view-model
// switches). The camera-relative mode decides what the translation row holds: mode 0 moves it by the eye offset (the
// shaders get positions relative to the eye), mode 1 drops it (the gun's lists, drawn eye-relative).

#include <string.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_drawcall_bodies.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_rendertarget.h"
#include "gfx_d3d/r_state.h"
#include "universal/dvar.h"

extern const dvar_t *unk_1486BF690;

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
void R_SetStateInternal(char *state, void *blendState, void *depthStencilState, void *rasterizerState,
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

// 141DECF50  gfx_d3d/r_state.cpp
// Unbinds one vertex-shader resource slot.
void sub_141DECF50(void *device, unsigned int slot)
{
	void *none = nullptr;
	ComCall<void>(device, CTX_VSSetShaderResources, slot, 1u, &none);
}

// 141DECF20  gfx_d3d/r_state.cpp
// Unbinds one pixel-shader resource slot.
void sub_141DECF20(void *device, unsigned int slot)
{
	void *none = nullptr;
	ComCall<void>(device, CTX_PSSetShaderResources, slot, 1u, &none);
}

// Unbinds a slot for a shader type, as every function below does it: only these four types reach the device.
static void UnbindResource(void *device, unsigned int type, unsigned int slot)
{
	void *none;
	if (type == MTL_PIXEL_SHADER)
	{
		none = nullptr;
		ComCall<void>(device, CTX_PSSetShaderResources, slot, 1u, &none);
	}
	else if (type == MTL_VERTEX_SHADER)
	{
		none = nullptr;
		ComCall<void>(device, CTX_VSSetShaderResources, slot, 1u, &none);
	}
	else if (type == MTL_DOMAIN_SHADER)
	{
		none = nullptr;
		ComCall<void>(device, CTX_DSSetShaderResources, slot, 1u, &none);
	}
	else if (type == MTL_COMPUTE_SHADER)
	{
		none = nullptr;
		ComCall<void>(device, CTX_CSSetShaderResources, slot, 1u, &none);
	}
}

// 141DEE880  gfx_d3d/r_state.cpp
// Unbinds every texture the state has bound for the vertex, pixel and compute shaders (in that order, slots 0-63)
// and forgets them. Nothing without a device. The original passes the three unbind functions (141DECF50, 141DECF20,
// 141DEFC00) through std::function objects built on the stack; the calls made are the same.
void sub_141DEE880(char *state)
{
	if (!STATE_PTR(state, STATE_DEVICE))
		return;
	static const struct
	{
		unsigned int type;
		void (*unbind)(void *device, unsigned int slot);
	} passes[3] = {
		{MTL_VERTEX_SHADER, sub_141DECF50}, {MTL_PIXEL_SHADER, sub_141DECF20}, {MTL_COMPUTE_SHADER, sub_141DEFC00}};
	for (int pass = 0; pass < 3; pass++)
	{
		void **textures = (void **)(state + STATE_TEXTURES) + passes[pass].type * STATE_SLOTS_PER_SHADER_TYPE;
		for (unsigned int slot = 0; slot < STATE_SLOTS_PER_SHADER_TYPE; slot++)
		{
			if (!textures[slot])
				continue;
			passes[pass].unbind(STATE_PTR(state, STATE_DEVICE), slot);
			textures[slot] = nullptr;
		}
	}
}

// 141DEE310  gfx_d3d/r_state.cpp
// Unbinds every buffer the state has bound, slot by slot across the seven shader types, and forgets them (the
// entries of the types the device is not called for are cleared too). Nothing without a device.
void sub_141DEE310(char *state)
{
	if (!STATE_PTR(state, STATE_DEVICE))
		return;
	for (unsigned int slot = 0; slot < STATE_SLOTS_PER_SHADER_TYPE; slot++)
	{
		for (unsigned int type = 0; type < SHADER_TYPES; type++)
		{
			void **buffer = (void **)(state + STATE_BUFFERS) + type * STATE_SLOTS_PER_SHADER_TYPE + slot;
			if (!*buffer)
				continue;
			UnbindResource(STATE_PTR(state, STATE_DEVICE), type, slot);
			*buffer = nullptr;
		}
	}
}

// 141DEE0A0  gfx_d3d/r_state.cpp
// Before a render target is drawn to: finds every slot, of every shader type, where one of its textures is bound
// as a shader resource, unbinds it and forgets it. `texture` picks which of the surface's textures.
void sub_141DEE0A0(char *state, unsigned short renderTarget, unsigned char texture)
{
	char *surface = TargetSurface((char *)gfx_renderTargetState, state, renderTarget);
	void **bound = (void **)(surface + TARGET_SURFACE_TEXTURES) + texture;
	if (!*bound)
		return;
	void **textures = (void **)(state + STATE_TEXTURES);
	for (unsigned int type = 0; type < SHADER_TYPES; type++)
	{
		for (unsigned int slot = 0; slot < STATE_SLOTS_PER_SHADER_TYPE; slot++, textures++)
		{
			if (*textures != (void *)bound || !*textures)
				continue;
			*textures = nullptr;
			UnbindResource(STATE_PTR(state, STATE_DEVICE), type, slot);
		}
	}
}

// 141D4A9C0  gfx_d3d/r_state.cpp
// When the state is marked as needing it (+0x8104, cleared here either way), puts the device back to nothing
// bound: textures, buffers, the per-instance stream's record, and the index buffer if one is set.
void sub_141D4A9C0(char *state)
{
	if (!*(state + STATE_NEEDS_RESET))
		return;
	const bool enabled = unk_1486F0DA7 != 0;
	*(state + STATE_NEEDS_RESET) = 0;
	if (!enabled)
		return;
	sub_141DEE880(state);
	sub_141DEE310(state);
	STATE_PTR(state, STATE_INSTANCE_STREAM_BUFFER) = nullptr;
	*(unsigned long long *)(state + STATE_INSTANCE_STREAM_STRIDE) = 0;
	if (STATE_PTR(state, STATE_INDEX_BUFFER))
	{
		STATE_PTR(state, STATE_INDEX_BUFFER) = nullptr;
		ComCall<void>(STATE_PTR(state, STATE_DEVICE), CTX_IASetIndexBuffer, (void *)nullptr,
			(unsigned int)DXGI_FORMAT_R16_UINT, 0u);
	}
	*(unsigned int *)(state + STATE_RESET_COUNTER) = 0;
}

// 141DEE500  gfx_d3d/r_state.cpp
// Writes the shader constants that depend on the target size and the viewport: the target's size and its
// reciprocal, the viewport's half size (x, -y, 0, 1) and centre (x, y, 0, 0) as fractions of the target. Each
// constant's version counter is bumped; the viewport-changed mark is cleared.
void sub_141DEE500(char *state, const int *rect)
{
	*(state + STATE_VIEWPORT_CHANGED) = 0;
	const float width = (float)*(int *)(state + STATE_VIEWPORT_WIDTH);
	const float height = (float)*(int *)(state + STATE_VIEWPORT_HEIGHT);
	float *targetSize = (float *)(state + STATE_TARGET_SIZE);
	targetSize[0] = width;
	targetSize[1] = height;
	const float inverseWidth = 1.0f / width;
	const float inverseHeight = 1.0f / height;
	targetSize[2] = inverseWidth;
	targetSize[3] = inverseHeight;
	++*(unsigned short *)(state + STATE_TARGET_SIZE_VERSION);
	float *halfSize = (float *)(state + STATE_VIEWPORT_HALF_SIZE);
	halfSize[2] = 0.0f;
	halfSize[3] = 1.0f;
	const float halfHeight = (float)rect[3] * inverseHeight * 0.5f;
	const float halfWidth = (float)rect[2] * inverseWidth * 0.5f;
	halfSize[0] = halfWidth;
	halfSize[1] = -halfHeight;
	++*(unsigned short *)(state + STATE_VIEWPORT_HALF_SIZE_VERSION);
	float *centre = (float *)(state + STATE_VIEWPORT_CENTRE);
	centre[1] = (float)rect[1] * inverseHeight + halfHeight;
	*(unsigned long long *)(centre + 2) = 0;
	centre[0] = (float)rect[0] * inverseWidth + halfWidth;
	++*(unsigned short *)(state + STATE_VIEWPORT_CENTRE_VERSION);
}

// 141DEE620  gfx_d3d/r_state.cpp
// Sends the state's viewport and scissor to the device where they differ from what was last sent. The viewport
// is the state's rectangle, or the whole target when +0x22FC is 1; the viewport constants are rewritten every
// time. The scissor, when wanted, is clipped to the target surface in use (a negative origin moves to 0 and
// shrinks the size) and sent as left, top, right, bottom; when not wanted it is dropped (141DEE430).
void R_FlushViewportAndScissorUnconditional(char *state)
{
	int rect[4];
	if (*(state + STATE_VIEWPORT_SET) == 1)
	{
		rect[0] = 0;
		rect[1] = 0;
		rect[2] = *(int *)(state + STATE_VIEWPORT_WIDTH);
		rect[3] = *(int *)(state + STATE_VIEWPORT_HEIGHT);
	}
	else
	{
		memcpy(rect, state + STATE_VIEWPORT_RECT, sizeof(rect));
	}
	int *sent = (int *)(state + STATE_VIEWPORT_SENT);
	if (rect[0] != sent[0] || rect[1] != sent[1] || rect[2] != sent[2] || rect[3] != sent[3])
	{
		memcpy(sent, rect, sizeof(rect));
		sub_141D4A790(STATE_PTR(state, STATE_DEVICE), rect, *(float *)(state + STATE_DEPTH_RANGE),
			*(float *)(state + STATE_DEPTH_RANGE + 4));
	}
	sub_141DEE500(state, rect);
	if (!*(int *)(state + STATE_SCISSOR_WANTED))
	{
		sub_141DEE430(state);
		return;
	}
	const int *wanted = (const int *)(state + STATE_SCISSOR_RECT);
	int x = wanted[0];
	int y = wanted[1];
	int width = wanted[2];
	int height = wanted[3];
	if (x < 0)
	{
		width = (int)((unsigned int)width + (unsigned int)x);
		x = 0;
		if (width <= 0)
			width = 0;
	}
	if (y < 0)
	{
		height = (int)((unsigned int)height + (unsigned int)y);
		y = 0;
		if (height <= 0)
			height = 0;
	}
	const char *surface = TargetSurface((char *)gfx_renderTargetState, state,
		*(unsigned short *)(state + STATE_RENDER_TARGET));
	const int targetWidth = *(const unsigned short *)surface;
	const int targetHeight = *(const unsigned short *)(surface + 2);
	if (x > targetWidth)
	{
		x = targetWidth;
		width = 0;
	}
	if ((int)((unsigned int)width + (unsigned int)x) > targetWidth)
		width = targetWidth - x;
	if (y > targetHeight)
	{
		y = targetHeight;
		height = 0;
	}
	if ((int)((unsigned int)height + (unsigned int)y) > targetHeight)
		height = targetHeight - y;
	int *scissor = (int *)(state + STATE_SCISSOR_SENT);
	if (*(int *)(state + STATE_SCISSOR_SET) && x == scissor[0] && y == scissor[1] && width == scissor[2]
		&& height == scissor[3])
		return;
	*(int *)(state + STATE_SCISSOR_SET) = 1;
	scissor[0] = x;
	scissor[1] = y;
	scissor[2] = width;
	scissor[3] = height;
	rect[0] = x;
	rect[1] = y;
	rect[2] = (int)((unsigned int)width + (unsigned int)x);
	rect[3] = (int)((unsigned int)height + (unsigned int)y);
	ComCall<void>(STATE_PTR(state, STATE_DEVICE), CTX_RSSetScissorRects, 1u, (const int *)rect);
}

// 141DEEA80  gfx_d3d/r_state.cpp
// Unbinds a texture from every vertex, pixel and compute shader slot the state has it in, and forgets it there.
// The original does each shader type through 141DEEB30, a helper that takes the unbind function as a
// std::function; the calls on the device are the same.
void sub_141DEEA80(char *state, const void *texture)
{
	static const struct
	{
		unsigned int type;
		void (*unbind)(void *device, unsigned int slot);
	} passes[3] = {
		{MTL_VERTEX_SHADER, sub_141DECF50}, {MTL_PIXEL_SHADER, sub_141DECF20}, {MTL_COMPUTE_SHADER, sub_141DEFC00}};
	for (int pass = 0; pass < 3; pass++)
	{
		const void **textures = (const void **)(state + STATE_TEXTURES)
			+ passes[pass].type * STATE_SLOTS_PER_SHADER_TYPE;
		for (unsigned int slot = 0; slot < STATE_SLOTS_PER_SHADER_TYPE; slot++)
		{
			if (textures[slot] != texture)
				continue;
			passes[pass].unbind(STATE_PTR(state, STATE_DEVICE), slot);
			textures[slot] = nullptr;
		}
	}
}

// 141DEEC00  gfx_d3d/r_state.cpp
// Before a render target is bound: unbinds its colour textures (the surface's textures 2 onward, one per colour
// view) and then its texture 0 from the shader slots.
void sub_141DEEC00(char *state, unsigned short renderTarget)
{
	const unsigned long long offset = (unsigned long long)renderTarget * RENDER_TARGET_SIZE;
	const unsigned int count = *(unsigned short *)((char *)gfx_renderTargetState + offset + RENDER_TARGET_COLOR_COUNT);
	for (unsigned int i = 0; i < count; i++)
	{
		char *surface = TargetSurface((char *)gfx_renderTargetState, state, renderTarget);
		sub_141DEEA80(state, surface + TARGET_SURFACE_TEXTURES + (unsigned long long)(unsigned char)(i + 2) * 8);
	}
	sub_141DEEA80(state, TargetSurface((char *)gfx_renderTargetState, state, renderTarget) + TARGET_SURFACE_TEXTURES);
}

// Binds colour views and a depth view, with the state's unordered-access views when it has any.
static void SetTargets(char *state, void *device, unsigned int count, void *views, void *depthView)
{
	const int uavCount = *(int *)(state + STATE_UAV_COUNT);
	if (!uavCount)
		ComCall<void>(device, CTX_OMSetRenderTargets, count, views, depthView);
	else
		ComCall<void>(device, CTX_OMSetRenderTargetsAndUnorderedAccessViews, count, views, depthView,
			*(unsigned int *)(state + STATE_UAV_START), (unsigned int)uavCount, state + STATE_UAV_VIEWS,
			unk_1430FACB0);
}

// What every target change ends with: the target's id and colour count recorded, the viewport origin cleared and
// the viewport marked changed.
static void TargetChanged(char *state, unsigned short renderTarget, unsigned int slice)
{
	*(unsigned short *)(state + STATE_RENDER_TARGET) = renderTarget;
	const unsigned int count = *(unsigned short *)((char *)gfx_renderTargetState
		+ (unsigned long long)renderTarget * RENDER_TARGET_SIZE + RENDER_TARGET_COLOR_COUNT);
	*(unsigned int *)(state + STATE_TARGET_SLICE) = slice;
	STATE_PTR(state, STATE_TARGET_IMAGE) = nullptr;
	*(unsigned int *)(state + STATE_VIEWPORT_X) = 0;
	*(unsigned int *)(state + STATE_TARGET_COUNT) = count;
	*(state + STATE_VIEWPORT_CHANGED) = 1;
}

// 141DEECD0  gfx_d3d/r_state.cpp
// Makes a render target the one drawn to, unless it already is. Target 0 means none: the device's targets are
// unbound. Otherwise the target's textures are unbound from the shader slots, its colour views and first depth
// view are bound (with the unordered-access views, if any), and the viewport is set to the whole surface.
// Without a device only the state is updated.
void RB_SetRenderTarget(char *state, unsigned short renderTarget)
{
	const unsigned short current = *(unsigned short *)(state + STATE_RENDER_TARGET);
	if (renderTarget == current)
		return;
	*(state + STATE_VIEWPORT_SET) = (char)unk_142ED1490[renderTarget];
	char *surface = TargetSurface((char *)gfx_renderTargetState, state, renderTarget);
	*(unsigned int *)(state + STATE_VIEWPORT_WIDTH) = *(unsigned short *)surface;
	*(unsigned int *)(state + STATE_VIEWPORT_HEIGHT) = *(unsigned short *)(surface + 2);
	if (!renderTarget)
	{
		void *device = STATE_PTR(state, STATE_DEVICE);
		*(unsigned short *)(state + STATE_RENDER_TARGET) = 0;
		*(unsigned long long *)(state + STATE_VIEWPORT_SENT) = 0;
		*(unsigned long long *)(state + STATE_VIEWPORT_SENT + 8) = 0;
		if (device)
			ComCall<void>(device, CTX_OMSetRenderTargets, 0u, (void *)nullptr, (void *)nullptr);
	}
	else
	{
		char *oldViews = TargetSurface((char *)gfx_renderTargetState, state, current) + TARGET_SURFACE_VIEWS;
		char *views = surface + TARGET_SURFACE_VIEWS;
		bool bind = true;
		if (oldViews != views)
		{
			int *sent = (int *)(state + STATE_VIEWPORT_SENT);
			sent[1] = 0;
			sent[0] = 0;
			sent[2] = *(unsigned short *)surface;
			sent[3] = *(unsigned short *)(surface + 2);
		}
		else if (**(void ***)(oldViews + 0x40) == **(void ***)(views + 0x40))
		{
			bind = false;
		}
		void *device = bind ? STATE_PTR(state, STATE_DEVICE) : nullptr;
		if (device)
		{
			sub_141DEEC00(state, renderTarget);
			const unsigned int count = *(unsigned short *)((char *)gfx_renderTargetState
				+ (unsigned long long)renderTarget * RENDER_TARGET_SIZE + RENDER_TARGET_COLOR_COUNT);
			SetTargets(state, device, count, views, **(void ***)(views + 0x40));
			sub_141D4A790(device, (const int *)(state + STATE_VIEWPORT_SENT), *(float *)(state + STATE_DEPTH_RANGE),
				*(float *)(state + STATE_DEPTH_RANGE + 4));
		}
	}
	TargetChanged(state, renderTarget, 0);
}

// 141DEEF70  gfx_d3d/r_state.cpp
// Makes one slice of a render target (a cube face, an array layer) the target: the colour view of that slice
// (slices past 7 use view 7, negative ones view 0) and the depth view of the slice as given. Always binds unless
// the state already has this target and slice; the state must have a device.
void RB_SetRenderTargetSlice(char *state, unsigned short renderTarget, unsigned int slice)
{
	if (renderTarget == *(unsigned short *)(state + STATE_RENDER_TARGET)
		&& slice == *(unsigned int *)(state + STATE_TARGET_SLICE))
		return;
	*(state + STATE_VIEWPORT_SET) = (char)unk_142ED1490[renderTarget];
	void *device = STATE_PTR(state, STATE_DEVICE);
	char *surface = TargetSurface((char *)gfx_renderTargetState, state, renderTarget);
	*(unsigned int *)(state + STATE_VIEWPORT_WIDTH) = *(unsigned short *)surface;
	*(unsigned int *)(state + STATE_VIEWPORT_HEIGHT) = *(unsigned short *)(surface + 2);
	int index = (int)slice >= 7 ? 7 : (int)slice;
	if (index <= 0)
		index = 0;
	void *view = *(void **)(surface + TARGET_SURFACE_VIEWS + (long long)index * 8);
	void *depthView = (*(void ***)(surface + TARGET_SURFACE_DEPTH_VIEWS))[slice];
	int *sent = (int *)(state + STATE_VIEWPORT_SENT);
	*(unsigned long long *)sent = 0;
	sent[2] = *(unsigned short *)surface;
	sent[3] = *(unsigned short *)(surface + 2);
	SetTargets(state, device, 1, &view, depthView);
	sub_141D4A790(device, sent, *(float *)(state + STATE_DEPTH_RANGE), *(float *)(state + STATE_DEPTH_RANGE + 4));
	TargetChanged(state, renderTarget, slice);
}

// 141DEF180  gfx_d3d/r_state.cpp
// Binds a group of render targets: up to eight colour views, each one view of some target, and the first depth
// view of the group's depth target if it has one. The viewport becomes the whole of the depth target, or of the
// first colour target when there is no depth target (0 x 0 with neither), and is sent to the device here. The
// state records target id 1 and the colour count.
void RB_SetRenderTargetCombo(char *state, const char *group)
{
	char *targets = (char *)gfx_renderTargetState;
	const unsigned short depthTarget = *(const unsigned short *)(group + TARGET_GROUP_DEPTH);
	unsigned int height = 0;
	if (depthTarget)
	{
		const char *surface = TargetSurface(targets, state, depthTarget);
		*(unsigned int *)(state + STATE_VIEWPORT_WIDTH) = *(const unsigned short *)surface;
		height = *(const unsigned short *)(TargetSurface(targets, state,
			*(const unsigned short *)(group + TARGET_GROUP_DEPTH)) + 2);
	}
	else if (*(const unsigned int *)(group + TARGET_GROUP_COUNT))
	{
		const char *surface = TargetSurface(targets, state, *(const unsigned short *)(group + TARGET_GROUP_COLORS));
		*(unsigned int *)(state + STATE_VIEWPORT_WIDTH) = *(const unsigned short *)surface;
		height = *(const unsigned short *)(TargetSurface(targets, state,
			*(const unsigned short *)(group + TARGET_GROUP_COLORS)) + 2);
	}
	else
	{
		*(unsigned int *)(state + STATE_VIEWPORT_WIDTH) = 0;
	}
	*(unsigned int *)(state + STATE_VIEWPORT_HEIGHT) = height;
	*(state + STATE_VIEWPORT_SET) = 1;
	void *depthView = nullptr;
	if (*(const unsigned short *)(group + TARGET_GROUP_DEPTH))
		depthView = **(void ***)(TargetSurface(targets, state, *(const unsigned short *)(group + TARGET_GROUP_DEPTH))
			+ TARGET_SURFACE_DEPTH_VIEWS);
	void *views[8];
	const unsigned int count = *(const unsigned int *)(group + TARGET_GROUP_COUNT);
	for (unsigned int i = 0; i < count; i++)
	{
		const char *color = group + (unsigned long long)(unsigned char)(i + 2) * 4;
		const char *surface = TargetSurface(targets, state, *(const unsigned short *)color);
		views[i] = *(void **)(surface + (unsigned long long)*(const unsigned char *)(color + 2) * 8 - 8);
	}
	int *sent = (int *)(state + STATE_VIEWPORT_SENT);
	sent[2] = *(int *)(state + STATE_VIEWPORT_WIDTH);
	*(unsigned long long *)sent = 0;
	sent[3] = *(int *)(state + STATE_VIEWPORT_HEIGHT);
	SetTargets(state, STATE_PTR(state, STATE_DEVICE), *(const unsigned int *)(group + TARGET_GROUP_COUNT), views,
		depthView);
	float viewport[6];
	viewport[0] = (float)sent[0];
	viewport[1] = (float)sent[1];
	viewport[2] = (float)sent[2];
	viewport[3] = (float)sent[3];
	viewport[4] = *(float *)(state + STATE_DEPTH_RANGE + 4);
	viewport[5] = *(float *)(state + STATE_DEPTH_RANGE);
	ComCall<void>(STATE_PTR(state, STATE_DEVICE), CTX_RSSetViewports, 1u, (const float *)viewport);
	*(unsigned short *)(state + STATE_RENDER_TARGET) = GROUP_RENDER_TARGET;
	*(unsigned int *)(state + STATE_TARGET_COUNT) = *(const unsigned int *)(group + TARGET_GROUP_COUNT);
	*(unsigned int *)(state + STATE_TARGET_SLICE) = 0;
	STATE_PTR(state, STATE_TARGET_IMAGE) = nullptr;
	*(unsigned int *)(state + STATE_VIEWPORT_X) = 0;
	*(state + STATE_VIEWPORT_CHANGED) = 1;
}

// 141DEFA50  gfx_d3d/r_state.cpp
// Sets the unordered-access views drawn to alongside the render targets: `count` of them from `startSlot`
// (none when they would run past slot 8). Each binding is a resource and a byte saying which kind it is: a
// texture's view is its first pointer, a buffer's is at +8. The device is told (render targets bound again, with
// the views or without) only when the count, the start slot, a binding or a non-default initial count changed.
void R_SetPixelShaderUAVs(char *state, unsigned int startSlot, unsigned int count, const char *bindings,
	const unsigned int *initialCounts)
{
	const unsigned int used = startSlot + count <= UAV_SLOTS ? count : 0;
	const unsigned int *counts = initialCounts ? initialCounts : unk_1487D9AC0;
	bool changed = *(unsigned int *)(state + STATE_UAV_COUNT) != used;
	*(unsigned int *)(state + STATE_UAV_COUNT) = used;
	if (used)
	{
		const bool moved = *(unsigned int *)(state + STATE_UAV_START) != startSlot;
		*(unsigned int *)(state + STATE_UAV_START) = startSlot;
		changed |= moved;
		for (unsigned int i = 0; i < used; i++)
		{
			char *entry = state + STATE_UAV_BINDINGS + (unsigned long long)i * 16;
			const char *binding = bindings + (unsigned long long)i * 16;
			bool differs = counts[i] != 0xFFFFFFFFu;
			if (*(void **)entry != *(void *const *)binding || entry[8] != binding[8])
				differs = true;
			changed |= differs;
			memcpy(entry, binding, 16);
			void **resource = *(void **const *)binding;
			*(void **)(state + STATE_UAV_VIEWS + (unsigned long long)i * 8) = binding[8] ? resource[0] : resource[1];
		}
	}
	if (!changed)
		return;
	const unsigned short renderTarget = *(unsigned short *)(state + STATE_RENDER_TARGET);
	const unsigned int slice = *(unsigned int *)(state + STATE_TARGET_SLICE);
	char *target = (char *)gfx_renderTargetState + (unsigned long long)renderTarget * RENDER_TARGET_SIZE;
	const unsigned int colorCount = *(unsigned short *)(target + RENDER_TARGET_COLOR_COUNT);
	char *views = TargetSurface((char *)gfx_renderTargetState, state, renderTarget) + TARGET_SURFACE_VIEWS;
	void *device = STATE_PTR(state, STATE_DEVICE);
	void *depthView = (*(void ***)(views + 0x40))[slice];
	if (used)
		ComCall<void>(device, CTX_OMSetRenderTargetsAndUnorderedAccessViews, colorCount, views, depthView,
			*(unsigned int *)(state + STATE_UAV_START), *(unsigned int *)(state + STATE_UAV_COUNT),
			state + STATE_UAV_VIEWS, counts);
	else
		ComCall<void>(device, CTX_OMSetRenderTargets, colorCount, views, depthView);
}

// Records one vertex stream in the state when it differs from what is there. Returns whether it did.
static bool SetStream(char *state, int stream, void *buffer, int offset, int stride)
{
	void **buffers = (void **)(state + STATE_STREAM_BUFFERS);
	int *strides = (int *)(state + STATE_STREAM_STRIDES);
	int *offsets = (int *)(state + STATE_STREAM_OFFSETS);
	if (buffers[stream] == buffer && offsets[stream] == offset && strides[stream] == stride)
		return false;
	buffers[stream] = buffer;
	offsets[stream] = offset;
	strides[stream] = stride;
	return true;
}

// Sets the state's three vertex streams and sends the device the range from the first to the last that changed
// (first -1 when none did: 141DED680 then only checks the per-instance stream).
static void SetStreams(char *state, void *buffer0, int offset0, int stride0, void *buffer1, int stride1,
	void *buffer2, int stride2)
{
	int first = -1;
	if (SetStream(state, 0, buffer0, offset0, stride0))
		first = 0;
	int last = first;
	if (SetStream(state, 1, buffer1, 0, stride1))
	{
		last = 1;
		if (first < 0)
			first = 1;
	}
	if (SetStream(state, 2, buffer2, 0, stride2))
	{
		last = 2;
		if (first < 0)
			first = 2;
	}
	sub_141DED680(state, first, last);
}

// 141D45060  gfx_d3d/r_state.cpp
// One vertex buffer on stream 0, at an offset; streams 1 and 2 cleared.
void sub_141D45060(char *state, void *buffer, int offset, int stride)
{
	SetStreams(state, buffer, offset, stride, nullptr, 0, nullptr, 0);
}

// 141D45120  gfx_d3d/r_state.cpp
// Three vertex buffers on streams 0-2, each from its start. Each buffer comes with a second value the function
// does not use.
void sub_141D45120(char *state, void *buffer0, unsigned long long, int stride0, void *buffer1, unsigned long long,
	int stride1, void *buffer2, unsigned long long, int stride2)
{
	SetStreams(state, buffer0, 0, stride0, buffer1, stride1, buffer2, stride2);
}

// 141D45910  gfx_d3d/r_state.cpp
// Runs prepared draws from list[index] on, for as long as they share a key, a group and flags, and returns how
// many it ran. Each: the input layout for its vertex type, its object's three vertex-shader textures (slots 1-3)
// when it has an object that wants them, its index buffer and vertex streams, the constant buffers, then one
// instanced draw, or one indirect draw per argument.
int sub_141D45910(char *state, const GfxDrawCallList *list, unsigned int index)
{
	int drawn = 0;
	unsigned int key = 0xFFFFFFFF;
	unsigned short flags = 0;
	unsigned short group = 0xFFFF;
	if (index >= list->count)
		return 0;
	do
	{
		const GfxDrawCall *draw = list->draws[index];
		if (key != 0xFFFFFFFF && (unsigned int)((draw->key >> 27) & 0xFFFF) != key)
			break;
		if (drawn && (draw->flags != flags || draw->group != group))
			break;
		flags = draw->flags;
		key = (unsigned int)((draw->key >> 27) & 0xFFFF);
		group = draw->group;
		const unsigned int streamCount = draw->streamCount;
		*(unsigned int *)(state + STATE_VERTEX_TYPE) = draw->vertexType;
		R_UpdateVertexDecl(state);

		if ((draw->key & 1) && ((draw->key >> 1) & 0x3FFFF))
		{
			const char *object = unk_145BC9F60
				+ (unsigned long long)((unsigned int)((draw->key >> 1) & 0x3FFFF) - 1) * DRAW_OBJECT_SIZE;
			if (*(const unsigned char *)(object + DRAW_OBJECT_FLAGS) & 2)
			{
				const char *textures = *(const char *const *)(object + DRAW_OBJECT_DATA) + DRAW_OBJECT_TEXTURES;
				R_SetShaderTexture(state, MTL_VERTEX_SHADER, 1, textures);
				R_SetShaderTexture(state, MTL_VERTEX_SHADER, 2, textures + 8);
				R_SetShaderTexture(state, MTL_VERTEX_SHADER, 3, textures + 16);
			}
		}

		void *indexBuffer = draw->indexBuffer;
		if (*(void **)(state + STATE_INDEX_BUFFER) != indexBuffer)
		{
			*(void **)(state + STATE_INDEX_BUFFER) = indexBuffer;
			ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_IASetIndexBuffer, indexBuffer, DXGI_FORMAT_R16_UINT, 0);
		}

		if (streamCount == 0)
			sub_141D45120(state, nullptr, 0, 0, nullptr, 0, 0, nullptr, 0, 0);
		else if (streamCount == 1)
			sub_141D45060(state, draw->vertexBuffers[0], 0, draw->strides[0]);
		else if (streamCount == 2)
			SetStreams(state, draw->vertexBuffers[0], 0, draw->strides[0], draw->vertexBuffers[1], draw->strides[1],
				nullptr, 0);
		else if (streamCount == 3)
			sub_141D45120(state, draw->vertexBuffers[0], 0, draw->strides[0], draw->vertexBuffers[1], 0,
				draw->strides[1], draw->vertexBuffers[2], 0, draw->strides[2]);

		if (flags & DRAW_CALL_INDIRECT)
		{
			const unsigned int count = draw->indirect.argumentCount;
			const unsigned int first = draw->indirect.firstArgument;
			void *const *argumentBuffer = draw->indirect.argumentBuffer;
			sub_141DF1D00(state);
			void *arguments = *argumentBuffer;
			for (unsigned int i = 0; i < count; ++i)
				ComCall<void>(*(void **)(state + STATE_DEVICE), CTX_DrawIndexedInstancedIndirect, arguments,
					(first + i) * INDIRECT_ARGUMENT_SIZE);
		}
		else
		{
			void *device = *(void **)(state + STATE_DEVICE);
			sub_141DF1D00(state);
			ComCall<void>(device, CTX_DrawIndexedInstanced, draw->direct.indexCount, draw->direct.instanceCount,
				draw->direct.startIndex, draw->direct.baseVertex, draw->direct.startInstance);
		}
		++drawn;
		++index;
	} while (index < list->count);
	return drawn;
}

// 141DE9BE0  gfx_d3d/r_state.cpp
// Bind a draw's technique. A decal takes its own depth-stencil state and the usual rasterizer, even when
// the draw asks for the second pair. The blend state and stencil reference are common to all three.
void sub_141DE9BE0(char *state, int second, int decal)
{
	const char *technique = *(const char *const *)(state + STATE_TECHNIQUE);
	const char *drawMethod = technique + TECHNIQUE_DRAW_METHODS
		+ (unsigned char)state[STATE_DRAW_METHOD_TYPE] * TECHNIQUE_DRAW_METHOD_SIZE;
	*(const char **)(state + STATE_PIPELINE) = drawMethod;

	const GfxStateMap *map = *(const GfxStateMap *const *)(technique + TECHNIQUE_STATE_MAP);
	void *depthStencil = decal ? map->decalDepthStencilState : second ? map->secondDepthStencilState : map->depthStencilState;
	void *rasterizer = second && !decal ? map->secondRasterizerState : map->rasterizerState;
	R_SetStateInternal(state, map->blendState, depthStencil, rasterizer, map->stencilRef);
	R_SetShaderPipeline(state, drawMethod);
	R_SetupDrawMethodArgs(state, (unsigned char)drawMethod[PIPELINE_ARGUMENT_COUNT],
		*(const MaterialShaderArgument *const *)(drawMethod + PIPELINE_ARGUMENTS));
}

// 141D45D40  gfx_d3d/r_state.cpp
// Draws list[index] and those that go with it, by the material's technique the list asks for, and returns how many draws that
// took care of; without such a technique they are passed over. While the draws run, images that they have of their own take the
// place of the material's.
int sub_141D45D40(char *state, GfxDrawCallList *list, unsigned int index)
{
	return drawcall::Run(state, list, index);
}

// ---- state objects ------------------------------------------------------------------------------------------
// Names and order from the PS4 builds' r_state.cpp (R_HW_CreateBlendState, R_HW_CreateDepthStencilState,
// R_HW_CreateRasterizerState, and the three RB_GfxStateMap_*Less comparators). Each keeps every object it has made
// in an array sorted by its comparator, looks there first, and sorts the array again after adding to it. The exe
// inlines the reverse comparison that checks the result of each lower bound search.

// 141DC57D0  gfx_d3d/r_state.cpp
// A single blend description sorts before independent ones. Only the targets the device uses count.
bool RB_GfxStateMap_BlendStateLess(const GfxStateMap &a, const GfxStateMap &b)
{
	const unsigned int separate = a.flags & 1;
	if (separate != (b.flags & 1))
		return separate == 0;
	const unsigned int count = separate ? 8 : 1;
	for (unsigned int i = 0; i < count; ++i)
	{
		if (a.blend[i] != b.blend[i])
			return a.blend[i] < b.blend[i];
	}
	return false;
}

// 141DC5820  gfx_d3d/r_state.cpp
bool RB_GfxStateMap_DepthStencilStateLess(const GfxStateMap &a, const GfxStateMap &b)
{
	if (a.depth != b.depth)
		return a.depth < b.depth;
	if (a.stencilFront != b.stencilFront)
		return a.stencilFront < b.stencilFront;
	return a.stencilBack < b.stencilBack;
}

// 141DC5840  gfx_d3d/r_state.cpp
bool RB_GfxStateMap_PrimitiveStateLess(const GfxStateMap &a, const GfxStateMap &b)
{
	return a.flags < b.flags;
}

// 141DEFC30  gfx_d3d/r_state.cpp
// The first state map in [first, last) that is not less than the value (std::lower_bound). The exe calls this
// from R_HW_CreateBlendState and has the same loop inline in the other two.
GfxStateMap *sub_141DEFC30(GfxStateMap *first, GfxStateMap *last, const GfxStateMap *value, GfxStateMapLess *less)
{
	long long count = last - first;
	while (count > 0)
	{
		const long long half = (long long)((unsigned long long)count >> 1);
		GfxStateMap *middle = first + half;
		if (less(*middle, *value))
		{
			first = middle + 1;
			count += -1 - half;
		}
		else
		{
			count = half;
		}
	}
	return first;
}

// 141DED880  gfx_d3d/r_state.cpp
// One render target's blend bits as the device's description. Bits 2-5, 6-8 and 9-12 are the colour source
// factor, operation and destination factor; bits 13-16, 17-19 and 20-23 the same for alpha; bits 24-27 the write
// mask. An operation of 0 is "off": blending is enabled when either is on, and the one that is off then keeps
// what the target has (zero source, one destination). The factor index is four bits wide and the table has
// twelve entries (B0067). The first parameter is not used. (The PS4 builds have this as a lambda in
// R_HW_CreateBlendStateInternal.)
void sub_141DED880(void *, const unsigned int *blend, D3D11_RENDER_TARGET_BLEND_DESC *desc)
{
	desc->BlendEnable = (*blend & 0x1C0) || (*blend & 0xE0000) ? 1 : 0;
	if (*blend & 0x1C0)
	{
		desc->SrcBlend = unk_142ED1540[(*blend >> 2) & 0xF];
		desc->BlendOp = (*blend >> 6) & 7;
		desc->DestBlend = unk_142ED1540[(*blend >> 9) & 0xF];
	}
	else
	{
		desc->SrcBlend = D3D11_BLEND_ZERO;
		desc->BlendOp = D3D11_BLEND_OP_ADD;
		desc->DestBlend = D3D11_BLEND_ONE;
	}
	if (*blend & 0xE0000)
	{
		desc->SrcBlendAlpha = unk_142ED1540[(*blend >> 13) & 0xF];
		desc->BlendOpAlpha = (*blend >> 17) & 7;
		desc->DestBlendAlpha = unk_142ED1540[(*blend >> 20) & 0xF];
	}
	else
	{
		desc->SrcBlendAlpha = D3D11_BLEND_ZERO;
		desc->BlendOpAlpha = D3D11_BLEND_OP_ADD;
		desc->DestBlendAlpha = D3D11_BLEND_ONE;
	}
	desc->RenderTargetWriteMask = *((const unsigned char *)blend + 3) & 0xF;
}

// Adds a state map and the object made from it to one of the arrays, and sorts the array.
static void RememberState(GfxStateMap *states, unsigned int *count, const GfxStateMap *stateMap, void *GfxStateMap::*object,
	void *made, GfxStateMapLess *less)
{
	GfxStateMap *entry = &states[*count];
	*count = *count + 1;
	*entry = *stateMap;
	entry->*object = made;
	sub_141DEFCE0(states, states + *count, (long long)*count, less);
}

// 141DED960  gfx_d3d/r_state.cpp
// The device's blend state for a state map's blend bits: the one made before for the same bits, or a new one.
// One description for all targets, or eight when flags bit 0 is set; without it the other seven descriptions are
// passed as they lie on the stack (the device does not read them). What CreateBlendState returns is not looked
// at (B0068).
void *R_HW_CreateBlendState(const GfxStateMap *stateMap)
{
	if (unk_1546836B8)
	{
		GfxStateMap *end = unk_154895110 + unk_1546836B8;
		GfxStateMap *found = sub_141DEFC30(unk_154895110, end, stateMap, RB_GfxStateMap_BlendStateLess);
		end = unk_154895110 + unk_1546836B8;
		if (found != end && !RB_GfxStateMap_BlendStateLess(*stateMap, *found))
			return found->blendState;
	}

	D3D11_BLEND_DESC desc;
	desc.AlphaToCoverageEnable = 0;
	desc.IndependentBlendEnable = stateMap->flags & 1;
	if (desc.IndependentBlendEnable)
	{
		for (int i = 0; i < 8; ++i)
			sub_141DED880(nullptr, &stateMap->blend[i], &desc.RenderTarget[i]);
	}
	else
	{
		sub_141DED880(nullptr, &stateMap->blend[0], &desc.RenderTarget[0]);
	}
	void *made;
	ComCall<int>(dx_device, DEV_CreateBlendState, &desc, &made);
	RememberState(unk_154895110, &unk_1546836B8, stateMap, &GfxStateMap::blendState, made,
		RB_GfxStateMap_BlendStateLess);
	return made;
}

// 141DEDB30  gfx_d3d/r_state.cpp
// The device's depth-stencil state for a state map's depth and stencil bits. The stencil mask bits (13-20) are
// set in the key, so states that differ only in them share an object; the object's read and write masks are
// always 0xFF. Depth is tested when bits 1-3 are not 0. With neither face's stencil on, the faces' operations
// are passed as zeros.
void *R_HW_CreateDepthStencilState(const GfxStateMap *stateMap)
{
	GfxStateMap key = *stateMap;
	key.stencilBack |= 0x1FE000;
	key.stencilFront |= 0x1FE000;
	if (unk_1546836BC)
	{
		GfxStateMap *found = sub_141DEFC30(unk_154893510, unk_154893510 + unk_1546836BC, &key,
			RB_GfxStateMap_DepthStencilStateLess);
		if (found != unk_154893510 + unk_1546836BC && !RB_GfxStateMap_DepthStencilStateLess(key, *found))
			return found->depthStencilState;
	}

	D3D11_DEPTH_STENCIL_DESC desc;
	memset(&desc, 0, sizeof(desc));
	desc.DepthEnable = (key.depth & 0xE) != 0;
	desc.DepthWriteMask = key.depth & 1;
	desc.DepthFunc = unk_142ECC618[(key.depth >> 1) & 7];
	if ((key.stencilFront & 1) || (key.stencilBack & 1))
	{
		desc.StencilEnable = 1;
		desc.StencilReadMask = 0xFF;
		desc.StencilWriteMask = 0xFF;
		desc.FrontFace.StencilPassOp = unk_142ED1520[(key.stencilFront >> 1) & 7];
		desc.FrontFace.StencilFailOp = unk_142ED1520[(key.stencilFront >> 4) & 7];
		desc.FrontFace.StencilDepthFailOp = unk_142ED1520[(key.stencilFront >> 7) & 7];
		desc.FrontFace.StencilFunc = unk_142ED1500[(key.stencilFront >> 10) & 7];
		desc.BackFace.StencilPassOp = unk_142ED1520[(key.stencilBack >> 1) & 7];
		desc.BackFace.StencilFailOp = unk_142ED1520[(key.stencilBack >> 4) & 7];
		desc.BackFace.StencilDepthFailOp = unk_142ED1520[(key.stencilBack >> 7) & 7];
		desc.BackFace.StencilFunc = unk_142ED1500[(key.stencilBack >> 10) & 7];
	}
	void *made;
	ComCall<int>(dx_device, DEV_CreateDepthStencilState, &desc, &made);
	RememberState(unk_154893510, &unk_1546836BC, &key, &GfxStateMap::depthStencilState, made,
		RB_GfxStateMap_DepthStencilStateLess);
	return made;
}

// 141DEDE30  gfx_d3d/r_state.cpp
// The device's rasterizer state for a state map's flags and the caller's depth-clip choice, which goes into the
// key as bit 6 (bit 0, the blend flag, is cleared in it). Solid unless bit 5; culling from bits 1-2; clockwise
// front faces; scissor always on; depth bias from bits 3-4: 0, 1 and 2 give bias 250 a step, slope 2 a step and a
// clamp of a millionth a step, 3 gives bias -4, slope -4 and clamp -0.1.
void *R_HW_CreateRasterizerState(const GfxStateMap *stateMap, unsigned char depthClip)
{
	GfxStateMap key = *stateMap;
	key.flags = (stateMap->flags & 0xFFFFFFBE) | ((unsigned int)depthClip << 6);
	if (unk_1546836B4)
	{
		GfxStateMap *found = sub_141DEFC30(unk_154891910, unk_154891910 + unk_1546836B4, &key,
			RB_GfxStateMap_PrimitiveStateLess);
		if (found != unk_154891910 + unk_1546836B4 && !RB_GfxStateMap_PrimitiveStateLess(key, *found))
			return found->rasterizerState;
	}

	D3D11_RASTERIZER_DESC desc;
	desc.DepthClipEnable = depthClip;
	desc.FrontCounterClockwise = 0;
	desc.MultisampleEnable = 0;
	desc.AntialiasedLineEnable = 0;
	desc.ScissorEnable = 1;
	desc.FillMode = (~(key.flags >> 5) & 1) | 2;
	desc.CullMode = unk_142ED1570[(key.flags >> 1) & 3];
	const unsigned int bias = (key.flags >> 3) & 3;
	if (bias == 3)
	{
		desc.SlopeScaledDepthBias = -4.0f;
		desc.DepthBias = -4;
		desc.DepthBiasClamp = -0.1f;
	}
	else
	{
		const float step = (float)(int)bias;
		desc.DepthBias = (int)bias * 250;
		desc.SlopeScaledDepthBias = step + step;
		desc.DepthBiasClamp = step * 0.000001f;
	}
	void *made;
	ComCall<int>(dx_device, DEV_CreateRasterizerState, &desc, &made);
	RememberState(unk_154891910, &unk_1546836B4, &key, &GfxStateMap::rasterizerState, made,
		RB_GfxStateMap_PrimitiveStateLess);
	return made;
}


// 141DEF640  gfx_d3d/r_state.cpp
// Clears the target in use: its second colour (8) or its colours (4), then its depth (1) and stencil (2). With a
// viewport only that rectangle is cleared, by drawing a quad with a material that writes nothing else. A target that
// is due its first clear gets it along with the first clear of its colours, which clears them twice.
// After a depth clear with a viewport and no scissor set before, the scissor stays on that rectangle (B0114).
// PS4: R_ClearScreenInternal, the same parameters.
void R_ClearScreenInternal(char *state, unsigned char whichToClear, const float *color, float depth,
	unsigned char stencil, const int *viewport)
{
	void *device = STATE_PTR(state, STATE_DEVICE);
	const unsigned int renderTarget = *(unsigned short *)(state + STATE_RENDER_TARGET);
	GfxRenderTarget *target = (GfxRenderTarget *)gfx_renderTargetState + renderTarget;
	GfxResolutionParts *parts = (GfxResolutionParts *)TargetSurface((char *)gfx_renderTargetState, state, renderTarget);
	int *scissorWanted = (int *)(state + STATE_SCISSOR_WANTED);
	char *scissor = state + STATE_SCISSOR_RECT;
	int oldScissor[4];
	if (whichToClear & CLEAR_COLOR1)
	{
		ComCall<void>(device, CTX_ClearRenderTargetView, parts->colorViews[1], color);
	}
	else if ((whichToClear & CLEAR_COLOR) && viewport)
	{
		int oldViewport[4];
		const int hadScissor = *scissorWanted;
		if (hadScissor)
			memcpy(oldScissor, scissor, sizeof(oldScissor));
		memcpy(oldViewport, state + STATE_VIEWPORT_RECT, sizeof(oldViewport));
		memcpy(state + STATE_CODE_CONSTANTS + CODE_CONSTANT_CLEAR_COLOR * 16, color, 16);
		(*(unsigned short *)(state + STATE_CODE_CONSTANT_VERSIONS + CODE_CONSTANT_CLEAR_COLOR * 2))++;
		*scissorWanted = 1;
		state[STATE_VIEWPORT_CHANGED] = 1;
		memcpy(scissor, viewport, sizeof(oldScissor));
		*(int *)(state + STATE_VIEWPORT_X) = 0;
		memcpy(state + STATE_VIEWPORT_RECT, viewport, sizeof(oldViewport));
		R_DrawQuadMesh(state, unk_1486F0B80, &unk_148704980);
		if (hadScissor)
		{
			memcpy(scissor, oldScissor, sizeof(oldScissor));
			*scissorWanted = 1;
		}
		else
		{
			sub_141DEE430(state);
		}
		memcpy(state + STATE_VIEWPORT_RECT, oldViewport, sizeof(oldViewport));
		*(int *)(state + STATE_VIEWPORT_X) = 0;
		state[STATE_VIEWPORT_CHANGED] = 1;
	}
	else if (whichToClear & CLEAR_COLOR)
	{
		if (target->slices > 1)
		{
			ComCall<void>(device, CTX_ClearRenderTargetView,
				parts->colorViews[*(unsigned int *)(state + STATE_TARGET_SLICE)], color);
		}
		else
		{
			const unsigned int count = target->numColorRenderTargets;
			for (unsigned int i = 0; i < count; i++)
				ComCall<void>(device, CTX_ClearRenderTargetView, parts->colorViews[i], color);
			if (target->needsInitialClear)
			{
				target->needsInitialClear = 0;
				R_ClearScreenInternal(state, CLEAR_COLOR, color, depth, stencil, nullptr);
			}
		}
	}
	if (!(whichToClear & (CLEAR_DEPTH | CLEAR_STENCIL)))
		return;
	void *depthView = parts->depthViews[*(unsigned int *)(state + STATE_TARGET_SLICE)];
	if (!depthView)
		return;
	if (!viewport)
	{
		ComCall<void>(device, CTX_ClearDepthStencilView, depthView,
			(unsigned int)(whichToClear & (CLEAR_DEPTH | CLEAR_STENCIL)), depth, stencil);
		return;
	}
	const int hadScissor = *scissorWanted;
	if (hadScissor)
		memcpy(oldScissor, scissor, sizeof(oldScissor));
	*scissorWanted = 1;
	state[STATE_VIEWPORT_CHANGED] = 1;
	memcpy(scissor, viewport, sizeof(oldScissor));
	R_DrawQuadMesh(state, unk_1486F0B78, &unk_148704980);
	if (hadScissor)
	{
		memcpy(scissor, oldScissor, sizeof(oldScissor));
		*scissorWanted = 1;
		state[STATE_VIEWPORT_CHANGED] = 1;
	}
}

// 141DC7F90  gfx_d3d/r_state.cpp (file unknown)
// Before compute passes that write the same views without depending on each other: tells the driver, through its own
// interface, not to put a wait between them. With 1486BF690 set, two read-write textures are bound for the pixel
// shader too.
void sub_141DC7F90(char *state)
{
	*(int *)(state + STATE_UAV_OVERLAP) = 1;
	if (Dvar_GetBool(unk_1486BF690))
	{
		struct
		{
			const void *resource;
			bool isTexture;
		} bindings[2] = {};
		for (unsigned int i = 0; i < 2; i++)
		{
			bindings[i].resource = &unk_15465FC80[i].view;
			bindings[i].isTexture = true;
		}
		R_SetPixelShaderUAVs(state, 6, 2, (const char *)bindings, unk_1430FACB0);
	}
	if (dx_vendor == 1)
	{
		if (dx_nvapiInitialized)
			NvAPI_D3D11_BeginUAVOverlap(dx_device);
	}
	else if (dx_vendor == 2 && unk_1486F0E68)
	{
		ComCall<void>(unk_1486F0E68, AMD_BeginUAVOverlap);
	}
}

// 141DC8040  gfx_d3d/r_state.cpp (file unknown)
// The end of what 141DC7F90 began. It unbinds the pixel shader's read-write views whether or not any were bound.
void sub_141DC8040(char *state)
{
	*(int *)(state + STATE_UAV_OVERLAP) = 0;
	R_SetPixelShaderUAVs(state, 0, 0, nullptr, nullptr);
	if (dx_vendor == 1)
	{
		if (dx_nvapiInitialized)
			NvAPI_D3D11_EndUAVOverlap(dx_device);
	}
	else if (dx_vendor == 2 && unk_1486F0E68)
	{
		ComCall<void>(unk_1486F0E68, AMD_EndUAVOverlap);
	}
}

// 141DC86D0  gfx_d3d/r_state.cpp (file unknown)
// Releases the two read-write textures 141DC7F90 binds, second first.
void sub_141DC86D0()
{
	for (int i = 1; i >= 0; i--)
	{
		GfxImageWithRWTexture *entry = &unk_15465FC80[i];
		if (entry->image.texture)
		{
			sub_141DD3730(entry->image.texture, MEMORY_TEXTURES);
			ComCall<unsigned long>(entry->image.texture, UNK_Release);
			entry->image.texture = nullptr;
		}
		if (entry->view)
		{
			ComCall<unsigned long>(entry->view, UNK_Release);
			entry->view = nullptr;
		}
	}
	unk_154896E7A = 0;
}
