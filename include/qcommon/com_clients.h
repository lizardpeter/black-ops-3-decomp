// qcommon/com_clients.h (reconstructed): per local client game state. ClientGameState, clientGameStates and the
// enums are Treyarch's names (PS4 symbol builds: com_clients.cpp). The PC element is 0x24 bytes: the PS4 fields up
// to networkID at the same offsets, then a field the PS4 lacks before lastInput.
#pragma once

enum LastInput_t
{
	LAST_INPUT_GAMEPAD = 0,
	LAST_INPUT_MOUSEMOVE = 1,
	LAST_INPUT_MOUSECLICK = 2,
	LAST_INPUT_KEYBOARD = 3,
};

struct ClientGameState
{
	int flags;
	int localClientNum;   // LocalClientNum_t; -1 when no local client uses this slot
	int controllerIndex;  // ControllerIndex_t
	int uiContextIndex;   // UIContextIndex_t (CL_MouseEvent reads it)
	int networkID;        // netsrc_t
	int unknown14;        // PC only
	LastInput_t lastInput;
	int lastInputTime;    // PC only: Sys_Milliseconds when lastInput last changed
	int unknown20;
};
static_assert(sizeof(ClientGameState) == 0x24, "ClientGameState");

extern ClientGameState clientGameStates[];
extern int primaryLocalClient;  // LocalClientNum_t: the local client keyboard and mouse input belongs to
