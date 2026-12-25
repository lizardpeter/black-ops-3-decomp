// gfx_vk/gfx_context.h: what a render state draws through (its +0x40B8), in place of an ID3D11DeviceContext.
//
// It binds the engine's objects (gfx_object.h) to a GfxDevice. The engine binds an object once and may then change what is
// in it: a dynamic buffer moves to a new copy when its contents are dropped, the shared constant buffers get new contents
// for almost every draw. So the context remembers the objects, holds them while they are bound, and settles what each
// one is at the draw.
#pragma once

#include "gfx_object.h"

enum
{
	GFXCTX_STREAMS = GFXVK_VERTEX_STREAMS,
	GFXCTX_INSTANCE_STREAM = 3,    // the engine's stream 15
	GFXCTX_SHARED_CONSTANTS = 12,  // the engine's constant buffers, whose contents each render state has for itself
};

struct GfxContext : GfxObject
{
	enum { Kind = GFXOBJ_CONTEXT };

	// A frame, for the context that has the frame's command buffer: everything bound stays bound.
	void BeginFrame();
	bool EndFrame(GfxTextureObject *present = nullptr, bool vsync = false);  // presents a texture, as GfxVk_EndFrame
	void Submit();                 // sends what the frame has recorded so far to the GPU
	void ReleaseAll();             // unbinds everything

	void SetTargets(u32 count, GfxTargetObject *const *colors, GfxTargetObject *depth);
	// As OMSetRenderTargets: the pixel shader's read-write views are unbound with the old targets.
	void SetTargetsOnly(u32 count, GfxTargetObject *const *colors, GfxTargetObject *depth);
	void SetView(GfxVkStage stage, u32 slot, GfxViewObject *view);
	void SetReadWriteView(GfxVkStage stage, u32 slot, GfxViewObject *view, u32 initialCount);  // ~0: the counter stays
	void SetSampler(GfxVkStage stage, u32 slot, GfxSamplerObject *sampler);
	void SetConstantBuffer(GfxVkStage stage, u32 slot, GfxBufferObject *buffer);
	// New contents for a shared constant buffer, for what is drawn through this context from now on. The GPU gets them with the
	// first draw that reads something of them that changed, and only as much as its shaders read (P0110).
	bool WriteSharedConstants(u32 index, const void *data, u32 size);
	// Called with each copy for the GPU of a buffer marked `latched`, before the draw is recorded (layer_latch.cpp).
	void (*onLatchedCopy)(GfxContext *context, u32 index, const void *contents, u32 size);
	void SetShader(GfxVkStage stage, GfxShaderObject *shader);
	void SetVertexLayout(GfxVertexLayoutObject *layout);
	void SetStates(GfxBlendObject *blend, GfxDepthStencilObject *depthStencil, GfxRasterizerObject *rasterizer, u8 stencilRef);
	void SetBlend(GfxBlendObject *blend);                                   // these two leave the other states
	void SetDepthStencil(GfxDepthStencilObject *depthStencil, u8 stencilRef);
	void SetVertexBuffer(u32 stream, GfxBufferObject *buffer, u32 offset, u32 stride);
	void SetIndexBuffer(GfxBufferObject *buffer);  // 16-bit indices

	bool DrawIndexed(u32 indexCount, u32 instanceCount, u32 firstIndex, int baseVertex, u32 firstInstance);
	bool DrawIndexedIndirect(GfxBufferObject *arguments, u32 offset);
	bool Dispatch(u32 x, u32 y, u32 z);
	bool DispatchIndirect(GfxBufferObject *arguments, u32 offset);
	// As ClearUnorderedAccessViewUint: the values as they are, for a view of integers. For others only nothing can be cleared to
	// (0 is 0 in every format), and with a buffer's view of no format the first value goes everywhere.
	bool ClearReadWriteView(GfxViewObject *view, const u32 *values);

	GfxDevice device;
	GfxTargetObject *targets[GFXVK_MAX_COLOR_TARGETS], *depthTarget;
	GfxViewObject *views[GFXVK_STAGES][GFXVK_RESOURCE_SLOTS];
	GfxViewObject *readWriteViews[GFXVK_STAGES][GFXVK_UNORDERED_SLOTS];
	GfxBufferObject *constants[GFXVK_STAGES][GFXVK_CONSTANT_SLOTS];
	GfxBufferObject *streams[GFXCTX_STREAMS];
	u32 streamOffsets[GFXCTX_STREAMS], streamStrides[GFXCTX_STREAMS];
	GfxBufferObject *indexBuffer;
	u64 bufferViews[GFXVK_STAGES];     // a bit per slot of `views` that is a buffer's
	u8 readWriteBufferViews[GFXVK_STAGES];
	struct
	{
		u8 *contents;                  // in the computer's memory
		u32 contentSize;
		u32 changedFrom;               // the first byte that isn't as in the copy
		GfxVkUpload at;                // this frame's copy for the GPU,
		u32 size;                      // as far as it goes
		u64 frame;                     // the frame it was written in
		bool latched, copyLatched;     // drawn with the view the late latch turns; the copy is one for that
		u16 slots[GFXVK_STAGES];       // where it is bound
	} shared[GFXCTX_SHARED_CONSTANTS];

	u32 constantCopies, constantBytes;  // of the shared ones, this frame

	bool PrepareShared(u32 firstStage, u32 stageCount);  // part of each draw and dispatch

private:
	bool PrepareBuffers(u32 firstStage, u32 stageCount);
	bool PrepareDraw();
	void BindConstants(GfxVkStage stage, u32 slot);
	bool begun;
};

GfxContext *GfxContext_Create();
