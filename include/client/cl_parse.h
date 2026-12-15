// client/cl_parse.h: parsing the server's messages (the helpers CL_ParseServerMessage needs).
#pragma once

#include "qcommon/msg.h"

// 1414153C0: the game state from a server message (command 1)
void CL_ParseGamestate(int localClientNum, msg_t *msg);
// 1414168F0: a snapshot from a server message (command 0x0C)
void CL_ParseSnapshot(int localClientNum, msg_t *msg);
// 141FD17E0: the trailing block of a server message (called when 0x10 or more bytes remain)
long long sub_141FD17E0(msg_t *msg);

// The local client's connection records (clientConnections, 0x1440A9288): a pointer to an array of
// 0x25378-byte records, one per local client. CL_ParseServerMessage writes the latest configstring into it
// at +0x454c + (index & 0x7f) * 0x400 when the index is above the previous maximum (+0x4544).
extern unsigned char *clientConnections;
extern unsigned char cl_serverMessageBuffer[0x10000]; // 15A39B930: decompressed message
extern int cl_serverMessageTime;                      // 14BF041AC: Sys_Milliseconds() at parse

// 141415E70: parse one server message for a local client.
void CL_ParseServerMessage(int localClientNum, msg_t *msg);
