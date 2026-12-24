/* For the workloads: the same input every time. */
typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long long u64;
static u32 s_state = 1;
static u32 Random(u32 below)
{
	s_state ^= s_state << 13;
	s_state ^= s_state >> 17;
	s_state ^= s_state << 5;
	return below ? s_state % below : s_state;
}
/* kinds: 0 zeros, 1 noise, 2 words, 3 runs, 4 words with noise between, 5 few symbols */
static void Fill(u8 *out, u32 n, int kind)
{
	u32 i = 0, k, len;
	while (i < n) {
		switch (kind) {
		case 0: out[i++] = 0; break;
		case 1: out[i++] = Random(256); break;
		case 3: for (len = Random(300) + 1, k = Random(256); len-- && i < n;) out[i++] = k; break;
		case 5: out[i++] = "aab"[Random(3)] + (Random(40) == 0); break;
		default:
			if (kind == 4 && !Random(4)) {
				for (len = Random(60); len-- && i < n;) out[i++] = Random(256);
				break;
			}
			k = Random(200) * 7919;
			for (len = 3 + k % 13; len-- && i < n; k = k * 31 + 7) out[i++] = 32 + k % 90;
		}
	}
}
extern void FailAllocation(u64 n); /* runner.c: the nth from now, 0 for none */
/* The exe's loops made for a processor with AVX-512 (its __isa_available), where this one has it: five times of ten. */
static void Processor(int i)
{
	u32 a = 7, b, c = 0, d;
	u32 one = 1, unused, features = 0, saved = 0;
	__asm__ volatile("cpuid" : "+a"(one), "=b"(unused), "+c"(features), "=d"(d));
	if (features >> 27 & 1)
		__asm__ volatile("xgetbv" : "=a"(saved), "=d"(d) : "c"(0));
	__asm__ volatile("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
	*(int *)0x1430F3AC0ull = i / 5 & 1 && (saved & 0xE6) == 0xE6 && b >> 17 & 1 && b >> 31 ? 6 : 1;
}
extern const u8 *Input(u32 i, u32 *size); /* runner.c: the workload's files (cases.py), 0 after the last */
extern void Guard(void *buffer); /* runner.c: a crash is a longjmp to it, with 99 */
