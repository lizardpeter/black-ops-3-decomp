// gfx_d3d/rb_compute_d3d.h (reconstructed): Direct3D's side of rb_compute.h. File name descriptive.
#pragma once

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_device.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/rb_compute.h"
#include "universal/sys_critsect.h"

struct Direct3DCompute
{
	enum { FIXED = 0 };
	static void *Context(char *state) { return *(void **)(state + STATE_DEVICE); }
	static void SetReadWriteView(char *state, unsigned int slot, void *const *view, const unsigned int *initialCount = nullptr)
	{
		void *const none = nullptr;
		ComCall<void>(Context(state), CTX_CSSetUnorderedAccessViews, slot, 1u, view ? view : &none, initialCount);
	}
	static void SetShader(char *state, void *shader)
	{
		ComCall<void>(Context(state), CTX_CSSetShader, shader, (void *const *)nullptr, 0u);
	}
	static void SetSampler(char *state, MaterialShaderType type, unsigned int slot, unsigned short samplerState)
	{
		const D3D11ContextSlot method = type == MTL_COMPUTE_SHADER ? CTX_CSSetSamplers : type == MTL_PIXEL_SHADER ? CTX_PSSetSamplers
			: type == MTL_DOMAIN_SHADER ? CTX_DSSetSamplers : CTX_VSSetSamplers;
		ComCall<void>(Context(state), method, slot, 1u, &dx_samplerStates[samplerState]);
	}
	static void SetBufferView(char *state, unsigned int slot, void *const *view)
	{
		ComCall<void>(Context(state), CTX_CSSetShaderResources, slot, 1u, view);
	}
	// Through the drivers of the two makers that offer it
	static void BeginOverlap(char *)
	{
		if (dx_vendor == 1)
		{
			if (dx_nvapiInitialized)
				NvAPI_D3D11_BeginUAVOverlap(dx_device);
		}
		else if (dx_vendor == 2 && unk_1486F0E68)
			ComCall<void>(unk_1486F0E68, AMD_BeginUAVOverlap);
	}
	static void EndOverlap(char *)
	{
		if (dx_vendor == 1)
		{
			if (dx_nvapiInitialized)
				NvAPI_D3D11_EndUAVOverlap(dx_device);
		}
		else if (dx_vendor == 2 && unk_1486F0E68)
			ComCall<void>(unk_1486F0E68, AMD_EndUAVOverlap);
	}
	static void Dispatch(char *state, unsigned int x, unsigned int y, unsigned int z)
	{
		ComCall<void>(Context(state), CTX_Dispatch, x, y, z);
	}
	static void DispatchIndirect(char *state, void *arguments, unsigned int offset)
	{
		ComCall<void>(Context(state), CTX_DispatchIndirect, arguments, offset);
	}
	static void ClearReadWriteView(void *view, const unsigned int *values)
	{
		ComCall<void>(dx_context, CTX_ClearUnorderedAccessViewUint, view, values);
	}
	static void Unmap(char *state, void *buffer)
	{
		void *context = Context(state);
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, context != dx_context ? SCOPED_CRITSECT_DISABLED : SCOPED_CRITSECT_NORMAL);
		ComCall<void>(context, CTX_Unmap, buffer, 0u);
		ScopedCriticalSection_Destruct(&lock);
	}
	// NVIDIA's cards working together: what one writes is copied to the others when it is done, and only then
	template <typename Do>
	static void WithHandle(void *view, Do run)
	{
		if (dx_gpuCount < 2 || dx_vendor != 1)
			return;
		void *resource = nullptr;
		ComCall<void>(view, VIEW_GetResource, &resource);
		if (!resource)
			return;
		ScopedCriticalSection lock;
		ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
		void *handle;
		NvAPI_D3D_GetObjectHandleForResource(dx_device, resource, &handle);
		run(handle);
		ComCall<unsigned long>(resource, UNK_Release);
		ScopedCriticalSection_Destruct(&lock);
	}
	static void BeginShared(void *view)
	{
		WithHandle(view, [](void *handle) { NvAPI_D3D_BeginResourceRendering(dx_device, handle, 6); });
	}
	static void EndShared(void *view)
	{
		WithHandle(view, [](void *handle) { NvAPI_D3D_EndResourceRendering(dx_device, handle, 0); });
	}
	static void FinishRecording(void *context, void **commandList)
	{
		ComCall<int>(context, CTX_FinishCommandList, 0, commandList);
	}
	static void SetScissor(char *state, const int *rect)
	{
		const int sides[4] = {rect[0], rect[1], rect[0] + rect[2], rect[1] + rect[3]};
		ComCall<void>(Context(state), CTX_RSSetScissorRects, 1u, sides);
	}
};

// The same device for the enhanced build's passes (FIXED in rb_compute.h)
struct Direct3DComputeFixed : Direct3DCompute
{
	enum { FIXED = 1 };
};
