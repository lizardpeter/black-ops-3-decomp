// win32/win_net.h (reconstructed: only what reconstructed code uses so far)
#pragma once

#include <stdint.h>

#include "lobby/lobby_msg.h"  // msg_t

enum netadrtype_t { NA_BOT = 0, NA_BAD = 1, NA_LOOPBACK = 2, NA_RAWIP = 3, NA_IP = 4 };

// netadr_t, 16 bytes, as on the PS4
struct netadr_t
{
	unsigned char ip[4];   // 0x00
	unsigned short port;   // 0x04
	unsigned short pad;    // 0x06
	int type;              // 0x08: netadrtype_t
	int localNetID;        // 0x0C: netsrc_t
};
static_assert(sizeof(netadr_t) == 0x10, "netadr_t");

enum { NET_MAX_LOCAL_NET_ID = 4 };  // both header nibbles must be at most this

extern uint64_t ip_socket;                               // 0x159B81268: the UDP socket, 0 when there is none
extern short (*_LittleShort)(short);                        // 0x159B5A140: Swap_Init points it at 1423B3990, the identity
int sub_1414F9E80(netadr_t *from, unsigned char *data, int maxsize);  // the other packet source; -2/-9 mean none
unsigned short sub_142246240(const unsigned char *data, int len);     // the packet checksum

bool Sys_GetPacket(netadr_t *net_from, msg_t *net_message);
