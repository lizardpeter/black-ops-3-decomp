// gfx_d3d/r_draw_lit.h: drawing the view's surface lists. Names from PS4 gfx_d3d/r_draw_lit.cpp.
#pragma once

#include "gfx_d3d/r_workercmds.h"

void RB_SetSonarCodeImages(char *state, const char *viewInfo);
void R_SetDrawListCodeTextures(char *state, const char *viewInfo, bool transparent, int needResolve, int needDepthResolve);
void R_DrawSurfs(char *state, const GfxDrawSurfListInfo *list);

GfxDrawCallFunction R_DrawGBufferCallback;
GfxDrawCallFunction R_DrawSonarCallback;
GfxDrawCallFunction R_DrawTransCallback;
GfxDrawCallFunction R_DrawViewModelTransCallback;

// R_DrawLitCallback specializations, identified here by the lists that select them.
GfxDrawCallFunction sub_141D90660;  // 7, 8
GfxDrawCallFunction sub_141D90700;  // 9, 10
GfxDrawCallFunction sub_141D90900;  // 12, 13
GfxDrawCallFunction sub_141D907A0;  // 14
GfxDrawCallFunction sub_141D90850;  // 15
