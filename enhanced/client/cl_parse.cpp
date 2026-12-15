// client/cl_parse.cpp, enhanced: the faithful file plus a check that the compressed length fits the message.
#include "client/cl_parse.h"
#include "client/client.h"
#include "qcommon/qcommon.h"
#include "qcommon/common.h"
#include "qcommon/com_clients.h"
#include "universal/dvar.h"
#include "win32/win_input.h"

#include <string.h>
extern "C" int sscanf(const char *s, const char *format, ...);
extern "C" int atoi(const char *s);

// 141415E70  client/cl_parse.cpp
// P0057 (B0097): the signed 16-bit compressed length must be at least 1 and no more than the bytes left in the
// message. The original checks only the opposite (more than 0x10000 bytes left), so a shorter message makes
// MSG_ReadBitsCompress read up to 32 KB past the message buffer. A length outside 1..remaining fails the message
// as the original's overflow check does: the same Com_Error_, then the msg_t marked overflowed with nothing read
// or written past it. Everything else is the original.
void CL_ParseServerMessage(int localClientNum, msg_t *msg)
{
	if (msgInit == 0)
		MSG_Init();
	msg_t local;
	local.overflowed = 0;
	local.readOnly = 0;
	local.data = cl_serverMessageBuffer;
	local.splitData = nullptr;
	local.maxsize = 0x10000;
	local.cursize = 0;
	local.splitSize = 0;
	local.readcount = 0;
	local.bit = 0;
	local.lastEntityRef = 0;
	local.flush = 0;
	local.targetLocalNetID = 0;

	short compressedLen = MSG_ReadShort(msg);
	if ((unsigned int)(msg->cursize - msg->readcount) > 0x10000)
		Com_Error_("", 0, ERR_SERVERDISCONNECT, "Compressed msg overflow in CL_ParseServerMessage");
	int remaining = msg->cursize - msg->readcount;
	if (compressedLen < 1 || compressedLen > remaining)
	{
		Com_Error_("", 0, ERR_SERVERDISCONNECT, "Compressed msg overflow in CL_ParseServerMessage");
		msg->splitSize = 0;
		msg->cursize = msg->readcount;
		msg->overflowed = 1;
		return;
	}
	int length = MSG_ReadBitsCompress(msg->data + msg->readcount, compressedLen, cl_serverMessageBuffer);
	local.cursize = length;
	if (length == -1)
		Com_Error_("", 0, ERR_SERVERDISCONNECT, "\x15Server message overflow");
	msg->readcount += compressedLen;
	if ((unsigned int)(msg->cursize - msg->readcount) >= 0x10)
		sub_141FD17E0(msg);
	if (!Dvar_GetBool(ui_level_sv) || s_runningUILevel == 0)
		cl_serverMessageTime = Sys_Milliseconds();

	for (bool done = false; local.overflowed == 0 && !done;)
	{
		char command;
		bool exhausted = false;
		do
		{
			command = 0;
			int cursize = local.cursize, splitSize = local.splitSize;
			int at = local.readcount;
			if ((unsigned int)at < (unsigned int)(splitSize + cursize))
			{
				if (at < cursize)
					command = (char)local.data[at];
				else
					command = (char)local.splitData[at - cursize];
				local.readcount = at + 1;
			}
			else
			{
				exhausted = true;
				local.overflowed = 1;
				command = 0;
			}
			if (command == 0x0E)
			{
				if (!exhausted)
					return;
				done = true;
				break;
			}
			if (exhausted)
			{
				done = true;
				break;
			}
		} while (command == 0);
		if (done)
			break;

		if (command == 0x01)
		{
			CL_ParseGamestate(localClientNum, &local);
		}
		else if (command == 0x0A)
		{
			unsigned int index = (unsigned int)MSG_ReadLong(&local);
			char string[0x400];
			char *text = sub_142224AA0(&local, string, 0x400);
			unsigned char *connection = clientConnections + (long long)localClientNum * 0x25378;
			if (*(int *)(connection + 0x4544) < (int)index)
			{
				*(unsigned int *)(connection + 0x4544) = index;
				unsigned char *dest = connection + 0x454c + (index & 0x7F) * 0x400;
				if (dest != nullptr)
				{
					if (text == 0)
					{
						*dest = 0;
					}
					else
					{
						const char *src = (const char *)text;
						unsigned int room = 0x400;
						do
						{
							char c = *src++;
							*dest++ = (unsigned char)c;
							if (c == 0)
								break;
							--room;
						} while (room != 0);
						if (room == 0)
							dest[-1] = 0;
					}
				}
			}
		}
		else if (command == 0x0C)
		{
			CL_ParseSnapshot(localClientNum, &local);
		}
		else
		{
			done = true;
		}
	}

	msg->splitSize = 0;
	msg->cursize = msg->readcount;
	msg->overflowed = 1;
}

// Read one byte from a message (as the gamestate parser's inlined reads do), advancing readcount or marking the
// message overflowed and returning 0 when nothing is left.
static unsigned char gamestateReadByte(msg_t *msg)
{
	int total = msg->cursize + msg->splitSize;
	int at = msg->readcount;
	if (at < total)
	{
		unsigned char c = at < msg->cursize ? msg->data[at] : msg->splitData[at - msg->cursize];
		msg->readcount = at + 1;
		return c;
	}
	msg->overflowed = 1;
	return 0;
}

// Skip one byte (the message's read position is advanced if anything is left, else it is overflowed).
static void gamestateSkipByte(msg_t *msg)
{
	if (msg->readcount < msg->cursize + msg->splitSize)
		msg->readcount = msg->readcount + 1;
	else
		msg->overflowed = 1;
}

// 1414153C0  client/cl_parse.cpp
// The game state carried by a server message (command 0x01): header checksums and strings, ten-bit baselines
// (command 4), hud-visibility config info (command 3), then after the 0x0E end marker the item list - an
// 0x3FF-terminated sequence of (id, count, count 16-bit values) entries stored in the per-local-client table
// (32 entries per client, stride 0x84, at 149375CF0) - followed by the rest of the frame setup.
// P0059 (B0098): the entry index must stay below 32 per local client and the per-entry value count at most 64;
// a larger index or count fails the message (overflowed, nothing stored past the table or entry). Everything else
// is the original's.
void CL_ParseGamestate(int localClientNum, msg_t *msg)
{
	sub_1413E4FE0(localClientNum);
	if (byte_158A58664[0] == 0 && (com_sessionModeState & 0x3C0) == 0x80)
	{
		int mode = (int)(com_sessionModeState << 0xE) >> 0x1C;
		if ((((unsigned int)(mode - 1) & 0xFFFFFFFAu) != 0 || mode == 2) &&
		    Dvar_GetBool(cl_gamestateGuardDvar) && primaryLocalClient != localClientNum &&
		    clientUIActives[primaryLocalClient].connectionState < 10)
			return;
	}

	unsigned char *connection = clientConnections + (long long)localClientNum * 0x25378;
	*(int *)(connection + 0x24) = 0;
	unsigned char *clientGlobals = (unsigned char *)CL_GetLocalClientGlobals(localClientNum);
	unsigned char savedB78c = clientGlobals[0xB78C];
	int savedB790 = *(int *)(clientGlobals + 0xB790);
	int savedB794 = *(int *)(clientGlobals + 0xB794);
	int savedB798 = *(int *)(clientGlobals + 0xB798);
	uint64_t savedB7b8 = *(uint64_t *)(clientGlobals + 0xB7B8);
	uint64_t savedB7c0 = *(uint64_t *)(clientGlobals + 0xB7C0);
	sub_141406C50(localClientNum);
	long long uiOffset = (long long)localClientNum * 0x1078;
	if (*(int *)((unsigned char *)clientUIActives + uiOffset + 0x10) != 0)
	{
		CL_ResetSkeletonCache(localClientNum);
		clientGlobals[0xB78C] = savedB78c;
		*(int *)(clientGlobals + 0xB790) = savedB790;
		*(int *)(clientGlobals + 0xB794) = savedB794;
		*(int *)(clientGlobals + 0xB798) = savedB798;
		*(uint64_t *)(clientGlobals + 0xB7B8) = savedB7b8;
		*(uint64_t *)(clientGlobals + 0xB7C0) = savedB7c0;
	}

	msg->lastEntityRef = -1;
	cl_gamestateFloatVec[0] = 0.0f;
	cl_gamestateFloatVec[1] = 0.0f;
	cl_gamestateFloatVec[2] = 0.0f;
	*(int *)(connection + 0x4544) = MSG_ReadLong(msg);
	char nameBuf[0x20];
	sub_142224AA0(msg, nameBuf, 0x20);
	char checksumBuf[0x20];
	sub_142224AA0(msg, checksumBuf, 0x20);
	cl_gamestateChecksums[0] = MSG_ReadLong(msg);
	cl_gamestateChecksums[1] = MSG_ReadLong(msg);
	cl_gamestateChecksums[2] = MSG_ReadLong(msg);
	int expectedBsp = MSG_ReadLong(msg);
	int localBsp = sub_1414E1610();
	if (cl_gamestateMode != 2 && localBsp != expectedBsp && Dvar_GetBool(cl_gamestateBspDvar))
		Com_Error_("", 0, ERR_SERVERDISCONNECT, "BSP checksum mismatch");
	cl_gamestateChecksums[3] = MSG_ReadLong(msg);
	cl_gamestateChecksums[4] = MSG_ReadLong(msg);

	int clientIndex = -1;
	if (clientGameStates[localClientNum].localClientNum == localClientNum)
		clientIndex = clientGameStates[localClientNum].controllerIndex;
	unsigned char *entity = *(unsigned char **)((const unsigned char *)ptr_1433614D0 + (long long)clientIndex * 8);
	if (*(int *)(entity + 0x30) > 0)
	{
		unsigned int x = (unsigned int)*(uint64_t *)entity;
		cl_gamestateChecksums[0] ^= (int)x;
		cl_gamestateChecksums[1] ^= (int)x;
		cl_gamestateChecksums[2] ^= (int)x;
	}

	int bitfieldChecksum = MSG_ReadLong(msg);
	int configCheck = MSG_ReadLong(msg);
	sub_1423836C0(nameBuf);
	const char *mismatch = nullptr;
	if (configCheck == 0)
	{
		if (cl_gamestateConfigChecksum != 0)
			mismatch = "EXE_CONFIGSTRINGMISMATCH2";
	}
	else if (cl_gamestateConfigChecksum == 0)
	{
		mismatch = "EXE_CONFIGSTRINGMISMATCH3";
	}
	else if (configCheck != cl_gamestateConfigChecksum)
	{
		mismatch = "EXE_CONFIGSTRINGMISMATCH";
	}
	if (mismatch != nullptr)
		Com_Error_("", 0, ERR_SERVERDISCONNECT, mismatch);

	memset(cl_gamestateStrings, 0, 0x38B8);
	unsigned char stateBuffer[0x1F0];
	memset(stateBuffer, 0, 0x1F0);
	clientGlobals = (unsigned char *)CL_GetLocalClientGlobals(localClientNum);
	cl_stringPoolPos = 1;

	for (bool done = false; !done;)
	{
		int total = msg->splitSize + msg->cursize;
		int at = msg->readcount;
		if (at >= total)
		{
			msg->overflowed = 1;
			msg->cursize = at;
			msg->splitSize = 0;
			msg->overflowed = 1;
			return;
		}
		unsigned char command = at < msg->cursize ? msg->data[at] : msg->splitData[at - msg->cursize];
		msg->readcount = at + 1;
		if (command == 0x0E)
		{
			done = true;
			break;
		}
		if (command == 0x02)
		{
			sub_1414151B0(total, msg, sub_1414150E0);
			sscanf(cl_stringPool + cl_stringPoolVecOffset, "%f %f %f", &cl_gamestateFloatVec[0],
			       &cl_gamestateFloatVec[1], &cl_gamestateFloatVec[2]);
		}
		else if (command == 0x04)
		{
			unsigned int baseline;
			if (sub_142223C00(msg) != 0)
			{
				baseline = (unsigned int)(msg->lastEntityRef + 1);
				msg->lastEntityRef = (int)baseline;
			}
			else if (sub_142223C00(msg) == 0)
			{
				baseline = sub_142224D40(msg, 4) + (unsigned int)msg->lastEntityRef;
				msg->lastEntityRef = (int)baseline;
			}
			else
			{
				baseline = sub_142224D40(msg, 10);
				msg->lastEntityRef = (int)baseline;
			}
			if (baseline > 0x3FF)
				Com_Error_("", 0, ERR_SERVERDISCONNECT, "\x15" "Baseline number out of range: %i", baseline);
			sub_14223E9F0(msg, 0, stateBuffer, clientGlobals + 0x11B8F8 + (long long)(int)baseline * 0x1F0,
			               (int)baseline);
		}
		else if (command == 0x03)
		{
			int index = MSG_ReadLong(msg);
			cl_gamestateConfigIndex = index;
			if (index >= 0x4000)
				Com_Error_("", 0, ERR_SERVERDISCONNECT,
				           "\x15" "More than %d hud visibility bits required for svc_gameinformation: %x", 0xE,
				           index);
		}
		else
		{
			msg->cursize = msg->readcount;
			msg->splitSize = 0;
			msg->overflowed = 1;
			return;
		}
	}

	// After the gamestate commands: server id, local client fields, map checksums, then frame setup.
	int serverId = MSG_ReadLong(msg);
	*(int *)(connection + 0x4) = serverId;
	if (serverId > 0x11)
	{
		*(int *)(connection + 0x4) = 0;
		msg->cursize = msg->readcount;
		msg->splitSize = 0;
		msg->overflowed = 1;
		return;
	}
	int localValue = MSG_ReadLong(msg);
	*(int *)(connection + 0x12C) = localValue;
	if (connection[0x2454F] == 0)
	{
		unsigned char *cg = (unsigned char *)CL_GetLocalClientGlobals(localClientNum);
		int parsed = atoi(cl_stringPool + cl_stringPoolAtoiOffset);
		cl_gamestateParsedInt = parsed;
		*(int *)(cg + 0xB674) = parsed;
	}
	sub_141414DC0(localClientNum);
	CL_InitCGame(localClientNum);
	if (cl_gamestateMode != 2 && cl_gamestateBitfieldChecksum != bitfieldChecksum &&
	    Dvar_GetBool(cl_gamestateBitfieldDvar))
		Com_Error_("", 0, ERR_SERVERDISCONNECT, "Bitfield checksum mismatch");

	gamestateSkipByte(msg);
	sub_141561AB0(msg, localClientNum);
	gamestateSkipByte(msg);

	cl_gamestateListCount[localClientNum] = 0;
	short id = MSG_ReadShort(msg);
	if (id != GAMESTATE_LIST_END)
	{
		do
		{
			int entryIndex = cl_gamestateListCount[localClientNum];
			unsigned char valueCount = gamestateReadByte(msg);
			if (entryIndex < 0 || entryIndex >= GAMESTATE_LIST_ENTRIES_PER_CLIENT ||
			    valueCount > GAMESTATE_LIST_VALUE_MAX)
			{
				msg->splitSize = 0;
				msg->cursize = msg->readcount;
				msg->overflowed = 1;
				return;
			}
			GamestateListEntry *entry = &cl_gamestateListEntries[(localClientNum * GAMESTATE_LIST_ENTRIES_PER_CLIENT) +
			                                                     entryIndex];
			entry->id = id;
			entry->count = valueCount;
			if (valueCount != 0)
			{
				for (unsigned int i = 0; i < valueCount; ++i)
					entry->values[i] = (unsigned short)MSG_ReadShort(msg);
				entryIndex = cl_gamestateListCount[localClientNum];
			}
			cl_gamestateListCount[localClientNum] = entryIndex + 1;
			id = MSG_ReadShort(msg);
		} while (id != GAMESTATE_LIST_END);
	}

	R_BeginRemoteScreenUpdate();
	gamestateSkipByte(msg);
	{
		unsigned char *state = cl_gamestateEntryState;
		int count = *(int *)(state + 0x228);
		unsigned char *entries = *(unsigned char **)(state + 0x230);
		for (int i = 0; i < count; ++i)
		{
			unsigned char *entry = entries + (long long)i * 0xD0;
			if (*(int *)(entry + 4) == 8)
			{
				if (*(int *)(entry + 8) == 2)
				{
					*(int *)(entry + 0xC) = MSG_ReadLong(msg);
					if (*(int *)(entry + 0x18) == 2)
						*(int *)(entry + 0x1C) = MSG_ReadLong(msg);
				}
				else if (*(int *)(entry + 0x18) == 2)
				{
					*(int *)(entry + 0x1C) = MSG_ReadLong(msg);
				}
			}
		}
	}
	sub_14155F6E0(localClientNum);
	R_EndRemoteScreenUpdate();
	int oldReadcount = msg->readcount;
	gamestateSkipByte(msg);
	if (cl_gamestateBufferKey != 0)
		sub_142662590(oldReadcount, localClientNum, msg, 1, 0);
	sub_142224900(msg);
	if (!sub_14220C7F0(msg))
		Com_Error_("", 0, ERR_SERVERDISCONNECT, "EXE_GAMESETTINGS");
	int luaCheck = MSG_ReadLong(msg);
	if (Dvar_GetBool(cl_gamestateLuaDvar) && (com_sessionModeState & 0x3C000) != 0x14000 &&
	    luaCheck != cl_gamestateLuaChecksumExpected && luaCheck != 0x30A5F3)
		Com_Error_("", 0, ERR_SERVERDISCONNECT, "EXE_WRONGLUACHECKSUM");

	if (*(int *)((unsigned char *)clientUIActives + uiOffset + 0x10) != 0)
	{
		unsigned char *cg = (unsigned char *)CL_GetLocalClientGlobals(localClientNum);
		unsigned char *ui = (unsigned char *)clientUIActives + uiOffset;
		cg[0xB78C] = ui[0x1C];
		*(int *)(cg + 0xB790) = *(int *)(ui + 0x20);
		*(int *)(cg + 0xB794) = *(int *)(ui + 0x24);
		*(int *)(cg + 0xB798) = *(int *)(ui + 0x28);
		*(uint64_t *)(cg + 0xB7B8) = *(uint64_t *)(ui + 0x30);
		*(uint64_t *)(cg + 0xB7C0) = *(uint64_t *)(ui + 0x38);
		sub_1409BE030(localClientNum);
		if (cl_defaultWeaponState == 1)
		{
			cl_defaultWeaponState = 0;
			sub_1427C9D20();
		}
		sub_1427C9D20();
		BG_LoadDefaultWeaponAttachment();
		BG_Cache_Init(1);
		int mode4 = (int)(com_sessionModeState << 0x1C) >> 0x1C;
		if (mode4 == 3 || s_luaInFrontend != 0)
			mode4 = 1;
		if (cl_defaultWeaponState != 2)
			cl_defaultWeaponState = 2;
		memset(cl_defaultWeaponLoadBuffer, 0, 0x800);
		unsigned char loading = cl_defaultWeaponLoading;
		if (cl_gamestateMode == 2)
			loading = 1;
		cl_defaultWeaponLoading = loading;
		sub_1427CB570("defaultweapon", mode4, 1, 1);
		sub_1427CC390(mode4);
		loading = cl_defaultWeaponLoading;
		if (cl_gamestateMode == 2)
			loading = 0;
		cl_defaultWeaponLoading = loading;
		sub_140138970(1);
		for (int index = 0x1AF; index <= 0xCA9; ++index)
		{
			const char *str = cl_stringPool + cl_configStringIndexTable[index];
			if (str[0] != 0)
				BG_Cache_RegisterSupportedConfigStringAtIndex(localClientNum, 1, index);
		}
	}

	if ((!Dvar_GetBool(ui_level_sv) || s_runningUILevel == 0) && cl_factionColorsReady == 0)
	{
		memset(cl_factionColors, 0, 0x100);
		for (int i = 0; i < 21; ++i)
		{
			float color[3];
			if (BG_GetFactionColor(cl_factionColorPointers[i], color))
			{
				cl_factionColors[i * 3 + 0] = color[0];
				cl_factionColors[i * 3 + 1] = color[1];
				cl_factionColors[i * 3 + 2] = color[2];
			}
		}
		cl_factionColorsReady = 1;
	}
	Dvar_SetInt(cl_paused, 0, DVAR_SOURCE_INTERNAL);
}
