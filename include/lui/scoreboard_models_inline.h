// The body of sub_14202B490 (src/lui/lui_cod.cpp), shared with the enhanced build's version of it.
#pragma once

#include "lui/lui_cod.h"
#include "lui/ui_datamodel.h"

const char *va(const char *format, ...);

namespace scoreboard_models
{
// UI_Model_CreateModelFromPath and UI_Model_CreatePersistentModelFromPath are the same call in this build.
inline unsigned short Create(unsigned short parent, const char *path)
{
	return UI_Model_GetModelFromPath(parent, path, true, true);
}

inline void SetInt(unsigned short model, int value)
{
	if (!model)
		return;
	UIModelData *data = &s_modelNodePool[model].data;
	if (data->dataType == UI_MODEL_DT_INT && data->integer == value)
		return;
	data->dataType = UI_MODEL_DT_INT;
	data->integer = value;
	UI_Model_NotifySubscriptions(model);
}

// The original compares the whole byte, so a true stored as anything but 1 counts too.
inline void SetBool(unsigned short model, bool value)
{
	if (!model)
		return;
	UIModelData *data = &s_modelNodePool[model].data;
	if (data->dataType == UI_MODEL_DT_BOOL && *(const unsigned char *)&data->boolean == (unsigned char)value)
		return;
	data->dataType = UI_MODEL_DT_BOOL;
	data->boolean = value;
	UI_Model_NotifySubscriptions(model);
}

// Makes the models of the scoreboard's three teams of 18 lines, once.
inline void Init()
{
	if (UI_Model_GetModelFromPath(s_globalModel, "scoreboard", false, false))
		return;
	const unsigned short scoreboard = Create(s_globalModel, "scoreboard");
	for (int team = 0; team < 3; team++)
	{
		scoreboardTeam_s *out = &sharedUiInfo_scoreboardTeam[team];
		const unsigned short teamModel = Create(scoreboard, va("team%d", team + 1));
		out->count = Create(teamModel, "count");
		SetInt(out->count, 0);
		out->numAlive = Create(teamModel, "numAlive");
		SetInt(out->numAlive, 0);
		out->shoutcasterListenInActive = Create(teamModel, "shoutcasterListenInActive");
		SetBool(out->shoutcasterListenInActive, false);
		out->scoreboardFlipped = false;
		for (int i = 0; i < 18; i++)
		{
			scoreboardLine_s *line = &out->line[i];
			const unsigned short model = Create(teamModel, va("%d", i));
			line->model = model;
			line->team = Create(model, "team");
			line->clientNum = Create(model, "clientNum");
			line->clientNumScoreInfoUpdated = Create(model, "clientNumScoreInfoUpdated");
			line->ping = Create(model, "ping");
			line->currentStreak = Create(model, "currentStreak");
			line->heroState = Create(model, "heroState");
			line->heroProgress = Create(model, "heroProgress");
		}
	}
}
}  // namespace scoreboard_models
