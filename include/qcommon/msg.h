// qcommon/msg.h (reconstructed: only what reconstructed code uses so far)
#pragma once

#include "lobby/lobby_msg.h"  // msg_t

int MSG_ReadLong(msg_t *msg);  // 142224810
short MSG_ReadShort(msg_t *msg);  // 142224770
void MSG_ReadData(msg_t *msg, void *data, int len);  // 142224E60
// 142224AA0: read a string into buf (at most maxSize bytes, always terminated; 0x92 -> ', % -> .); returns buf
char *sub_142224AA0(msg_t *msg, char *buf, unsigned int maxSize);

// A node of the message Huffman tree: an inner node's symbol is HUFF_INTERNAL_NODE
struct HuffNode
{
	HuffNode *left;            // 0x00: bit 0
	HuffNode *right;           // 0x08: bit 1
	unsigned char unknown10[0xC];
	int symbol;                // 0x1C
};
static_assert(__builtin_offsetof(HuffNode, symbol) == 0x1C, "symbol");
enum { HUFF_INTERNAL_NODE = 0x101, MSG_DECOMPRESSED_MAX = 0x10000 };
extern HuffNode *msgHuff_decompressorTree;  // 148E304D8

// 142393D30: inflate src (srcLen bytes) into dst (at most dstCap); flags as the callers pass them
int sub_142393D30(const unsigned char *src, int srcLen, unsigned char *dst, int dstCap, int flags);

int MSG_ReadBitsCompress(const unsigned char *from, int size, unsigned char *to);  // 142223C90
