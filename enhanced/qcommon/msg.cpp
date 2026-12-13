// qcommon/msg.cpp, enhanced: an empty or negative message size is refused.
#include "qcommon/msg.h"

#include <string.h>

// 142223C90  qcommon/msg.cpp
// P0050 (B0096): a size below 1 (no mode byte) returns -1, which both callers already treat as a bad message
// (CL_ParseServerMessage raises an error; SV_ExecuteClientMessage drops the client). The original reads the mode
// byte anyway and uses size - 1: in copy mode a size of 0 or less hands memcpy (size_t)-1 or more bytes. The size is
// the 16-bit length a server message carries, or the rest of a client's message, so a host can crash its clients
// and a client its host. Everything else is the original's.
int MSG_ReadBitsCompress(const unsigned char *from, int size, unsigned char *to)
{
	if (size < 1)
		return -1;
	unsigned char mode = from[0];
	int n = size - 1;
	if (mode == 0) {
		if (n > MSG_DECOMPRESSED_MAX)
			return -1;
		memcpy(to, from + 1, (long long)n);
		return n;
	}
	if (mode == 2)
		return sub_142393D30(from + 1, n, to, MSG_DECOMPRESSED_MAX, -13);
	if (mode != 1 || n > MSG_DECOMPRESSED_MAX)
		return -1;
	int bits = n * 8;
	int bit = 0;
	unsigned char *out = to;
	while (bit < bits) {
		if (out - to >= MSG_DECOMPRESSED_MAX)
			return -1;
		const HuffNode *node = msgHuff_decompressorTree;
		unsigned char mask = (unsigned char)(1 << (bit & 7));
		int at = bit;
		unsigned char symbol = 0;
		while (node != nullptr) {
			if (node->symbol != HUFF_INTERNAL_NODE) {
				symbol = (unsigned char)node->symbol;
				bit = at;
				break;
			}
			node = (from[(at >> 3) + 1] & mask) ? node->right : node->left;
			++at;
			mask = (unsigned char)(mask << 1 | mask >> 7);
		}
		*out++ = symbol;
	}
	return (int)(out - to);
}
