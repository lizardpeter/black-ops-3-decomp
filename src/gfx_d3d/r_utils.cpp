// Renderer utilities. Names and source path from the PS4 builds' gfx_d3d/r_utils.cpp.

#include <ctype.h>
#include <string.h>

#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/rb_draw3d.h"
#include "universal/dvar.h"
#include "win32/win_input.h"

void sub_142398800(const char *text, unsigned char *rgba);

// 141E0AA80
// This build starts from zero. It sets bit 5 even after calling tolower, including for punctuation.
unsigned int R_HashStringToLower(const char *string)
{
	unsigned int hash = 0;
	for (; *string; ++string)
		hash = hash * 33 ^ ((char)tolower(*string) | 0x20);
	return hash;
}

// 141E0AAD0
// Alternate between the two clear colours every 512 milliseconds, using the active session's dvar.
bool R_GetClearColor(float *color)
{
	const dvar_t *dvar = OfSessionMode((Sys_Milliseconds() & 0x200) ? r_clearColor2 : r_clearColor);
	unsigned char rgba[4];
	if (dvar->type == DVAR_TYPE_COLOR)
		memcpy(rgba, dvar->current.color, sizeof(rgba));
	else
		sub_142398800(dvar->current.string, rgba);
	for (int i = 0; i < 4; ++i)
		color[i] = (float)rgba[i] * (1.0f / 255.0f);
	return true;
}
