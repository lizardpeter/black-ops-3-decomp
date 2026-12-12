// lobby/host/lobby_host.cpp (reconstructed): lobby info-response messages. Names and path from the PS4 symbol
// builds (records/names.tsv). Field offsets are the Store build's own (see include/lobby/lobby_msg.h).
#include "lobby/lobby_msg.h"

// 141FD3AE0  lobby/host/lobby_host.cpp
// One lobby of an info response. It reads a two-element "lobbies" sub-array into this same lobby (the second element
// overwrites the first); each field is fixed-size and bounded, so there is no overflow. Every read goes through a
// byte pointer because the fields are not naturally aligned (addrbuff at 0x49).
bool InfoResponseLobby::Package(LobbyMsg *lobbyMsg)
{
	unsigned char *p = bytes;
	bool ok = true;
	LobbyMsgRW_PackageArrayStart(lobbyMsg, "lobbies");
	for (int i = 0; LobbyMsgRW_PackageElement(lobbyMsg, i < 2) && i < 2; ++i)
	{
		ok = ok && LobbyMsgRW_PackageBool(lobbyMsg, "valid", (bool *)(p + 0x00));
		if (p[0x00] != 0)
		{
			ok = ok && LobbyMsgRW_PackageXuid(lobbyMsg, "hostxuid", (XUID *)(p + 0x08))
			     && LobbyMsgRW_PackageString(lobbyMsg, "hostname", (char *)(p + 0x10), 0x20)
			     && LobbyMsgRW_PackageInt(lobbyMsg, "networkmode", (int *)(p + 0x70))
			     && LobbyMsgRW_PackageInt(lobbyMsg, "mainmode", (int *)(p + 0x74))
			     && LobbyMsgRW_PackageGlob(lobbyMsg, "secid", p + 0x30, 8)
			     && LobbyMsgRW_PackageGlob(lobbyMsg, "seckey", p + 0x38, 0x10)
			     && LobbyMsgRW_PackageGlob(lobbyMsg, "addrbuff", p + 0x49, 0x25)
			     && LobbyMsgRW_PackageString(lobbyMsg, "ugcName", (char *)(p + 0x78), 0x20)
			     && LobbyMsgRW_PackageUInt(lobbyMsg, "ugcVersion", (unsigned int *)(p + 0x98));
		}
	}
	return ok;
}

// 141FD3CF0  lobby/host/lobby_host.cpp
// A LAN/server-list info response. It reads two lobbies, the server's own details, then a client list whose length
// is the packet's own clientCount (+0x1BC), one LANClientInfo (0x28 bytes) per element with no bound: client[] holds
// 18, so a larger count stores client records past the array (records/bugs.tsv B0084, docs/security.md). The gamertag
// of each client is read inline (string marker 10, then MSG_ReadData into +0x1C8, size 0x20) rather than through
// PackageString.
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
	LobbyMsgRW_PackageArrayStart(lobbyMsg, "clientlist");
	for (int i = 0; LobbyMsgRW_PackageElement(lobbyMsg, i < clientCount) && i < clientCount; ++i)
	{
		unsigned char *c = p + (size_t)i * 0x28 + 0x1C0;
		ok = ok && LobbyMsgRW_PackageXuid(lobbyMsg, "xuid", (XUID *)c)
		     && LobbyMsgRW_PackageString(lobbyMsg, "gamertag", (char *)(c + 8), 0x20);
	}
	return ok;
}
