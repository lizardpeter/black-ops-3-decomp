// lobby/lobby_serverlist.cpp: LAN/server-list discovery. Names from the PS4 symbol builds (records/names.tsv).
#pragma once

#include <stdint.h>

#include "lobby/lobby_msg.h"
#include "win32/win_net.h"

// 141FDF980: a discovered server's info response inserted into the LAN server list. The network lobby message
// dispatcher (141FF9E00) calls handlers as (controller, sender, arg3, LobbyMsg *message); the original ignores
// the sender.
void LobbyServerList_Insert(int controller, const netadr_t *from, void *arg3, LobbyMsg *lobbyMsg);

struct ServerListEntry;
extern int cl_serverListCount;                 // 14C5A8C60
extern unsigned char cl_serverListEntries[];   // 14C5A8C68: 128 entries of 0x490 bytes (Msg_InfoResponseLobbyServer + trailing state)
extern int cl_serverListDeadline;              // 14C5CD468: Sys_Milliseconds deadline of an active refresh, or -1
extern int cl_serverListMainModeFilter;        // 143142168: -1 any, else CP=0, MP=1, ZM=2
