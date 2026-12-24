#include "deflate.h"
#include "inftrees.h"
#include "inflate.h"
#include "work.h"

static int s_fail; /* the allocation that fails */
static u8 in[300000], packed[330000], out[300100];
static voidpf Take(voidpf o, uInt n, uInt size) { extern void *malloc(size_t); return --s_fail ? malloc((size_t)n * size) : 0; }
static void Give(voidpf o, voidpf p) { extern void free(void *); free(p); }

static u32 Pack(u32 n, int level, int bits, int memory, int strategy, u32 piece, u32 room, int flush)
{
	z_stream s = {0};
	u32 given = 0;
	int r, turns = 0;
	s.zalloc = Random(2) ? Take : 0;
	s.zfree = Give; if (!s.zalloc) s.zfree = 0;
	if (deflateInit2_(&s, level, Z_DEFLATED, bits, memory, strategy, "1.2.8", sizeof s))
		return 0;
	if (bits > 15 && Random(2)) { /* a gzip header with everything (deflateSetHeader isn't in the exe) */
		static gz_header head;
		head.text = Random(2);
		head.time = 77;
		head.os = 3;
		head.hcrc = Random(2);
		head.extra = Random(2) ? in : 0;
		head.extra_len = Random(3) ? 40 : 5000;
		head.name = Random(2) ? (Bytef *)"a name" : 0;
		head.comment = Random(2) ? (Bytef *)"a comment" : 0;
		s.state->gzhead = &head;
	}
	s.next_out = packed;
	s.next_in = in;
	do {
		if (!s.avail_in && given < n) {
			s.avail_in = n - given < piece ? n - given : piece;
			given += s.avail_in;
		}
		s.avail_out = sizeof packed - s.total_out < room ? sizeof packed - s.total_out : room;
		r = deflate(&s, given == n ? Z_FINISH : flush);
	} while ((r == Z_OK || r == Z_BUF_ERROR && given < n) && s.total_out < sizeof packed && ++turns < 5000);
	deflateEnd(&s);
	return s.total_out;
}

static int Unpack(u32 size, int bits, u32 piece, u32 room, int flush)
{
	z_stream s = {0};
	u32 given = 0;
	int r, idle = 0, turns = 0;
	s.zalloc = Random(2) ? Take : 0;
	s.zfree = Give; if (!s.zalloc) s.zfree = 0;
	if (inflateInit2_(&s, bits, "1.2.8", sizeof s))
		return -9;
	if (bits > 15 && Random(2)) {
		static gz_header head;
		static u8 extra[70000], name[5], comment[90]; /* less room than the field: 1.2.8 writes past it (CVE-2022-37434) */
		head.extra = extra, head.extra_max = sizeof extra, head.name = name, head.name_max = sizeof name, head.comment = comment, head.comm_max = sizeof comment;
		head.done = 0;
		((struct inflate_state *)s.state)->head = &head;
	}
	s.next_out = out;
	s.next_in = packed;
	do {
		if (!s.avail_in && given < size) {
			s.avail_in = size - given < piece ? size - given : piece;
			given += s.avail_in;
		}
		s.avail_out = sizeof out - s.total_out < room ? sizeof out - s.total_out : room;
		r = inflate(&s, flush);
		if (r == Z_BUF_ERROR && idle++ < 3)
			r = Z_OK;
	} while (r == Z_OK && s.total_out < sizeof out && ++turns < 5000);
	inflateEnd(&s);
	return r;
}

__declspec(dllexport) int Work(void)
{
	static const u32 sizes[] = {0, 1, 5, 300, 7000, 70000, 300000};
	static const int bits[] = {-15, 15, 9, 31, -9, 13, 40, -8};
	int i, k, good = 0;
	for (i = 0; i < 260; i++) {
		u32 n = sizes[i % 7], size;
		int b = bits[Random(40) ? Random(6) : 6 + Random(2)], b2;
		if (i > 60 && n == 300000 && i % 3)
			n = 20000;
		Fill(in, n, i % 6);
		size = Pack(n, i % 10, b, 1 + Random(9), Random(5), Random(3) ? 1 + Random(50000) : 1000000, Random(3) ? 7 + Random(40000) : 330000, Random(6));
		b2 = b > 0 && b < 16 && Random(2) ? b + 32 : b;
		good += Unpack(size, b2, Random(3) ? 1 + Random(9000) : 1000000, Random(3) ? 1 + Random(30000) : 300100, Random(3) ? Z_SYNC_FLUSH : Random(7)) == Z_STREAM_END;
		for (k = 0; k < 4 && size; k++) { /* damaged */
			packed[Random(size < 200 || k & 1 ? size : 200)] ^= 1 << Random(8);
			Unpack(size - Random(3) % size, b2, 1 + Random(9000), 1 + Random(30000), Random(7));
		}
	}
	for (i = 0; i < 8; i++) { /* calls that are refused */
		z_stream s = {0};
		s.zalloc = i & 1 ? Take : 0;
		s_fail = i;
		deflateInit2_(i ? &s : 0, i < 3 ? -1 : 12 - i, 8, 15, 8, 0, i == 2 ? "0" : "1.2.8", i == 3 ? 1 : sizeof s);
		s_fail = i;
		if (!deflateInit2_(&s, 6, i == 4 ? 7 : 8, 15 + (i == 5), i == 6 ? 0 : 8, i == 7 ? 9 : 0, "1.2.8", sizeof s)) {
			s.next_out = i & 1 ? packed : 0;
			deflate(&s, 9 * (i & 1));
			s.avail_in = 1;
			deflate(&s, 4);
			s.next_in = in, s.next_out = packed, s.avail_out = i & 2 ? 0 : 500;
			deflate(&s, 0), deflate(&s, 0), deflate(&s, 4), s.avail_in = 1, deflate(&s, 4), deflateEnd(&s);
		}
		deflateEnd(&s), deflate(&s, 0), deflateEnd(0), deflate(0, 0);
		memset(&s, 0, sizeof s);
		s.zalloc = i & 1 ? Take : 0;
		s_fail = i;
		inflateInit2_(i ? &s : 0, i == 1 ? 77 : i == 2 ? 3 : 15, i == 3 ? "x" : i == 4 ? 0 : "1.2.8", i == 5 ? 3 : sizeof s);
		s_fail = 1;
		s.zalloc = Take;
		inflateInit2_(&s, 15, "1.2.8", sizeof s);
		s_fail = 0;
		inflate(&s, 0), inflateEnd(&s), inflateEnd(&s), inflateEnd(0), inflate(0, 0);
	}
	return good;
}
