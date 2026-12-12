// lobby/client/lobby_clientmsg.cpp (reconstructed): the messages a lobby client receives. Names and path from the PS4
// symbol builds (records/names.tsv).
#include "lobby/lobby_msg.h"

// 141FCE740  lobby/client/lobby_clientmsg.cpp
// Writes or reads the host's heartbeat. Writing, the nominee list stops at 18 or at the first empty XUID. Reading,
// only the packet ends it: each list element is stored as the next nominee whatever its index, so a heartbeat with
// more than 18 stores past the message (records/bugs.tsv B0079); and a list with no end marker never ends (B0078).
bool Msg_LobbyHostHeartbeat::Package(LobbyMsg *lobbyMsg)
{
	bool ok = LobbyMsgRW_PackageInt(lobbyMsg, "heartbeatnum", &heartbeatNum)
	          && LobbyMsgRW_PackageInt(lobbyMsg, "lobbytype", &lobbyType)
	          && LobbyMsgRW_PackageInt(lobbyMsg, "lasthosttimems", &migrateInfo.lasthostTimeMS);
	LobbyMsgRW_PackageArrayStart(lobbyMsg, "nomineelist");
	for (unsigned int i = 0;
	     LobbyMsgRW_PackageElement(lobbyMsg, i < MIGRATE_MAX_NOMINEES && migrateInfo.migrateNominees[i] != 0); ++i)
		ok = ok && LobbyMsgRW_PackageXuid(lobbyMsg, "xuid", &migrateInfo.migrateNominees[(int)i]);
	return ok;
}
