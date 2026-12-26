// qcommon/com_clients.cpp. The Store build has two local slots, with four
// client network IDs and a separate server ID.
#include "qcommon/com_clients.h"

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
