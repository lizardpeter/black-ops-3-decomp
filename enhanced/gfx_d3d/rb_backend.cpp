// P0021: before the frame's scenes are drawn, the render thread turns the main view by the mouse movement since the
// frame read the mouse (RB_LateLatch, enhanced/gfx_d3d/r_late_latch.cpp; docs/late-latch.md). Otherwise the
// original (src/gfx_d3d/rb_backend.cpp).

#include "gfx_d3d/rb_backend.h"
#include "gfx_d3d/rb_draw3d.h"
#include "r_late_latch.h"

static void RB_DrawScene(char *frontEnd, char *viewInfo)
{
	if (dword_1486BEEA0)
	{
		RB_StandardDrawCommands(gfxCmdBufSourceState, frontEnd, viewInfo);
		return;
	}
	sub_141DF1770(gfxCmdBufSourceState, frontEnd, *(void **)(viewInfo + VIEW_INFO_INPUT));
	RB_SetRenderTarget(gfxCmdBufSourceState, word_1486F0DA4);
}

// 141D46D30
void sub_141D46D30()
{
	char *frontEnd = backEndData;
	if (!*(int *)(frontEnd + FRONTEND_SCENE_COUNT))
		return;
	RB_LateLatch(frontEnd);
	unsigned int last = *(unsigned int *)(frontEnd + FRONTEND_LAST_SCENE);
	char *viewInfo = *(char **)(frontEnd + FRONTEND_SCENES) + (unsigned long long)last * VIEW_INFO_SIZE;
	if (!*(char *)(viewInfo + VIEW_INFO_DRAW_PREVIOUS))
	{
		RB_DrawScene(frontEnd, viewInfo);
		return;
	}
	long long index = (int)last;
	long long first = (int)(last - 1);
	if (index < first)
		return;
	long long offset = index * VIEW_INFO_SIZE;
	for (long long count = index - first + 1; count; count--, offset -= VIEW_INFO_SIZE)
		RB_DrawScene(frontEnd, *(char **)(frontEnd + FRONTEND_SCENES) + offset);
}
