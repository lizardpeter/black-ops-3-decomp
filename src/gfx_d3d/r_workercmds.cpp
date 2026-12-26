// What the worker threads draw: shadow maps, the depth prepass and the scene's draw lists, each into a context of its own that
// the render thread runs later. Names from the PS4 builds, where these two are in rb_depthprepass.cpp and r_draw_lit.cpp. The
// bodies are in r_workercmds_bodies.h.

#include "gfx_d3d/r_workercmds_bodies.h"

#include "gfx_d3d/rb_compute_d3d.h"

#define T7_SOURCE "gfx_d3d/r_workercmds.cpp"
#include <t7_static.h>

// 141D4A2E0  gfx_d3d/r_workercmds.cpp
// Records one shadow map, or one part of the depth prepass.
void R_DrawDepthCmd(const DrawDepthWorkerCmd *cmd)
{
	workers::DrawDepth<Direct3DCompute>(cmd);
}

// 141D903F0  gfx_d3d/r_workercmds.cpp
// Records one of a view's draw lists, or one worker's share of it.
void R_DrawLitCmd(const DrawLitWorkerCmd *cmd)
{
	workers::DrawLit<Direct3DCompute>(cmd);
}

#include "gfx_d3d/r_worker_batch.h"
#include "universal/dvar.h"

extern const dvar_t *unk_147D47998;
void FX_Update(char *system, int first, int last, int flags);
void R_ProcessCmd_FxPostUpdate(char *cmd);
void R_SetFxShadowCamera(char *cmd);

// Jobs beyond the current sequence must wait. A missing external input still advances the counter.
static char *DrawCommand(char *batch)
{
	char *params = *(char **)(batch + 0x18);
	unsigned int *next = *(unsigned int **)(params + 0x18);
	if (*(unsigned int *)(batch + 0x20) > *next)
		return nullptr;
	__atomic_fetch_add(next, 1u, __ATOMIC_SEQ_CST);
	return worker_batch::Command(batch);
}

// 141E17220
int r_draw_litCallback(char *batch)
{
	const DrawLitWorkerCmd *cmd = (const DrawLitWorkerCmd *)DrawCommand(batch);
	if (!cmd)
		return 1;
	R_DrawLitCmd(cmd);
	worker_batch::Finish(batch);
	return 0;
}

// 141E17290
int r_draw_depthCallback(char *batch)
{
	const DrawDepthWorkerCmd *cmd = (const DrawDepthWorkerCmd *)DrawCommand(batch);
	if (!cmd)
		return 1;
	R_DrawDepthCmd(cmd);
	worker_batch::Finish(batch);
	return 0;
}

static int UpdateEffects(char *batch, int flags)
{
	char *cmd = worker_batch::Command(batch);
	if (Dvar_GetBool(unk_147D47998))
	{
		char *system = *(char **)cmd;
		const int *range = (const int *)(cmd + 12);
		if (!range[0] && !range[1])
			range = *(const int **)(system + 0xB60) + 6;
		FX_Update(system, range[0], range[1], flags);
	}
	worker_batch::Finish(batch);
	return 0;
}

// 141E17300
int fx_updateCallback(char *batch)
{
	return UpdateEffects(batch, 1);
}

// 141E17390
int fx_update_remainingCallback(char *batch)
{
	return UpdateEffects(batch, 2);
}

// 141E17420
int fx_update_portalledCallback(char *batch)
{
	return UpdateEffects(batch, 8);
}

// 141E174B0
int fx_post_updateCallback(char *batch)
{
	R_ProcessCmd_FxPostUpdate(worker_batch::Command(batch));
	worker_batch::Finish(batch);
	return 0;
}

// 141E17500
int fx_set_shadow_cameraCallback(char *batch)
{
	R_SetFxShadowCamera(worker_batch::Command(batch));
	worker_batch::Finish(batch);
	return 0;
}

// 141E17550
int fx_update_shadowingCallback(char *batch)
{
	return UpdateEffects(batch, 16);
}

// 141E177D0
int fx_update_nonspriteCallback(char *batch)
{
	return UpdateEffects(batch, 4);
}
