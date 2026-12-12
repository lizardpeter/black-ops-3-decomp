// win32/win_net.cpp, enhanced: moving past a packet's first byte leaves the buffer one byte shorter.
#include "win32/win_net.h"

#include <winsock2.h>

// 1423F2450  win32/win_net.cpp
// P0048 (B0095): when the data pointer moves past the packet's first byte, maxsize goes down by one with it, so
// data + maxsize stays the end of the buffer. The original moves only the pointer; 1414916E0 reads a whole burst of
// packets through one msg_t without resetting it, so after n accepted packets recvfrom is handed a buffer n bytes
// past the end of its 0x800-byte stack buffer, and a burst of full-size packets writes over its frame (the game
// stops at the stack check). Netchan_Thread sets data and maxsize again before every call and sees no change.
// Everything else is the original's.
bool Sys_GetPacket(netadr_t *net_from, msg_t *net_message)
{
	int ret;
	if (ip_socket != 0) {
		sockaddr_in from;
		int fromlen = sizeof(from);
		ret = recvfrom((SOCKET)ip_socket, (char *)net_message->data, net_message->maxsize, 0, (sockaddr *)&from,
		               &fromlen);
		if (ret > 0 && from.sin_family == AF_INET) {
			net_from->type = NA_IP;
			unsigned int ip = ntohl(from.sin_addr.s_addr);
			net_from->ip[3] = (unsigned char)ip;
			net_from->ip[0] = (unsigned char)(ip >> 24);
			net_from->ip[1] = (unsigned char)(ip >> 16);
			net_from->ip[2] = (unsigned char)(ip >> 8);
			net_from->port = ntohs(from.sin_port);
			net_from->type = NA_RAWIP;
			goto received;
		}
		net_from->type = NA_RAWIP;
		if (ret != -1)
			goto received;
	}
	ret = sub_1414F9E80(net_from, net_message->data, net_message->maxsize);
	if (ret == -2 || ret == -9)
		return false;
received:
	if (ret == net_message->maxsize || ret < 1)
		return false;
	net_message->readcount = 0;
	net_message->cursize = ret;
	unsigned char ids;
	if (net_message->splitSize + ret < 1) {
		net_message->overflowed = 1;
		ids = 0;
	} else {
		ids = net_message->data[0];
		net_message->readcount = 1;
	}
	net_message->targetLocalNetID = ids >> 4;
	net_from->localNetID = ids & 0xF;
	if ((unsigned int)net_message->targetLocalNetID > NET_MAX_LOCAL_NET_ID || (ids & 0xF) > NET_MAX_LOCAL_NET_ID)
		return false;
	++net_message->data;
	--net_message->maxsize;
	if (ret <= 2)
		return false;
	ret -= 3;
	short check = _LittleShort((short)sub_142246240(net_message->data, ret));
	if (*(short *)(net_message->data + ret) != check)
		return false;
	net_message->cursize = ret;
	return true;
}
