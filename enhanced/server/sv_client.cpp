// server/sv_client.cpp, enhanced: the faithful file plus a bound on the transfer block count.
#include "server/sv_client.h"
#include "qcommon/common.h"
#include "universal/dvar.h"

#include <string.h>

namespace
{
	inline uint64_t &u64(unsigned char *client, int offset)
	{
		return *(uint64_t *)(client + offset);
	}
	inline int &i32(unsigned char *client, int offset)
	{
		return *(int *)(client + offset);
	}
	inline bool blockBitSet(unsigned char *client, int bit)
	{
		if (bit < 0x40)
			return (u64(client, 0xE0B68) >> bit) & 1;
		return (u64(client, 0xE0B70) >> ((bit - 0x40) & 0x3F)) & 1;
	}
}

// 1423155E0  server/sv_client.cpp
// P0058 (B0090): the transfer buffer is 0x25800 bytes and sub_14234F850 decompresses count * 0x4C0 bytes of it,
// so a completed transfer whose count does not fit (count * 0x4C0 > 0x25800; the packet's byte allows 127, which is
// 0x340 over) is refused as bad stats before the unpacker is called. Counts 1..126 are the original's.
// Reads a block index and a block count (both bytes) after the qport, looks the client up by the sender's
// address and qport, and copies the block into the client's 0x25800-byte transfer buffer at index * 0x4C0 (the
// last block clipped to what fits). The block's bit is set and, once every bit below the count is set,
// sub_14234F850 unpackages the completed transfer. If unpacking fails the client is dropped with
// "EXE_BAD_STATS". Either way the transfer bits are reset and the missing-block mask goes out as
// "statresponse %Iu %Iu". The count is the packet's own byte and nothing checks it against the buffer:
// a count of 127 makes sub_14234F850 decompress 127 * 0x4C0 bytes from the 0x25800-byte copy, reading past it
// (records/bugs.tsv B0090).
void SV_ReceiveTransferData(const netadr_t *from, msg_t *msg)
{
	short qport = MSG_ReadShort(msg);
	alignas(16) netadr_t addr = *from;
	unsigned char *client = sub_142324340(&addr, (int)qport);
	if (client == nullptr)
		return;

	const int total = msg->splitSize + msg->cursize;
	int at = msg->readcount;
	unsigned char blockIndex = 0, blockCount = 0;
	if (at < total)
	{
		blockIndex = at < msg->cursize ? msg->data[at] : msg->splitData[at - msg->cursize];
		msg->readcount = at + 1;
		int next = at + 1;
		if (next < total)
		{
			blockCount = next < msg->cursize ? msg->data[next] : msg->splitData[next - msg->cursize];
			msg->readcount = next + 1;
		}
		else
		{
			msg->overflowed = 1;
			blockCount = 0;
		}
	}
	else
	{
		msg->overflowed = 1;
		blockCount = 0;
	}
	if (blockCount == 0)
		return;

	int bit = 0;
	while (bit < (int)blockCount && blockBitSet(client, bit))
		++bit;
	if (bit >= (int)blockCount)
		return;

	const unsigned int index = blockIndex;
	if (index >= 0x7F)
		return;
	const int offset = (int)index * 0x4C0;
	unsigned char *destination = client + 0xBB368 + offset;
	int size = 0x25800 - offset;
	if (size > 0x4C0)
		size = 0x4C0;
	MSG_ReadData(msg, destination, size);

	if (index < 0x40)
		u64(client, 0xE0B68) |= 1ull << index;
	else
		u64(client, 0xE0B70) |= 1ull << (index - 0x40);

	i32(client, 0x55E0) = sv_transferTime;
	i32(client, 0xE5038) = 0;
	memset(client + 0xE1034, 0, 0x4000);
	i32(client, 0xE5034) = 0;

	const int sessionMode = (int)(com_sessionModeState << 0x1C) >> 0x1C;
	int check = 0;
	while (check < (int)blockCount && blockBitSet(client, check))
		++check;
	if (check < (int)blockCount)
		goto respond;
	{
		unsigned char *stats = client + 0xE0B80;
		unsigned char *extra = client + 0xE0BA8;
		bool accepted = false;
		if ((unsigned int)blockCount * 0x4C0 <= 0x25800)
			accepted = sub_14234F850(sessionMode, client + 0xBB368, (int)blockCount, 0,
			                         (long long)stats, (long long)extra);
		if (accepted)
		{
			i32(client, 0xE0B78) = 1;
		}
		else
		{
			i32(client, 0xE0B78) = 0;
			SV_DropClient(client, "EXE_BAD_STATS", 1, 1);
			if (i32(client, 0xE0B78) == 0)
				goto resetAndRespond;
		}
		u64(client, 0xE0BD0) = 0;
		u64(client, 0xE0BD8) = 0;
		u64(client, 0xE0BE0) = 0;
		u64(client, 0xE0BE8) = 0;
		sub_14277C6B0(sessionMode, stats);
		Dvar_GetBool(sv_transferDvar);
		sub_14277DA30(sessionMode, stats, client + 0xE0BF0);
		int modeIndex = (int)(com_sessionModeState << 0xE) >> 0x1C;
		unsigned int value = sub_141FB1B80(sessionMode, modeIndex);
		sub_14277DC20(sessionMode, value, stats, extra, (unsigned short *)(client + 0xE1020));
		unsigned char *object = *(unsigned char **)(client + 0x5590);
		if (object != nullptr)
		{
			unsigned char *sub = *(unsigned char **)(object + 0x250);
			if (sub != nullptr)
			{
				int entnum = *(int *)object;
				sub_1416A5160(entnum, sessionMode, sub + 0x2A8);
				*(uint64_t *)((long long)entnum * 0x171F0 + (long long)sv_playerStateTable + 0x16CA0) =
					*(uint64_t *)(sub + 0x2B0);
			}
		}
		sub_141FD8C60(*(uint64_t *)(client + 0x55C8), extra);
	}
resetAndRespond:
	u64(client, 0xE0B68) = ~0ull;
	u64(client, 0xE0B70) = ~0ull;
respond:
	{
		uint64_t missingFirst = ~u64(client, 0xE0B68);
		uint64_t missingSecond = 0;
		if (blockCount < 0x40)
		{
			uint64_t mask = (1ull << (blockCount & 0x3F)) - 1;
			missingFirst &= mask;
		}
		else
		{
			uint64_t mask = (1ull << ((blockCount - 0x40) & 0x3F)) - 1;
			missingSecond = (~u64(client, 0xE0B70)) & mask;
		}
		const char *text = va("statresponse %Iu %Iu", missingFirst, missingSecond);
		alignas(16) netadr_t to = *from;
		NET_OutOfBandPrint(4, &to, text);
	}
}
