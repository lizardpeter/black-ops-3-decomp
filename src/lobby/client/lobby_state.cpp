// lobby/client/lobby_state.cpp (reconstructed): the lobby-state message a host sends its clients. Names and offsets
// are the Store build's own (include/lobby/lobby_msg.h). The per-client mutable block is parsed by the original
// exe's MsgMutableClientInfo::Package through the hybrid link; it is not reconstructed here.
#include "lobby/lobby_msg.h"

// Field helpers at raw offsets within one client element (its base is the xuid)
static inline unsigned char *client_at(unsigned char *p, int i)
{
	return p + 0x68 + (size_t)i * 0x490;
}

// 141FCD6C0  lobby/client/lobby_state.cpp
// The client list (at 0x68, 18 elements of 0x490) is read for as long as the packet's clientCount (+0x60) says, with
// no bound (records/bugs.tsv B0080); the migrate-nominee list (at 0x5290, 18 XUIDs) stores every element the packet
// gives when reading (B0081), like the host heartbeat. leaderactivity, clientNum and band are inlined PackageUChar.
bool Msg_LobbyState::Package(LobbyMsg *lobbyMsg)
{
	unsigned char *p = bytes;
	bool ok = LobbyMsgRW_PackageInt(lobbyMsg, "statenum", (int *)(p + 0x00))
	          && LobbyMsgRW_PackageInt(lobbyMsg, "networkmode", (int *)(p + 0x04))
	          && LobbyMsgRW_PackageInt(lobbyMsg, "mainmode", (int *)(p + 0x08))
	          && LobbyMsgRW_PackageInt(lobbyMsg, "partyprivacy", (int *)(p + 0x0C))
	          && LobbyMsgRW_PackageInt(lobbyMsg, "lobbytype", (int *)(p + 0x10))
	          && LobbyMsgRW_PackageInt(lobbyMsg, "lobbymode", (int *)(p + 0x14))
	          && LobbyMsgRW_PackageInt(lobbyMsg, "sessionstatus", (int *)(p + 0x18))
	          && LobbyMsgRW_PackageInt(lobbyMsg, "uiscreen", (int *)(p + 0x1C))
	          && LobbyMsgRW_PackageUChar(lobbyMsg, "leaderactivity", p + 0x20)
	          && LobbyMsgRW_PackageString(lobbyMsg, "key", (char *)(p + 0x24), 0x20)
	          && LobbyMsgRW_PackageXuid(lobbyMsg, "leader", (XUID *)(p + 0x48))
	          && LobbyMsgRW_PackageXuid(lobbyMsg, "platformsession", (XUID *)(p + 0x50))
	          && LobbyMsgRW_PackageInt(lobbyMsg, "maxclients", (int *)(p + 0x58))
	          && LobbyMsgRW_PackageBool(lobbyMsg, "isadvertised", (bool *)(p + 0x5C))
	          && LobbyMsgRW_PackageInt(lobbyMsg, "clientcount", (int *)(p + 0x60))
	          && LobbyMsgRW_PackageString(lobbyMsg, "sessionid", (char *)(p + 0x5320), 0x40)
	          && LobbyMsgRW_PackageString(lobbyMsg, "sessioninfo", (char *)(p + 0x5360), 0x40)
	          && LobbyMsgRW_PackageString(lobbyMsg, "ugcName", (char *)(p + 0x53A0), 0x20)
	          && LobbyMsgRW_PackageUInt(lobbyMsg, "ugcVersion", (unsigned int *)(p + 0x53C0));
	int clientCount = *(int *)(p + 0x60);
	LobbyMsgRW_PackageArrayStart(lobbyMsg, "clientlist");
	for (int i = 0; LobbyMsgRW_PackageElement(lobbyMsg, i < clientCount) && i < clientCount; ++i)
	{
		unsigned char *c = client_at(p, i);
		ok = ok && LobbyMsgRW_PackageXuid(lobbyMsg, "xuid", (XUID *)(c + 0x00))
		     && LobbyMsgRW_PackageUChar(lobbyMsg, "clientNum", c + 0x08)
		     && LobbyMsgRW_PackageString(lobbyMsg, "gamertag", (char *)(c + 0x09), 0x20)
		     && LobbyMsgRW_PackageBool(lobbyMsg, "isGuest", (bool *)(c + 0x29))
		     && LobbyMsgRW_PackageUInt64(lobbyMsg, "lobbyid", (uint64_t *)(c + 0x30))
		     && LobbyMsgRW_PackageInt(lobbyMsg, "connectbit", (int *)(c + 0x454))
		     && LobbyMsgRW_PackageInt(lobbyMsg, "score", (int *)(c + 0x450))
		     && LobbyMsgRW_PackageGlob(lobbyMsg, "address", c + 0x459, 0x25)
		     && LobbyMsgRW_PackageInt(lobbyMsg, "qport", (int *)(c + 0x38))
		     && LobbyMsgRW_PackageUChar(lobbyMsg, "band", c + 0x3C)
		     && LobbyMsgRW_PackageUInt(lobbyMsg, "netsrc", (unsigned int *)(c + 0x480))
		     && LobbyMsgRW_PackageUInt(lobbyMsg, "joinorder", (unsigned int *)(c + 0x484))
		     && LobbyMsgRW_PackageUInt(lobbyMsg, "dlcBits", (unsigned int *)(c + 0x488))
		     && ((MsgMutableClientInfo *)(c + 0x40))->Package(lobbyMsg);
	}
	bool tail = ok && LobbyMsgRW_PackageUChar(lobbyMsg, "migratebits", p + 0x5288)
	            && LobbyMsgRW_PackageInt(lobbyMsg, "lasthosttimems", (int *)(p + 0x528C));
	unsigned char *nominees = p + 0x5290;
	LobbyMsgRW_PackageArrayStart(lobbyMsg, "nomineelist");
	for (unsigned int i = 0;
	     LobbyMsgRW_PackageElement(lobbyMsg, i < LOBBYSTATE_MAX_NOMINEES && *(uint64_t *)(nominees + i * 8) != 0); ++i)
		tail = tail && LobbyMsgRW_PackageXuid(lobbyMsg, "xuid", (XUID *)(nominees + (size_t)(int)i * 8));
	return tail;
}
