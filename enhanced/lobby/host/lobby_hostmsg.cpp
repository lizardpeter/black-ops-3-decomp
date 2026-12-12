// lobby/host/lobby_hostmsg.cpp, enhanced: the faithful file plus bounds on what a packet can make the parsers store.
#include "lobby/lobby_msg.h"

// 141FDCD50  lobby/host/lobby_hostmsg.cpp
// P0035 (B0077): memberCount must be 0..18, the size of members[], before any member is read or written. The
// original takes it from the packet and stores one 0x20-byte member per list element up to that count, so a join
// request from anyone who can reach the host writes past the message into whatever follows it. A count out of
// range now fails the message the way a malformed one fails (overflowed, false), with no member stored; writing,
// it no longer copies memory past members[] into the packet. The loop also stops at 18 on its own. Otherwise
// the original, field for field.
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
	if (lobbyMsg->packageType != PACKAGE_TYPE_NONE && (memberCount < 0 || memberCount > JOINPARTY_MAX_MEMBERS))
	{
		lobbyMsg->msg.overflowed = 1;
		return false;
	}
	LobbyMsgRW_PackageArrayStart(lobbyMsg, "members");
	for (int i = 0; LobbyMsgRW_PackageElement(lobbyMsg, i < memberCount) && i < memberCount && i < JOINPARTY_MAX_MEMBERS;
	     ++i)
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
