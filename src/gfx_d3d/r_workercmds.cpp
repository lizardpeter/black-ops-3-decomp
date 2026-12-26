// What the worker threads draw: shadow maps, the depth prepass and the scene's draw lists, each into a context of its own that
// the render thread runs later. Names from the PS4 builds, where these two are in rb_depthprepass.cpp and r_draw_lit.cpp. The
// bodies are in r_workercmds_bodies.h.

#include "gfx_d3d/r_workercmds_bodies.h"

#include "gfx_d3d/rb_compute_d3d.h"
#include "gfx_d3d/r_worker_batch.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/rb_postfx.h"
#include "universal/dvar.h"
#include "universal/sys_thread.h"
#include "xanim/xmodel.h"
#include <math.h>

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

extern unsigned long long unk_159804838;
extern const dvar_t *unk_147D47928;
extern const dvar_t *unk_147D47940;
extern char *unk_14946D4E0;
extern int unk_147C8D6FC;
extern char *g_fx_systemPool;
void FX_GenerateVerts(char *cmd);
// The Store callee overwrites the third argument register before reading it.
void FX_DrawSpriteElems(char *system, int index, const void *handlers, unsigned char flag, unsigned short flags,
                        int a, int b, int c, int d);
bool sub_1425DBFC0(int client, int owner);
void sub_1425C8F20(char *flame);
void sub_1415D0D90(char *cmd);
void R_UpdateSceneEntBounds(char *entity, int flags);
int sub_141E179D0(char *batch, char *cmd);
void FX_ProcessCmd_SpawnEffect(char *cmd);

static bool DeferEffectDraw()
{
	if (!t_currentThreadId)
		t_currentThreadId = GetCurrentThreadId();
	return t_currentThreadId == unk_159804838;
}

// 141E175E0
int fx_drawCallback(char *batch)
{
	char *cmd = worker_batch::Command(batch);
	if (Sys_IsMainThread() || DeferEffectDraw())
		return 1;
	FX_GenerateVerts(cmd);
	worker_batch::Finish(batch);
	return 0;
}

// 141E176C0
int fx_draw_shadowingCallback(char *batch)
{
	char *cmd = worker_batch::Command(batch);
	if (DeferEffectDraw())
		return 1;
	char *system = *(char **)cmd;
	if (*(int *)(system + 0x8FC) >= 0 && Dvar_GetBool(unk_147D47998) && Dvar_GetBool(unk_147D47928))
	{
		const int *args = (const int *)(cmd + 0x58);
		FX_DrawSpriteElems(*(char **)cmd, *(int *)(cmd + 0x4C), nullptr, (unsigned char)cmd[0x54],
		                   *(unsigned short *)(cmd + 0x56), args[0], args[1], args[2], args[3]);
	}
	worker_batch::Finish(batch);
	return 0;
}

// 141E17860
int fx_draw_nonspriteCallback(char *batch)
{
	char *cmd = worker_batch::Command(batch);
	char *flame = unk_14946D4E0;
	if (flame && sub_1425DBFC0(*(int *)(cmd + 0x14), *(int *)(flame + 0x98)))
	{
		for (; flame; flame = *(char **)(flame + 0x50))
		{
			const char *settings = *(const char **)(flame + 0x80);
			if (*(const float *)(settings + 0xBC) > 0.1f)
				sub_1425C8F20(flame);
		}
	}
	sub_1415D0D90(cmd);
	worker_batch::Finish(batch);
	return 0;
}

// 141E17920
int dobj_boundCallback(char *batch)
{
	char *cmd = worker_batch::Command(batch);
	R_UpdateSceneEntBounds(*(char **)cmd, 0);
	worker_batch::Finish(batch);
	return 0;
}

// 141E17970
int fx_marks_drawCallback(char *batch)
{
	int status = sub_141E179D0(batch, worker_batch::Command(batch));
	if (!status)
		worker_batch::Finish(batch);
	return status;
}

// 141E17D20
int fx_spawnCallback(char *batch)
{
	char *cmd = worker_batch::Command(batch);
	const int client = (unsigned char)cmd[0x73];
	const char *system = client < unk_147C8D6FC ? g_fx_systemPool + client * 0x2D90 : nullptr;
	if (*(const int *)(system + 0xB24) &&
	    (*(int *)(cmd + 0x30) != 0x7FF || *(unsigned short *)(cmd + 0x38) != 0x1FF || *(int *)(cmd + 0x6C) != 0x3FF))
		return 1;
	if (Dvar_GetBool(unk_147D47940) && *(int *)(*(char **)(batch + 8) + 0x14) > 1)
		return 1;
	FX_ProcessCmd_SpawnEffect(cmd);
	worker_batch::Finish(batch);
	return 0;
}

extern unsigned long long unk_143141BA0;
extern int unk_14B148154[];
extern const GfxDrawCall **unk_14B148428[];
void R_AddAllBspDrawSurfacesCamera(char *view, int partition, unsigned char flag);
void sub_141D8D9B0(const GfxDrawCall **begin, const GfxDrawCall **end);

static void SortBspList(int index)
{
	const GfxDrawCall **begin = unk_14B148428[index];
	sub_141D8D9B0(begin, begin + unk_14B148154[index]);
}

// 141E16D30
int r_add_bspCallback(char *batch)
{
	char *cmd = worker_batch::Command(batch);
	if (unk_143141BA0)
		return 1;
	char *view = *(char **)cmd;
	const int *partition = (const int *)(cmd + 0x10);
	R_AddAllBspDrawSurfacesCamera(view, *partition, (unsigned char)view[0xB2674]);
	if (*partition == 0)
	{
		if (Dvar_GetBool(r_sortDrawSurfsBsp))
			SortBspList(0);
		SortBspList(7);
		SortBspList(26);
	}
	else if (*partition == 1)
	{
		SortBspList(28);
		SortBspList(10);
		SortBspList(12);
	}
	worker_batch::Finish(batch);
	return 0;
}

struct BspShadowList
{
	const GfxDrawCall **current;
	const GfxDrawCall **end;
};

struct BspShadowArgs
{
	BspShadowList *list;
	unsigned int *partition;
	int *client;
};

void sub_141D709F0(BspShadowArgs *args, int first, int count);

// 141E16E50
int r_add_bsp_sunCallback(char *batch)
{
	char *view = *(char **)worker_batch::Command(batch);
	int client = *(int *)(view + 0x398);
	for (unsigned int part = 0; part < 3; ++part)
	{
		const int *ranges = (const int *)(unk_1486EFDA0 + 0x304);
		const GfxDrawCall **begin = unk_14B148428[47 + part];
		BspShadowList list = {begin, begin + 8192};
		BspShadowArgs args = {&list, &part, &client};
		for (int i = 0; i < 6; i += 2)
			sub_141D709F0(&args, ranges[i], ranges[i + 1]);
		unk_14B148154[47 + part] = (int)(list.current - unk_14B148428[47 + part]);
	}
	if (Dvar_GetBool(r_sortDrawSurfsBsp))
		for (int i = 47; i < 50; ++i)
			SortBspList(i);
	worker_batch::Finish(batch);
	return 0;
}

extern GfxLodParms unk_14A333EE0[];
extern char unk_14B19C200[];
void R_RequestAllSceneModelLods(int client, const char *view, unsigned int first, unsigned int count);

// 141E17000
int r_request_scenemodel_lodsCallback(char *batch)
{
	const char *cmd = worker_batch::Command(batch);
	const char *view = *(const char *const *)cmd;
	const int client = *(const int *)(view + 0x398);
	const unsigned int first = *(const unsigned int *)(cmd + 0x1C);
	const unsigned int count = *(const unsigned int *)(cmd + 0x20);
	if (!cmd[8])
	{
		R_RequestAllSceneModelLods(client, view, first, count);
	}
	else if (first < first + count)
	{
		const float *point = (const float *)(cmd + 12);
		const float x = point[0], y = point[1], z = point[2];
		const GfxLodParms *parms = &unk_14A333EE0[client];
		const char *entry = unk_14B19C200 + (size_t)first * 0xA0;
		for (unsigned int i = 0; i < count; ++i, entry += 0xA0)
		{
			const float *origin = (const float *)entry;
			const float dx = x - origin[0], dy = y - origin[1], dz = z - origin[2];
			const float distance = sqrtf((dy * dy + dx * dx) + dz * dz);
			if (*(const int *)(entry + 0x5C))
				continue;
			const char *obj = *(const char *const *)(entry + 0x70);
			const int models = (unsigned char)obj[0x122];
			for (int j = 0; j < models; ++j)
			{
				obj = *(const char *const *)(entry + 0x70);
				if (j >= (unsigned char)obj[0x122])
					continue;
				const XModel *model = (*(const XModel *const *const *)(obj + 0x18))[j];
				if (model)
				{
					const float radius = *(const float *)((const char *)model + 0xF0);
					XModelGetLodForDist(parms, model, origin[3] * radius, distance, origin[3], 2);
				}
			}
		}
	}
	worker_batch::Finish(batch);
	return 0;
}
