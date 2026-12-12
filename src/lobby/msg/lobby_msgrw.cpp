// lobby/msg/lobby_msgrw.cpp (reconstructed): the lobby message reader/writer. Names from the PS4 symbol builds
// (records/names.tsv); the wire format is in include/lobby/lobby_msg.h.
#include "lobby/lobby_msg.h"

// 141FF8B50: reads the next type byte (from data, then splitData), stepping over a debug block (0x0F ... 0x10);
// at the end of the packet the LobbyMsg is marked overflowed and the type is 0. PS4: inlined in the
// CheckExpectedType callers.
int sub_141FF8B50(LobbyMsg *lobbyMsg);

// 141FF9C20  lobby/msg/lobby_msgrw.cpp
// The marker before each list element. Writing: 0x0D when addElement (true unless the packet is full), else the
// 0x0E end marker, which also clears encodeFlags. Reading: true for 0x0D, false (and encodeFlags cleared) for 0x0E;
// any other byte marks the LobbyMsg overflowed but returns true, as if another element followed, and so does the end
// of the packet: a list loop with no bound of its own never ends on a truncated or malformed packet
// (records/bugs.tsv B0078).
bool LobbyMsgRW_PackageElement(LobbyMsg *lobbyMsg, bool addElement)
{
	if (lobbyMsg->packageType == PACKAGE_TYPE_NONE)
		return false;
	if (lobbyMsg->packageType == PACKAGE_TYPE_WRITE)
	{
		int cursize = lobbyMsg->msg.cursize;
		if (addElement)
		{
			if (cursize >= lobbyMsg->msg.maxsize)
			{
				lobbyMsg->msg.overflowed = 1;
				return false;
			}
			lobbyMsg->msg.data[cursize] = MESSAGE_ELEMENT_ARRAY_ELEMENT;
			++lobbyMsg->msg.cursize;
			return lobbyMsg->msg.overflowed == 0;
		}
		if (cursize >= lobbyMsg->msg.maxsize)
			lobbyMsg->msg.overflowed = 1;
		else
		{
			lobbyMsg->msg.data[cursize] = MESSAGE_ELEMENT_ARRAY_END;
			++lobbyMsg->msg.cursize;
		}
		lobbyMsg->encodeFlags = 0;
		return false;
	}
	if (lobbyMsg->packageType != PACKAGE_TYPE_READ)
		return lobbyMsg->msg.overflowed == 0;
	int type = sub_141FF8B50(lobbyMsg);
	if (type == MESSAGE_ELEMENT_ARRAY_ELEMENT)
		return true;
	if (type == MESSAGE_ELEMENT_ARRAY_END)
	{
		lobbyMsg->encodeFlags = 0;
		return false;
	}
	lobbyMsg->msg.overflowed = 1;
	return true;
}
