// qcommon/com_clients.h (reconstructed): per local client game state. ClientGameState, clientGameStates and the
// enums are Treyarch's names (PS4 symbol builds: com_clients.cpp). The PC element is 0x24 bytes: the PS4 fields in
// the PS4 order with lastInputModel before lastInput, and lastInputTime added (the PC keeps the 200 ms input-switch
// delay per client; the PS4 keeps it in a static of Com_LocalClient_LastInput_Set).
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
	unsigned short lastInputModel;  // UIModelIndex
	unsigned short pad16;
	LastInput_t lastInput;
	int lastInputTime;    // PC only: Sys_Milliseconds when lastInput last changed
	unsigned short controllerTypeModel;  // UIModelIndex
	unsigned short pad22;
};
static_assert(sizeof(ClientGameState) == 0x24, "ClientGameState");

extern ClientGameState clientGameStates[];
// 142207C30: the IW engines' name (the PS4 builds have it inline everywhere)
int CL_ControllerIndexFromClientNum(int localClientNum);
extern int primaryLocalClient;  // LocalClientNum_t: the local client keyboard and mouse input belongs to

void Com_InitClientGameStates();
bool Com_LocalClient_IsPrimary(int localClientNum);
bool Com_LocalClients_NoneBeingUsed();
int Com_LocalClients_GetUsedControllerCount();
int Com_ControllerIndex_GetLocalClientNum(int controllerIndex);
int Com_ControllerIndex_GetNetworkID(int controllerIndex);
int Com_ControllerIndexes_GetPrimary();
int Com_NetworkID_GetLocalClientNum(int networkID);
void Com_LocalClient_LastInput_Set(int localClientNum, LastInput_t input, bool force);
void Com_LocalClient_LastInput_Init();
