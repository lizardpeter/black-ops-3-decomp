// gfx_d3d/r_ui3d.h: the UI3D atlas. Names from PS4 gfx_d3d/r_ui3d.cpp.
#pragma once

#include <stddef.h>
#include "gfx_d3d/r_binpacker.h"
#include "ui/ui_main.h"

struct Ui3dTextureWindow
{
	int x, y, width, height;
	ScreenPlacement scrPlace;
	int unknown8C;
	float normX, normY, normW, normH;
	int texelWidth, texelHeight;
	int unknownA8[2];
	bool packed;
};
static_assert(sizeof(Ui3dTextureWindow) == 0xB4 && offsetof(Ui3dTextureWindow, packed) == 0xB0, "Ui3dTextureWindow");

extern Ui3dTextureWindow g_ui3d_windows[126];
extern OnlineBinPacker unk_143141910;
void R_UI3D_SetupTextureWindow(int windowIndex, int texelWidth, int texelHeight);
void R_UI3D_PackWindow(int windowIndex);
