// glass/glass_renderer_d3d.h (reconstructed): Direct3D's side of glass_renderer_bodies.h. File name descriptive.
#pragma once

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_resource_desc.h"
#include "glass/glass_renderer_bodies.h"

struct Direct3DGlass
{
	enum { FIXED = 0 };
	static void CreateStructuredView(void *buffer, unsigned int count, void **view)
	{
		D3D11_SHADER_RESOURCE_VIEW_DESC desc;
		desc.Format = DXGI_FORMAT_UNKNOWN;
		desc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
		desc.Buffer.FirstElement = 0;
		desc.Buffer.NumElements = count;
		desc.Buffer.Flags = 0;
		desc.Buffer.unused = 0;
		ComCall<int>(dx_device, DEV_CreateShaderResourceView, buffer, &desc, view);
	}
};
