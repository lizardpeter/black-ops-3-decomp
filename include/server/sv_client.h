// server/sv_client.cpp: the server's handling of connected clients' messages (the stats transfer receiver).
#pragma once

#include <stdint.h>

#include "qcommon/msg.h"
#include "win32/win_net.h"

struct dvar_t;

// 142324340: the client record (0xE5170 bytes) matching an address and qport, or null.
unsigned char *sub_142324340(const netadr_t *from, int qport);
// 14234F850: unpack a completed stats transfer (session mode, the 0x25800-byte transfer buffer, block count,
// unused, then the two output buffers handed on the stack). True when the stats were accepted.
bool sub_14234F850(int sessionMode, unsigned char *buffer, int blockCount, long long unused, long long out1,
                   long long out2);
// 1423189A0: drop a client with a reason.
void SV_DropClient(unsigned char *client, const char *reason, int arg3, int arg4);
void sub_14277C6B0(int sessionMode, unsigned char *stats);
void sub_14277DA30(int sessionMode, unsigned char *stats, unsigned char *out);
unsigned int sub_141FB1B80(int sessionMode, int modeIndex);
void sub_14277DC20(int sessionMode, unsigned int index, unsigned char *stats, unsigned char *src, unsigned short *out);
void sub_1416A5160(int entnum, int sessionMode, unsigned char *data);
void sub_141FD8C60(uint64_t object, unsigned char *out);
const char *va(const char *format, ...);
void NET_OutOfBandPrint(int netsrc, const netadr_t *to, const char *text);

// 148F8CD84: copied to the client record's +0x55E0 when a stats block arrives
extern int sv_transferTime;
// 149AD2128: bool dvar queried during stats handling
extern const dvar_t *sv_transferDvar;
// 147F0CF90: base of the per-player-state table (stride 0x171F0)
extern unsigned char *sv_playerStateTable;

// 1423155E0: a 'stats' connectionless packet from a connected client: block index, block count, then the block's
// bytes into the client's transfer buffer; once every block is in, the transfer is unpacked.
void SV_ReceiveTransferData(const netadr_t *from, msg_t *msg);
