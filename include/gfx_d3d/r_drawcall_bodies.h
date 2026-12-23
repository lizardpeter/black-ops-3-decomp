// gfx_d3d/r_drawcall_bodies.h (reconstructed): the body of 141D45D40. It reaches the device only through R_SetShaderTexture,
// which the exe has inline there, so Direct3D and Vulkan share it as it is. File name descriptive.
#pragma once

#include "gfx_d3d/r_state.h"

namespace drawcall
{
enum : unsigned long long
{
	KEY_RUN = 0xFFFFFFFFFFF80001,    // the parts of GfxDrawCall::key that keep draws together
};

inline const char *MaterialOf(const GfxDrawCall *draw)
{
	return unk_1486C3A80[(draw->key >> 27) & 0xFFFF];
}

inline const char *TechniqueOf(const char *material, unsigned int techniqueType)
{
	const char *techniqueSet = *(const char *const *)(material + MATERIAL_TECHNIQUE_SET);
	return ((const char *const *)(techniqueSet + TECHNIQUE_SET_TECHNIQUES))[techniqueType];
}

// How many draws from `index` on go with that one: what is passed over when it can't be drawn.
inline int RunLength(const GfxDrawCallList *list, unsigned int index)
{
	const unsigned int left = list->count - index;
	const unsigned long long key = list->draws[index]->key & KEY_RUN;
	unsigned int run = 0;
	while (run < left && (list->draws[index + run]->key & KEY_RUN) == key)
		run++;
	return (int)run;
}

// Sets the material's technique; false when it has none of the type.
inline bool SetTechnique(char *state, const char *material, unsigned char type)
{
	if (type == TECHNIQUE_11 && !TechniqueOf(material, TECHNIQUE_11))
		type = TECHNIQUE_LIT;
	const char *technique = TechniqueOf(material, type);
	*(const char **)(state + STATE_MATERIAL) = material;
	if (technique && *(const int *)(state + STATE_UAV_OVERLAP) && (type == TECHNIQUE_UNLIT || type == TECHNIQUE_LIT))
	{
		if (const char *overlap = TechniqueOf(material, TECHNIQUE_LIT_OVERLAP))
		{
			technique = overlap;
			type = TECHNIQUE_LIT_OVERLAP;
		}
	}
	*(const char **)(state + STATE_TECHNIQUE) = technique;
	if (!technique)
		return false;
	*(unsigned char *)(state + STATE_TECHNIQUE_TYPE) = type;
	return true;
}

// Puts a draw's own images where the material's are bound for the pixel shader.
inline void SwapImages(char *state, int first)
{
	const GfxImageSwap *swaps = (const GfxImageSwap *)(*(const char *const *)(state + STATE_BACKEND_DATA) + BACKEND_IMAGE_SWAPS);
	const char **bound = (const char **)(state + STATE_TEXTURES) + MTL_PIXEL_SHADER * STATE_SLOTS_PER_SHADER_TYPE;
	for (int i = first; i != -1; i = swaps[i].next)
		for (unsigned int slot = 0; slot < STATE_SLOTS_PER_SHADER_TYPE; slot++)
			if (bound[slot] == swaps[i].image + IMAGE_TEXTURE)
				R_SetShaderTexture(state, MTL_PIXEL_SHADER, slot, swaps[i].replacement + IMAGE_TEXTURE);
}

inline int Run(char *state, GfxDrawCallList *list, unsigned int index)
{
	const GfxDrawCall *draw = list->draws[index];
	const char *material = MaterialOf(draw);
	const unsigned char asked = list->techniqueType;
	unsigned char type = asked;
	if (asked == TECHNIQUE_NONE && TechniqueOf(material, TECHNIQUE_LIT))
		type = list->techniqueType = TECHNIQUE_LIT;
	if (type == TECHNIQUE_LIT)
		type = *(const unsigned char *)(list->view + VIEW_LIT_TECHNIQUE);
	int drawn;
	if (type == TECHNIQUE_NONE || !SetTechnique(state, material, type))
	{
		drawn = RunLength(list, index);
	}
	else
	{
		sub_141DE9BE0(state, draw->flags & DRAW_CALL_SECOND_STATES, list->decal);
		SwapImages(state, (short)draw->group);
		drawn = sub_141D45910(state, list, index);
	}
	list->techniqueType = asked;
	return drawn;
}
}
