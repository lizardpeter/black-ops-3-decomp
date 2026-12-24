#include "lib/lz4.h"
#undef LZ4_compressBound
#include "work.h"
static char in[200000], packed[210000], out[200100], state[LZ4_STREAMSIZE + 16];
__declspec(dllexport) int Work(void)
{
	static const int sizes[] = {0, 1, 12, 13, 14, 80, 5000, 65546, 65547, 66000, 200000};
	int i, k, good = 0;
	for (i = 0; i < 600; i++) {
		int n = sizes[i % 11], size, room = Random(4) ? LZ4_compressBound(n) : Random(n + 20);
		if (n == 5000)
			n = Random(5000);
		Fill(in, n, i / 11 % 6);
		size = Random(2) ? LZ4_compress_default(in, packed, n, room) : LZ4_compress_fast_extState((void *)(((u64)state + 15) & ~15), in, packed, n, room, 1);
		good += LZ4_decompress_safe(packed, out, size, Random(3) ? sizeof out : n) == n;
		LZ4_decompress_safe(packed, out, size, Random(n + 1));
		LZ4_decompress_safe(packed, out, size, 0);
		for (k = 0; k < 6 && size > 1; k++) {
			packed[Random(k & 1 ? size : size < 40 ? size : 40)] ^= 1 << Random(8);
			LZ4_decompress_safe(packed, out, size - Random(3) % size, sizeof out);
		}
	}
	return good;
}
