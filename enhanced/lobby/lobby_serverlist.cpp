// lobby/lobby_serverlist.cpp, enhanced: the faithful handler plus a LAN refresh-window check.
#include "lobby/lobby_serverlist.h"
#include "qcommon/common.h"
#include "universal/dvar.h"
#include "win32/win_input.h"

#include <string.h>

// P0066 (B0094 hardening): the sender address of each entry inserted in the current list. A refresh resets
// cl_serverListCount to 0, so only entries below the count are consulted; a second response from the same sender
// is dropped instead of filling the remaining slots.
static netadr_t cl_serverListSources[0x80];

static bool SameSender(const netadr_t &a, const netadr_t &b)
{
	if (a.type != b.type)
		return false;
	if (a.type == NA_BOT || a.type == NA_LOOPBACK)
		return a.port == b.port;
	return a.port == b.port && a.ip[0] == b.ip[0] && a.ip[1] == b.ip[1] && a.ip[2] == b.ip[2] &&
	       a.ip[3] == b.ip[3];
}

static const char *ModeName(int mode)
{
	if (mode == 0)
		return "CP";
	if (mode == 1)
		return "MP";
	if (mode == 2)
		return "ZM";
	return "INVALID";
}

// 141FDF980  lobby/lobby_serverlist.cpp
// Parses an InfoResponseLobbyServer into the next free list slot (128 entries of 0x490 bytes at 14C5A8C68). The
// platform must be 0 (PC), the main mode must match the filter when one is set (otherwise rejected with a message),
// and the server xuid (entry + 0xB0) must not already be listed. Nothing ties a response to a request: a response
// received outside a refresh (deadline -1) is accepted too, setting the deadline to 0 so the next refresh check
// finishes immediately (records/bugs.tsv B0094). P0063: a response is accepted only while a refresh the local
// player started is waiting for answers (deadline not -1 and not yet past); other responses are dropped before
// parsing, so a LAN peer cannot insert entries at will or end a refresh early.
void LobbyServerList_Insert(int controller, const netadr_t *from, void *arg3, LobbyMsg *lobbyMsg)
{
	(void)controller;
	(void)from;
	(void)arg3;
	if (!Dvar_GetBool(ui_level_sv))
		return;
	if (s_runningUILevel == 0)
		return;
	const int now = Sys_Milliseconds();
	if (cl_serverListDeadline == -1 || now > cl_serverListDeadline)
		return;
	const int count = cl_serverListCount;
	if (count >= 0x80)
		return;
	if (from != nullptr)
	{
		for (int i = 0; i < count; ++i)
		{
			if (SameSender(cl_serverListSources[i], *from))
				return;
		}
	}
	unsigned char *entry = cl_serverListEntries + (long long)count * 0x490;
	memset(entry, 0, 0x490);
	if (!((Msg_InfoResponseLobbyServer *)entry)->Package(lobbyMsg))
		return;
	if (cl_serverListDeadline == -1)
		cl_serverListDeadline = 0;

	bool accepted = true;
	const int platform = *(const int *)entry;
	const int mainMode = *(const int *)(entry + 0x11C);
	if (platform == 0)
	{
		if (cl_serverListMainModeFilter != -1 && mainMode != cl_serverListMainModeFilter)
		{
			va(" --- SERVER REJECTED. Invalid main mode. Ours: %s", ModeName(mainMode));
			accepted = false;
		}
	}
	else
	{
		va(" --- SERVER REJECTED. Invalid platform. Ours: %s", "PC");
		accepted = false;
	}

	if (count > 0)
	{
		const uint64_t key = *(const uint64_t *)(entry + 0xB0);
		for (int i = 0; i < count; ++i)
		{
			if (*(const uint64_t *)(cl_serverListEntries + (long long)i * 0x490 + 0xB0) == key)
			{
				if (i < 0x80)
				{
					va(" --- SERVER REJECTED. Duplicate.");
					return;
				}
				break;
			}
		}
	}
	if (accepted)
	{
		if (from != nullptr)
			cl_serverListSources[count] = *from;
		cl_serverListCount = count + 1;
	}
}
