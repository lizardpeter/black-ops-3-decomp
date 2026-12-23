// gfx_d3d/r_workercmds_bodies.h (reconstructed): the bodies of what r_workercmds.h names, over a device (rb_compute.h). File name
// descriptive.
#pragma once

#include "gfx_d3d/r_cmdbuf.h"
#include "gfx_d3d/r_startup_bodies.h"
#include "gfx_d3d/r_workercmds.h"
#include "gfx_d3d/rb_backend_bodies.h"
#include "gfx_d3d/rb_compute.h"
#include "gfx_d3d/rb_draw3d.h"

namespace workers
{
// A worker's render state, for as long as it records
template <typename Device>
struct Recording
{
	alignas(16) char state[STATE_SIZE];
	GfxWorkerContext *cmdBuf;

	Recording(GfxWorkerContext *cmdBuf_, char *viewInfo) : cmdBuf(cmdBuf_)
	{
		if (cmdBuf->immediate)
			cmdBuf->context = dx_context;
		sub_141DF13F0(state, viewInfo, &cmdBuf->context);
	}
	~Recording()
	{
		if (state[STATE_IS_WORKER])
		{
			sub_141DEE880(state);
			sub_141DEE310(state);
		}
		if (!cmdBuf->immediate)
			Device::FinishRecording(cmdBuf->context, cmdBuf->commandList);
	}
};

template <typename Device>
inline void DrawDepth(const DrawDepthWorkerCmd *cmd)
{
	const unsigned int type = cmd->cmdBufType;
	char *viewInfo = cmd->viewInfo;
	Recording<Device> recording(&cmd->workerData->cmdBuf[type], viewInfo);
	char *state = recording.state;
	if (type - CMDBUF_SPOT_SHADOW < 24)
		R_DrawSpotShadowMap(viewInfo, type - CMDBUF_SPOT_SHADOW, state);
	else if (type - CMDBUF_SPOT_SHADOW_CACHED < 24)
		R_DrawSpotShadowMap_Cached(viewInfo, type - CMDBUF_SPOT_SHADOW_CACHED, state);
	else if (type - CMDBUF_SUN_SHADOW < 3)
		R_DrawSunShadowMap(viewInfo, type - CMDBUF_SUN_SHADOW, state);
	else if (type - CMDBUF_FX_SHADOW < 3)
		R_DrawFxShadowMap(viewInfo, type - CMDBUF_FX_SHADOW, state);
	else if (type == CMDBUF_VIEWMODEL_SHADOW)
		R_DrawViewmodelShadowMaps(viewInfo, state);
	else if (type - CMDBUF_DEPTH_PREPASS < 4)
	{
		static const int prepasses[4] = {2, 3, 0, 1};  // the last two the view model's
		const int prepass = prepasses[type - CMDBUF_DEPTH_PREPASS], viewmodel = prepass < 2;
		sub_141DF18A0(state, 1, viewmodel, viewmodel);
		const int *rect = (const int *)(viewInfo + 0x290);
		backend::SetViewport(state, rect[0], rect[1], rect[2], rect[3]);
		R_DrawCall(R_DepthPrepassCallback, &prepass, state, viewInfo, nullptr, viewInfo);
	}
}

template <typename Device>
inline void DrawLit(const DrawLitWorkerCmd *cmd)
{
	const int type = cmd->drawListType;
	GfxWorkerContext *cmdBuf = &cmd->workerData->cmdBuf[cmd->cmdBufType];
	char *viewInfo = cmd->viewInfo;
	if (cmdBuf->immediate)
		cmdBuf->context = dx_context;
	const GfxDrawSurfListInfo *whole = *(const GfxDrawSurfListInfo *const *)(viewInfo + 0x1428) + type;
	GfxDrawSurfListInfo part;
	const unsigned int parts = cmd->partitionCount;
	if (parts > 1)  // several workers share the list; the last takes what is left over
	{
		part = *whole;
		const unsigned int count = part.drawSurfCount / parts, first = count * cmd->partitionIndex;
		part.drawSurfs += first;
		part.drawSurfCount = cmd->partitionIndex == parts - 1 ? part.drawSurfCount - first : count;
		whole = &part;
	}
	const char *list = (const char *)whole;
	Recording<Device> recording(cmdBuf, viewInfo);
	char *state = recording.state;
	switch (type)
	{
	case 0: case 1: case 2: case 3: case 4: case DRAWLIST_GBUFFER_LAST:
		R_DrawGBuffer(viewInfo, list, state, type);
		break;
	case DRAWLIST_OIT:
		R_DrawOIT(viewInfo, list, state, type);
		break;
	case 7: case 8: case 9: case 10: case 0xC: case 0xD: case 0xE: case 0xF:
		R_DrawLit(viewInfo, list, state, type);
		break;
	case DRAWLIST_SONAR:
		R_DrawSonar(viewInfo, list, state, type);
		break;
	case DRAWLIST_TRANS: case DRAWLIST_TRANS + 1:
		R_DrawTrans(viewInfo, list, state, type);
		break;
	case DRAWLIST_EMISSIVE_FX: case 0x13: case 0x14: case 0x15:
		R_DrawEmissiveFX(viewInfo, list, state, type);
		break;
	case DRAWLIST_VIEWMODEL_TRANS:
		R_DrawViewModelTrans(viewInfo, list, state, type);
		break;
	}
}
}
