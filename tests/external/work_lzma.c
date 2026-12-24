/* Streams made by a small encoder of this file's own: literals, matches and repeats of every kind, chosen at random. */
#include "C/LzmaDec.h"
#include "work.h"
#include <string.h>

typedef unsigned short u16;
static u8 stream[200000], text[600000];
static u32 at, size;
static u64 low;
static u32 range;
static u8 cache;
static u32 pending;
static u16 is_match[12][16], is_rep[12], is_rep0[12], is_rep1[12], is_rep2[12], is_rep0_long[12][16], pos_slot[4][64], pos_special[115], align_p[16], literal[0x300 << 4];
typedef struct { u16 choice, choice2, lo[16][8], mid[16][8], hi[256]; } Length;
static Length len_p, rep_len_p;

static void Shift(void)
{
	if ((u32)low < 0xFF000000 || low >> 32) {
		u8 c = cache;
		do
			stream[size++] = c + (u8)(low >> 32), c = 0xFF;
		while (--pending);
		cache = (u8)(low >> 24);
	}
	pending++;
	low = (low & 0x00FFFFFF) << 8;
}
static void Bit(u16 *p, int bit)
{
	u32 bound = (range >> 11) * *p;
	if (!bit)
		range = bound, *p += (2048 - *p) >> 5;
	else
		low += bound, range -= bound, *p -= *p >> 5;
	if (range < 1 << 24)
		range <<= 8, Shift();
}
static void Direct(u32 v, int n)
{
	while (n--) {
		range >>= 1;
		if (v >> n & 1)
			low += range;
		if (range < 1 << 24)
			range <<= 8, Shift();
	}
}
static void Tree(u16 *p, int bits, u32 v) { u32 m = 1; while (bits--) { int b = v >> bits & 1; Bit(p + m, b); m = m << 1 | b; } }
static void Reverse(u16 *p, int bits, u32 v) { u32 m = 1; while (bits--) { int b = v & 1; v >>= 1; Bit(p + m, b); m = m << 1 | b; } }
static void Len(Length *l, u32 v, u32 ps)
{
	v -= 2;
	Bit(&l->choice, v >= 8);
	if (v < 8) { Tree(l->lo[ps], 3, v); return; }
	Bit(&l->choice2, v >= 16);
	if (v < 16) Tree(l->mid[ps], 3, v - 8); else Tree(l->hi, 8, v - 16);
}
static void Half(void *p, u32 n) { u16 *a = p; for (n /= 2; n--;) *a++ = 1024; }

static void Encode(u32 dictionary, int lc, int lp, int pb, u32 length, int end)
{
	u32 rep[4] = {0}, state = 0, lit = 40 + Random(60);
	at = size = 0, low = 0, range = 0xFFFFFFFF, cache = 0, pending = 1;
	Half(is_match, sizeof is_match), Half(is_rep, sizeof is_rep), Half(is_rep0, sizeof is_rep0), Half(is_rep1, sizeof is_rep1), Half(is_rep2, sizeof is_rep2);
	Half(is_rep0_long, sizeof is_rep0_long), Half(pos_slot, sizeof pos_slot), Half(pos_special, sizeof pos_special), Half(align_p, sizeof align_p);
	Half(literal, sizeof literal), Half(&len_p, sizeof len_p), Half(&rep_len_p, sizeof rep_len_p);
	while (at < length) {
		u32 ps = at & (1 << pb) - 1, n, k, d, reach = at < dictionary ? at : dictionary;
		if (!reach || Random(100) < lit) {
			u16 *p = literal + 0x300 * (((at & (1 << lp) - 1) << lc) + ((at ? text[at - 1] : 0) >> (8 - lc)));
			u32 c = Random(3) ? 'a' + Random(6) : Random(256), m = 1;
			Bit(&is_match[state][ps], 0);
			if (state >= 7) {
				u32 match = text[at - rep[0] - 1], off = 0x100, sym = c | 0x100;
				do {
					match <<= 1;
					Bit(p + off + (match & off) + (sym >> 8), sym >> 7 & 1);
					sym <<= 1;
					off &= ~(match ^ sym);
				} while (sym < 0x10000);
			} else
				Tree(p, 8, c);
			text[at++] = c;
			state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6;
			continue;
		}
		Bit(&is_match[state][ps], 1);
		n = Random(4) ? 2 + Random(12) : 2 + Random(272);
		k = Random(8);
		if (k < 4 && rep[k] < reach) {
			Bit(&is_rep[state], 1);
			d = rep[k];
			if (!k) {
				Bit(&is_rep0[state], 0);
				if (Random(3) == 0) {
					Bit(&is_rep0_long[state][ps], 0);
					text[at] = text[at - d - 1], at++;
					state = state < 7 ? 9 : 11;
					continue;
				}
				Bit(&is_rep0_long[state][ps], 1);
			} else {
				Bit(&is_rep0[state], 1);
				Bit(&is_rep1[state], k > 1);
				if (k > 1)
					Bit(&is_rep2[state], k > 2);
				for (; k; k--)
					rep[k] = rep[k - 1];
				rep[0] = d;
			}
			Len(&rep_len_p, n, ps);
			state = state < 7 ? 8 : 11;
		} else {
			u32 slot, ls = n < 6 ? n - 2 : 3, bits;
			Bit(&is_rep[state], 0);
			state = state < 7 ? 7 : 10;
			Len(&len_p, n, ps);
			d = Random(3) ? Random(reach) : Random(reach < 100 ? reach : 100);
			for (k = 3; k; k--)
				rep[k] = rep[k - 1];
			rep[0] = d;
			if (d < 4)
				slot = d;
			else {
				for (bits = 31; !(d >> bits); bits--);
				slot = bits * 2 + (d >> (bits - 1) & 1);
			}
			Tree(pos_slot[ls], 6, slot);
			if (slot >= 4) {
				u32 fb = (slot >> 1) - 1, base = (2 | slot & 1) << fb;
				if (slot < 14)
					Reverse(pos_special + base - slot, fb, d - base);
				else
					Direct((d - base) >> 4, fb - 4), Reverse(align_p, 4, d & 15);
			}
		}
		while (n--)
			text[at] = text[at - d - 1], at++;
	}
	if (end) {
		u32 ps = at & (1 << pb) - 1;
		Bit(&is_match[state][ps], 1), Bit(&is_rep[state], 0), Len(&len_p, 2, ps), Tree(pos_slot[0], 6, 63), Direct(0x3FFFFFF, 26), Reverse(align_p, 4, 15);
	}
	for (at = at, lc = 0; lc < 5; lc++)
		Shift();
}

static int s_fail;
static void *Take(void *p, size_t n) { extern void *malloc(size_t); return --s_fail ? malloc(n) : 0; }
static void Give(void *p, void *a) { extern void free(void *); free(a); }

static int Decode(CLzmaDec *d, u32 total, u32 piece, u32 room)
{ /* as the fastfile reader 1414A2150 does */
	u32 given = 0, made = 0, turns = 0;
	d->dicPos = 0, d->needFlush = d->needInitState = 1, d->remainLen = d->tempBufSize = d->processedPos = 0;
	while (++turns < 100000) {
		SizeT in = total - given < piece ? total - given : piece, was, limit;
		ELzmaStatus status;
		int r;
		if (d->dicPos == d->dicBufSize)
			d->dicPos = 0;
		was = d->dicPos;
		limit = d->dicBufSize - was < room ? d->dicBufSize : was + room;
		r = LzmaDec_DecodeToDic(d, limit, stream + given, &in, LZMA_FINISH_ANY, &status);
		if (!r && memcmp(d->dic + was, text + made, d->dicPos - was) == 0)
			made += d->dicPos - was;
		given += in;
		if (r || !in && was == d->dicPos)
			break;
	}
	return made;
}

__declspec(dllexport) int Work(void)
{
	static CLzmaDec d;
	ISzAlloc alloc = {Take, Give};
	int i, k, good = 0;
	for (i = 0; i < 120; i++) {
		int lc = Random(9), lp = Random(5), pb = Random(5);
		u32 dictionary = 4096 << Random(4) | (i % 3 ? 0 : 1500), length = Random(5) ? Random(30000) : Random(300);
		u8 props[5];
		if (lc + lp > 4)
			lc = 3, lp = i & 1;
		*(u32 *)(props + 1) = dictionary;
		props[0] = (pb * 5 + lp) * 9 + lc;
		Encode(dictionary, lc, lp, pb, length, i & 1);
		s_fail = i % 20 == 19 ? 1 + i / 20 % 3 : 0;
		if (i % 25 == 24)
			props[0] = 225 + Random(30);
		if (LzmaDec_Allocate(&d, props, 5, &alloc))
			continue;
		good += Decode(&d, size, Random(3) ? 1 + Random(2000) : 1 + Random(25), Random(2) ? 1 + Random(5000) : 100000) == at;
		for (k = 0; k < 3; k++) {
			stream[Random(size)] ^= 1 << Random(8);
			Decode(&d, size - Random(3), 1 + Random(2000), 1 + Random(9000));
		}
	}
	return good;
}
