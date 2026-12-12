// lobby/msg/lobby_msgrw.cpp, enhanced: the faithful file with list markers that can't keep a list going on a broken
// packet.
#include "lobby/lobby_msg.h"

int sub_141FF8B50(LobbyMsg *lobbyMsg);

// 141FF9C20  lobby/msg/lobby_msgrw.cpp
// P0036 (B0078): reading, only a 0x0D continues a list. The original marks any other byte (and the end of the packet)
// as an error but still answers "another element follows", so every list loop not bounded by its own count, such as
// the host heartbeat's nominees, spins forever on a heartbeat cut short or with one byte changed, and a count-bounded
// one (the join party's) runs up to the count the packet chose. Now such a byte ends the list as a failure: the
// LobbyMsg is overflowed (as the original marks it) and false is returned. A 0x0D or 0x0E, and all writing, are the
// original's.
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
	return false;
}
