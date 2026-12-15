// client/cl_parse.cpp, enhanced: the faithful file plus a check that the compressed length fits the message.
#include "client/cl_parse.h"
#include "qcommon/qcommon.h"
#include "qcommon/common.h"
#include "universal/dvar.h"
#include "win32/win_input.h"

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
