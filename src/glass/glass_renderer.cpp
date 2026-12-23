// The map's breakable glass: its renderer's memory, buffers and settings. Source path and names from the PS4 builds
// (glass/glass_renderer.cpp).

#include "glass/glass_renderer.h"

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_resource_desc.h"
#include "glass/glass_renderer_bodies.h"

struct Direct3DGlass
{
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

// 142669A90  glass/glass_renderer.cpp
// GlassRenderer::GlassRenderer. Takes everything from two pieces of memory made for the map; when the vertices don't fit, there are
// fewer of them.
void *GlassRenderer_Construct(GlassRenderer *self, const Glasses *glasses)
{
	return glass::Construct<Direct3DGlass>(self, glasses);
}
