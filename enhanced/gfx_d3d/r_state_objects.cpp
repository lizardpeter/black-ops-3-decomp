// gfx_d3d/r_state.cpp state objects, enhanced: the faithful state creators plus limits on their cache arrays and
// checks of the device's Create*State result.
//
// P0062 (B0068, B0069): each of the three arrays holds 64 entries; when full, a new state is returned but not
// stored instead of writing the next array (or past the last one) and the count stays 64. A failed Create*State
// (negative HRESULT or a null object) stores and returns nothing instead of an uninitialised stack pointer.

#include <string.h>

#include "gfx_d3d/com_call.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_state.h"

// ---- state objects ------------------------------------------------------------------------------------------
// Names and order from the PS4 builds' r_state.cpp (R_HW_CreateBlendState, R_HW_CreateDepthStencilState,
// R_HW_CreateRasterizerState, and the three RB_GfxStateMap_*Less comparators). Each keeps every object it has made
// in an array sorted by its comparator, looks there first, and sorts the array again after adding to it.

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
	if (*count >= 64)
		return;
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
		if (found != end)
		{
			// !RB_GfxStateMap_BlendStateLess(*stateMap, *found), inline
			const unsigned int separate = stateMap->flags & 1;
			const unsigned int foundSeparate = found->flags & 1;
			bool less;
			if (separate == foundSeparate)
			{
				const unsigned int count = separate ? 8 : 1;
				less = false;
				for (unsigned int i = 0; i < count; ++i)
				{
					if (stateMap->blend[i] != found->blend[i])
					{
						less = stateMap->blend[i] < found->blend[i];
						break;
					}
				}
			}
			else
			{
				less = separate < foundSeparate;
			}
			if (!less)
				return found->blendState;
		}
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
	void *made = nullptr;
	const int hr = ComCall<int>(dx_device, DEV_CreateBlendState, &desc, &made);
	if (hr < 0 || made == nullptr)
		return nullptr;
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
		if (found != unk_154893510 + unk_1546836BC)
		{
			// !RB_GfxStateMap_DepthStencilStateLess(key, *found), inline
			bool less = false;
			if (key.depth != found->depth)
				less = key.depth < found->depth;
			else if (key.stencilFront != found->stencilFront)
				less = key.stencilFront < found->stencilFront;
			else if (key.stencilBack != found->stencilBack)
				less = key.stencilBack < found->stencilBack;
			if (!less)
				return found->depthStencilState;
		}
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
	void *made = nullptr;
	const int hr = ComCall<int>(dx_device, DEV_CreateDepthStencilState, &desc, &made);
	if (hr < 0 || made == nullptr)
		return nullptr;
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
		if (found != unk_154891910 + unk_1546836B4 && !(key.flags < found->flags))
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
	void *made = nullptr;
	const int hr = ComCall<int>(dx_device, DEV_CreateRasterizerState, &desc, &made);
	if (hr < 0 || made == nullptr)
		return nullptr;
	RememberState(unk_154891910, &unk_1546836B4, &key, &GfxStateMap::rasterizerState, made,
		RB_GfxStateMap_PrimitiveStateLess);
	return made;
}

