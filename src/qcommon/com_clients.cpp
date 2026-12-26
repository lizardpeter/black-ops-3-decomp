// qcommon/com_clients.cpp. The Store build has two local slots, with four
// client network IDs and a separate server ID.
#include "demo/demo_common.h"
#include "qcommon/com_clients.h"
#include "universal/playerstate.h"
#include "win32/win_input.h"
#include "lui/ui_datamodel.h"

const playerState_s *CG_GetPredictedPlayerState(int localClientNum);
extern unsigned int com_sessionModeState;  // low 4 bits (signed): the session mode
struct SessionModeInfo
{
	int unknown00;  // == 1 enables IN_MouseMove's device-switch notification
	int unknown04[5];
};
extern SessionModeInfo com_sessionModeInfo[];  // one per session mode

// The second half of PS4 Com_LocalClient_LastInput_Set, after lastInput has changed: notifies the lastInput and
// controller-type UI models and, when the switch is to or from the gamepad, updates the vehicle bindings and UI.
void sub_1422081C0(int localClientNum, bool gamepadSwitch);
int sub_141F01050(int localClientNum);
void sub_141720810(int localClientNum, int mode);

static inline int Com_SessionMode_GetMode()
{
	return (int)(com_sessionModeState << 28) >> 28;
}

static constexpr int localClientCount = 2;

// 1422079D0
void Com_InitClientGameStates()
{
	for (int i = 0; i < localClientCount; ++i)
	{
		clientGameStates[i] = {};
		clientGameStates[i].localClientNum = i;
		clientGameStates[i].networkID = i;
	}
}

// 142207C30
int CL_ControllerIndexFromClientNum(int localClientNum)
{
	const ClientGameState &state = clientGameStates[localClientNum];
	return state.localClientNum == localClientNum ? state.controllerIndex : -1;
}

// 142207C50
bool Com_LocalClient_IsPrimary(int localClientNum)
{
	return localClientNum != -1 && primaryLocalClient == localClientNum;
}

// 142208010
bool Com_LocalClients_NoneBeingUsed()
{
	for (int i = 0; i < localClientCount; ++i)
		if (clientGameStates[i].flags & 1)
			return false;
	return true;
}

// 142208050
int Com_LocalClients_GetUsedControllerCount()
{
	int count = 0;
	for (int i = 0; i < localClientCount; ++i)
		count += clientGameStates[i].flags & 1;
	return count;
}

// 1422080C0
int Com_ControllerIndex_GetLocalClientNum(int controllerIndex)
{
	for (int i = 0; i < localClientCount; ++i)
		if (clientGameStates[i].controllerIndex == controllerIndex)
			return clientGameStates[i].localClientNum;
	return -1;
}

// 142208100
int Com_ControllerIndex_GetNetworkID(int controllerIndex)
{
	for (int i = 0; i < localClientCount; ++i)
		if (clientGameStates[i].controllerIndex == controllerIndex)
			return clientGameStates[i].networkID;
	return 5;
}

// 142208140
int Com_ControllerIndexes_GetPrimary()
{
	return CL_ControllerIndexFromClientNum(primaryLocalClient);
}

// 142208170
int Com_NetworkID_GetLocalClientNum(int networkID)
{
	if (networkID == 4)
		return primaryLocalClient;
	for (int i = 0; i < localClientCount; ++i)
		if (clientGameStates[i].networkID == networkID)
			return clientGameStates[i].localClientNum;
	return -1;
}

// 142208480. IN_MouseMove inlines this with LAST_INPUT_MOUSEMOVE, false.
void Com_LocalClient_LastInput_Set(int localClientNum, LastInput_t input, bool force)
{
	ClientGameState &device = clientGameStates[localClientNum];
	if (!force && device.lastInput == input)
		return;

	int now = Sys_Milliseconds();
	if (!force && input != LAST_INPUT_MOUSECLICK && device.lastInputTime + 200 > now)
		return;

	device.lastInputTime = now;
	LastInput_t previous = device.lastInput;
	device.lastInput = input;
	bool gamepadSwitch = force || previous == LAST_INPUT_GAMEPAD || input == LAST_INPUT_GAMEPAD;
	sub_1422081C0(localClientNum, gamepadSwitch);
	if (gamepadSwitch && demo.state != DEMO_STATE_PLAYING)
	{
		int controllerIndex = CL_ControllerIndexFromClientNum(localClientNum);
		int mode = 0;
		if (Com_SessionMode_GetMode() == 2 && sub_141F01050(controllerIndex)
		    && com_sessionModeInfo[Com_SessionMode_GetMode()].unknown00 == 1)
		{
			const playerState_s *ps = CG_GetPredictedPlayerState(localClientNum);
			mode = ps && (ps->pm_flags & 0x20000000000000ull) ? 1 : 2;
		}
		sub_141720810(controllerIndex, mode);
	}
}

extern unsigned short s_controllerModels[];

// 142208600. Both model indices are 16-bit stores. PC starts in keyboard mode.
void Com_LocalClient_LastInput_Init()
{
	for (int i = 0; i < localClientCount; ++i)
	{
		unsigned short root = s_controllerModels[CL_ControllerIndexFromClientNum(i)];
		clientGameStates[i].lastInputModel = UI_Model_GetModelFromPath(root, "LastInput", true, true);
		clientGameStates[i].controllerTypeModel = UI_Model_GetModelFromPath(root, "ControllerType", true, true);
		Com_LocalClient_LastInput_Set(i, LAST_INPUT_KEYBOARD, true);
	}
}
