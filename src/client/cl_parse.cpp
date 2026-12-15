// client/cl_parse.cpp (reconstructed): the server-message parser. The function name is from the PS4 symbol builds
// (records/names.tsv); field offsets are the Store build's own.
#include "client/cl_parse.h"
#include "qcommon/qcommon.h"
#include "qcommon/common.h"
#include "universal/dvar.h"
#include "win32/win_input.h"

// 141415E70  client/cl_parse.cpp
// Parses one server message for a local client. The message starts with a signed 16-bit compressed length: the
// bytes after it are expanded by MSG_ReadBitsCompress into the 0x10000-byte cl_serverMessageBuffer, and that
// decompressed message is then read command by command:
//   0x01 CL_ParseGamestate, 0x0A configstring (index + bounded string into clientConnections), 0x0C CL_ParseSnapshot.
// A zero byte between commands is skipped; 0x0E ends the message; anything else ends it as an overflow.
// The compressed length is not checked against the bytes left in the message: only the opposite (more than 0x10000
// bytes left) is an error, so a short message makes MSG_ReadBitsCompress read past the message buffer
// (records/bugs.tsv B0097).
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
