// lobby/host/lobby_host.cpp, enhanced: the faithful file plus a bound on the info-response client list.
#include "lobby/lobby_msg.h"

// InfoResponseLobby::Package is unchanged (its sub-reads are all fixed-size), so only the faithful src/ version
// exists for it; the enhanced build links that.

// 141FD3CF0  lobby/host/lobby_host.cpp
// P0038 (B0084): a server info response's client list must be 0..18 (client[]), checked when the count is read,
// before any client is stored. The original takes clientCount from the packet and stores one LANClientInfo per list
// element up to it, into the global list entry the handler keeps (LobbyServerList_Insert): a count above 18 writes
// attacker-chosen xuids and gamertags past client[18]. An out-of-range count now fails the message (overflowed,
// false) with no client stored; the loop also stops at 18 on its own. Counts 0..18 behave exactly as the original.
bool Msg_InfoResponseLobbyServer::Package(LobbyMsg *lobbyMsg)
{
	unsigned char *p = (unsigned char *)this;
	bool ok = LobbyMsgRW_PackageUChar(lobbyMsg, "platform", &clientPlatform);
	LobbyMsgRW_PackageArrayStart(lobbyMsg, "lobbies");
	for (int i = 0; LobbyMsgRW_PackageElement(lobbyMsg, i < 2) && i < 2; ++i)
		ok = ok && lobby[i].Package(lobbyMsg);
	ok = ok && LobbyMsgRW_PackageXuid(lobbyMsg, "xuid", &xuid)
	     && LobbyMsgRW_PackageString(lobbyMsg, "gamertag", gamertag, 0x20)
	     && LobbyMsgRW_PackageInt(lobbyMsg, "sessionmode", &sessionMode)
	     && LobbyMsgRW_PackageString(lobbyMsg, "mapname", mapName, 0x20)
	     && LobbyMsgRW_PackageString(lobbyMsg, "gametype", gameType, 0x20)
	     && LobbyMsgRW_PackageBool(lobbyMsg, "ingame", &isInGame)
	     && LobbyMsgRW_PackageUInt(lobbyMsg, "maxclients", &maxClients)
	     && LobbyMsgRW_PackageUInt(lobbyMsg, "clientcount", (unsigned int *)&clientCount);
	if (lobbyMsg->packageType != PACKAGE_TYPE_NONE && (clientCount < 0 || clientCount > LAN_MAX_CLIENTS))
	{
		lobbyMsg->msg.overflowed = 1;
		return false;
	}
	LobbyMsgRW_PackageArrayStart(lobbyMsg, "clientlist");
	for (int i = 0; LobbyMsgRW_PackageElement(lobbyMsg, i < clientCount) && i < clientCount && i < LAN_MAX_CLIENTS; ++i)
	{
		unsigned char *c = p + (size_t)i * 0x28 + 0x1C0;
		ok = ok && LobbyMsgRW_PackageXuid(lobbyMsg, "xuid", (XUID *)c)
		     && LobbyMsgRW_PackageString(lobbyMsg, "gamertag", (char *)(c + 8), 0x20);
	}
	return ok;
}
