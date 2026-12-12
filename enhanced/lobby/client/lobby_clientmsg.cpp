// lobby/client/lobby_clientmsg.cpp, enhanced: the faithful file plus bounds on what a packet can make the parsers
// store.
#include "lobby/lobby_msg.h"

// 141FCE740  lobby/client/lobby_clientmsg.cpp
// P0037 (B0079): reading, a nominee list longer than migrateNominees[18] fails the message (overflowed, false)
// before the 19th is stored. The original stores every list element as the next nominee, into the copy its handler
// (141FD0970) keeps on the stack: the 19th lands on the stack cookie, the rest on the saved registers, the return
// address and the frames above. A read that ends overflowed also fails: the original returns only whether the three
// fields were read, so a heartbeat whose list is broken (with P0036 it ends instead of looping) would be accepted.
// Writing, and lists of up to 18, are the original's.
bool Msg_LobbyHostHeartbeat::Package(LobbyMsg *lobbyMsg)
{
	bool ok = LobbyMsgRW_PackageInt(lobbyMsg, "heartbeatnum", &heartbeatNum)
	          && LobbyMsgRW_PackageInt(lobbyMsg, "lobbytype", &lobbyType)
	          && LobbyMsgRW_PackageInt(lobbyMsg, "lasthosttimems", &migrateInfo.lasthostTimeMS);
	LobbyMsgRW_PackageArrayStart(lobbyMsg, "nomineelist");
	for (unsigned int i = 0;
	     LobbyMsgRW_PackageElement(lobbyMsg, i < MIGRATE_MAX_NOMINEES && migrateInfo.migrateNominees[i] != 0); ++i)
	{
		if (i >= MIGRATE_MAX_NOMINEES)
		{
			lobbyMsg->msg.overflowed = 1;
			return false;
		}
		ok = ok && LobbyMsgRW_PackageXuid(lobbyMsg, "xuid", &migrateInfo.migrateNominees[i]);
	}
	if (lobbyMsg->packageType == PACKAGE_TYPE_READ && lobbyMsg->msg.overflowed)
		return false;
	return ok;
}
