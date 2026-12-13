// qcommon/msg.cpp (reconstructed: what reconstructed code needs so far)
#include "qcommon/msg.h"

#include <string.h>

// 142223C90  qcommon/msg.cpp
// Expands a received message: the first byte says how, the other size - 1 bytes are the data. 0: copied as they
// are; 1: Huffman-coded, decoded bit by bit through msgHuff_decompressorTree; 2: inflated. At most 0x10000 bytes
// come out; -1 on anything else. Nothing checks size itself: at 0 or below, size - 1 is negative and the copy is
// handed (size_t)-1 bytes (B0096).
int MSG_ReadBitsCompress(const unsigned char *from, int size, unsigned char *to)
{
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
