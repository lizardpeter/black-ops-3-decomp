// lobby/msg/lobby_msg.cpp (with lobby/join/lobby_join_source.cpp's LobbyJoinSource_IMInfoResponse inlined, as in
// the Store build): lobby messages that arrive as instant messages ('1' 'h', from dwInstantDispatchMessage).
#include "lobby/lobby_msg.h"

#include <string.h>

// 141FF8870  lobby/msg/lobby_msg.cpp:134
// An info request (type 0) is answered with this machine's lobbies. An info response (type 1) completes the
// outstanding probe when one is active and the response's nonce is the probe's: the last valid lobby in it becomes
// the probe's result and is handed to the join code. The sender is only logged.
bool LobbyMsg_HandleIM(int controller, XUID senderXuid, unsigned char *buff, int len)
{
	if (msgInit == 0)
		MSG_Init();
	LobbyMsg lobbyMsg;
	lobbyMsg.msg.overflowed = 0;
	lobbyMsg.msg.readOnly = 0;
	lobbyMsg.msg.data = buff;
	lobbyMsg.msg.splitData = nullptr;
	lobbyMsg.msg.maxsize = len;
	lobbyMsg.msg.cursize = len;
	lobbyMsg.msg.splitSize = 0;
	lobbyMsg.msg.readcount = 0;
	lobbyMsg.msg.bit = 0;
	lobbyMsg.msg.lastEntityRef = 0;
	lobbyMsg.msg.flush = 0;
	lobbyMsg.msg.targetLocalNetID = 0;
	if (!LobbyMsgRW_PrepReadMsg(&lobbyMsg))
		return false;
	LobbyDebug_MsgRecv(controller, va("%Ix", senderXuid), lobbyMsg.msgType, "IM");

	if (lobbyMsg.msgType == MESSAGE_TYPE_INFO_REQUEST) {
		unsigned int nonce = 0;
		if (!LobbyMsgRW_PackageUInt(&lobbyMsg, "nonce", &nonce))
			return false;
		sub_141FE0A80(controller, senderXuid, nonce);
		return true;
	}
	if (lobbyMsg.msgType != MESSAGE_TYPE_INFO_RESPONSE)
		return true;

	// LobbyJoinSource_IMInfoResponse
	Msg_InfoResponse infoResp;
	for (int i = 0; i < 2; ++i)
		sub_141FD3AA0(&infoResp.lobby[i]);
	memset(&infoResp, 0, sizeof(infoResp));
	if (!infoResp.Package(&lobbyMsg) || !s_infoProbe.active || infoResp.nonce != s_infoProbe.nonce)
		return true;

	int lobbyIndex = 1;
	for (; lobbyIndex >= 0; --lobbyIndex)
		if (infoResp.lobby[lobbyIndex].bytes[IRL_IS_VALID])
			break;
	if (lobbyIndex < 0) {
		LobbyJoin_JoinFailure(s_infoProbe.actionId, JOIN_RESULT_PROBE_NO_LOBBY);
		s_infoProbe.active = false;
		return true;
	}
	const unsigned char *lobby = infoResp.lobby[lobbyIndex].bytes;
	if (!lobby[IRL_IS_VALID]) {
		LobbyJoin_JoinFailure(s_infoProbe.actionId, JOIN_RESULT_PROBE_INVALID_LOBBY);
		s_infoProbe.active = false;
		return true;
	}
	unsigned char *result = s_infoProbe.result;
	memcpy(result + IPR_SEC_ID, lobby + IRL_SEC_ID, 8);
	memcpy(result + IPR_ADDR_BUFF + 0x20, lobby + IRL_ADDR_BUFF + 0x20, 4);
	result[IPR_ADDR_BUFF + 0x24] = lobby[IRL_ADDR_BUFF + 0x24];
	memcpy(result + IPR_PROBED_XUID, &s_infoProbe.probedXuid, 8);
	memcpy(result + IPR_HOST_XUID, lobby + IRL_HOST_XUID, 8);
	memcpy(result + IPR_SEC_KEY, lobby + IRL_SEC_KEY, 16);
	memcpy(result + IPR_ADDR_BUFF, lobby + IRL_ADDR_BUFF, 16);
	memcpy(result + IPR_ADDR_BUFF + 0x10, lobby + IRL_ADDR_BUFF + 0x10, 16);
	// I_strncpyz(result.hostName, lobby.hostName, 32)
	char *hostName = (char *)result + IPR_HOST_NAME;
	const char *src = (const char *)lobby + IRL_HOST_NAME;
	int n = 0;
	for (; n < 32; ++n) {
		hostName[n] = src[n];
		if (src[n] == '\0')
			break;
	}
	if (n == 32)
		hostName[31] = '\0';
	memcpy(result + IPR_DEST_LOBBY_PARAMS, lobby + IRL_LOBBY_PARAMS, 8);
	memcpy(result + IPR_DEST_UI_SCREEN, &infoResp.uiScreen, 4);
	memcpy(result + IPR_DEST_LOBBY, &lobbyIndex, 4);
	unsigned int natType = infoResp.natType;
	memcpy(result + IPR_NAT_TYPE, &natType, 4);
	result[IPR_IS_VALID] = 1;
	LobbyJoinSource_IMInfoResponse(s_infoProbe.actionId, &s_infoProbe, infoResp.lobby);
	return true;
}
