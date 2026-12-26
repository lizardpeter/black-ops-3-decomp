// gfx_d3d/r_workercmds.h (reconstructed): what the workers record. Names from the PS4 builds, their numbers this build's.
#pragma once

#include <stddef.h>
#include "gfx_d3d/r_state.h"

struct GfxWorkerContext             // PS4: GfxCmdBuf
{
	void *context;                  // ID3D11DeviceContext
	void **commandList;             // +0x08 where what it recorded is left, until it is run (GfxWorkerJob)
	bool immediate;                 // +0x10 it draws at once, with the game's own context
};
struct GfxWorkerData
{
	int cmdBufValid[84];
	GfxWorkerContext cmdBuf[84];    // +0x150
	unsigned long long cmdBufBatchGroup[84];  // +0x930 what records them: how much of it isn't done
};
static_assert(sizeof(GfxWorkerData) == 0xBD0, "GfxWorkerData");
struct DrawDepthWorkerCmd
{
	void *data;
	GfxWorkerData *workerData;      // +0x08
	char *viewInfo;                 // +0x10
	unsigned char cmdBufType;       // +0x18 CMDBUF_*
};
// The worker list passed to R_DrawSurfs is the same one sub_141D45D40 walks.
typedef GfxDrawCallList GfxDrawSurfListInfo;
static_assert(sizeof(GfxDrawSurfListInfo) == 0x28, "GfxDrawSurfListInfo");
struct DrawLitWorkerCmd
{
	void *data;
	GfxWorkerData *workerData;      // +0x08
	char *viewInfo;                 // +0x10
	void *unknown18;
	unsigned char partitionIndex;   // +0x20
	unsigned char partitionCount;   // +0x21
	unsigned char cmdBufType;       // +0x22
	int drawListType;               // +0x24
};
static_assert(offsetof(DrawLitWorkerCmd, drawListType) == 0x24, "DrawLitWorkerCmd");

enum
{
	CMDBUF_SUN_SHADOW = 0x18,           // 3
	CMDBUF_SPOT_SHADOW = 0x1B,          // 24
	CMDBUF_SPOT_SHADOW_CACHED = 0x33,   // 24
	CMDBUF_VIEWMODEL_SHADOW = 0x4B,
	CMDBUF_DEPTH_PREPASS = 0x4C,        // then three more
	CMDBUF_FX_SHADOW = 0x51,            // 3
	DRAWLIST_GBUFFER_LAST = 5,
	DRAWLIST_OIT = 6,
	DRAWLIST_SONAR = 0xB,
	DRAWLIST_TRANS = 0x10,              // 2
	DRAWLIST_EMISSIVE_FX = 0x12,        // 4
	DRAWLIST_VIEWMODEL_TRANS = 0x16,
};

void R_DrawDepthCmd(const DrawDepthWorkerCmd *cmd);  // 141D4A2E0
void R_DrawLitCmd(const DrawLitWorkerCmd *cmd);      // 141D903F0

typedef void GfxDrawCallFunction(const int *userData, char *state, const char *viewInfo, void *drawList);
void R_DrawCall(GfxDrawCallFunction *draw, const int *userData, char *state, const char *viewInfo, void *drawList, const char *viewParms);
void R_DepthPrepassCallback(const int *which, char *state, const char *viewInfo, void *drawList);
void sub_141DF18A0(char *state, int one, int viewmodel, int cameraMode);
void R_DrawSunShadowMap(char *viewInfo, unsigned int index, char *state);
void R_DrawSpotShadowMap(char *viewInfo, unsigned int index, char *state);
void R_DrawSpotShadowMap_Cached(char *viewInfo, unsigned int index, char *state);
void R_DrawFxShadowMap(char *viewInfo, unsigned int index, char *state);
void R_DrawViewmodelShadowMaps(char *viewInfo, char *state);
void R_DrawGBuffer(const char *viewInfo, const char *drawList, char *state, int list);
void R_DrawOIT(const char *viewInfo, const char *drawList, char *state, int list);
void R_DrawSonar(const char *viewInfo, const char *drawList, char *state, int list);
void R_DrawTrans(const char *viewInfo, const char *drawList, char *state, int list);

int r_draw_litCallback(char *batch);
int r_draw_depthCallback(char *batch);
int fx_updateCallback(char *batch);
int fx_update_remainingCallback(char *batch);
int fx_update_portalledCallback(char *batch);
int fx_post_updateCallback(char *batch);
int fx_set_shadow_cameraCallback(char *batch);
int fx_update_shadowingCallback(char *batch);
int fx_update_nonspriteCallback(char *batch);
int fx_drawCallback(char *batch);
int fx_draw_shadowingCallback(char *batch);
int fx_draw_nonspriteCallback(char *batch);
int dobj_boundCallback(char *batch);
int fx_marks_drawCallback(char *batch);
int fx_spawnCallback(char *batch);
int r_add_bspCallback(char *batch);
int r_add_bsp_sunCallback(char *batch);
int r_request_scenemodel_lodsCallback(char *batch);
