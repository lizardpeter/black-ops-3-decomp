#include "work.h"
#include "xxhash.h"
static u8 in[5000];
__declspec(dllexport) int Work(void)
{
	u32 i;
	u64 sum = 0;
	Fill(in, sizeof in, 1);
	for (i = 0; i < 2000; i++) {
		u32 n = i < 200 ? i : Random(4900);
		sum += XXH32(in + Random(9), n, Random(3) ? Random(0) : 0);
		sum += XXH64(in + Random(9), n, (u64)Random(0) << 32 | Random(0));
	}
	return (int)(sum | 1);
}
