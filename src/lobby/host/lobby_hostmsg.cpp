// lobby/host/lobby_hostmsg.cpp (reconstructed): the messages a lobby host receives. Names and path from the PS4
// symbol builds (records/names.tsv).
#include "lobby/lobby_msg.h"

// 141FDCD50  lobby/host/lobby_hostmsg.cpp
// Writes or reads a party's join request. memberCount comes from the packet when reading, and the member loop is
// bounded by it alone: a count above 18 stores the extra members past members[] (records/bugs.tsv B0077,
// docs/security.md). The array start and PackageUChar are inlined in the Store build.
bool Msg_JoinParty::Package(LobbyMsg *lobbyMsg)
{
	bool ok = LobbyMsgRW_PackageInt(lobbyMsg, "targetlobby", &targetLobby)
	          && LobbyMsgRW_PackageInt(lobbyMsg, "sourcelobby", &sourceLobby)
	          && LobbyMsgRW_PackageInt(lobbyMsg, "jointype", &joinType)
	          && LobbyMsgRW_PackageXuid(lobbyMsg, "probedxuid", &probedXuid)
	          && LobbyMsgRW_PackageInt(lobbyMsg, "playlistid", &playlistID)
	          && LobbyMsgRW_PackageInt(lobbyMsg, "playlistver", &playlistVersion)
	          && LobbyMsgRW_PackageInt(lobbyMsg, "ffotdver", &ffotdVersion)
	          && LobbyMsgRW_PackageShort(lobbyMsg, "networkmode", &networkMode)
	          && LobbyMsgRW_PackageUInt(lobbyMsg, "netchecksum", &netFieldChecksum)
	          && LobbyMsgRW_PackageInt(lobbyMsg, "protocol", &protocolVersion)
	          && LobbyMsgRW_PackageInt(lobbyMsg, "changelist", &changelist)
	          && LobbyMsgRW_PackageInt(lobbyMsg, "pingband", &pingBand)
	          && LobbyMsgRW_PackageUInt(lobbyMsg, "dlcbits", &dlcBits)
	          && LobbyMsgRW_PackageUInt64(lobbyMsg, "joinnonce", &joinNonce);
	for (int i = 0; i < 3; ++i)
		ok = ok && LobbyMsgRW_PackageUChar(lobbyMsg, "chunk", &chunk[i]);
	ok = ok && LobbyMsgRW_PackageBool(lobbyMsg, "isStarterPack", &isStarterPack)
	     && LobbyMsgRW_PackageString(lobbyMsg, "password", password, sizeof(password))
	     && LobbyMsgRW_PackageInt(lobbyMsg, "membercount", &memberCount);
	LobbyMsgRW_PackageArrayStart(lobbyMsg, "members");
	for (int i = 0; LobbyMsgRW_PackageElement(lobbyMsg, i < memberCount) && i < memberCount; ++i)
	{
		JoinPartyMember *member = &members[i];
		ok = ok && LobbyMsgRW_PackageXuid(lobbyMsg, "xuid", &member->xuid)
		     && LobbyMsgRW_PackageUInt64(lobbyMsg, "lobbyid", &member->lobbyID)
		     && LobbyMsgRW_PackageFloat(lobbyMsg, "skillrating", &member->skillRating)
		     && LobbyMsgRW_PackageFloat(lobbyMsg, "skillvariance", &member->skillVariance)
		     && LobbyMsgRW_PackageUInt(lobbyMsg, "pprobation", &member->pprobation)
		     && LobbyMsgRW_PackageUInt(lobbyMsg, "aprobation", &member->aprobation);
	}
	return ok && LobbyMsgRW_PackageInt(lobbyMsg, "splitscreen", &splitscreen);
}
