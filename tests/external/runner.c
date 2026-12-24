/* Runs a library's functions in the original exe and compiled from external/ from the same state, natively.
 *
 *     runner <exe image> <library dll> <jobs> [seconds per function]
 *
 * Both files are mapped at their preferred addresses in this Linux process and their code runs as it is: x64 is x64, and
 * the Windows functions they import are the ones below. A workload (tests/external/work_*.c, in the DLL) uses the exe's
 * library as the game would. For one function at a time, every call of it is stopped at its entry:
 *   1. the exe's copy runs to its return, and every page it writes is kept;
 *   2. the pages are put back, and the compiled function runs from the same registers and memory;
 *   3. the return value and every byte written, but for the function's own stack frame, must be the same. A pointer
 *      into the DLL is the same as one into the exe when both lead to the same function, or to the same contents;
 *   4. the exe's result stands, and the workload goes on.
 * Meanwhile each basic block of the exe's copy that runs is noted: calls that agree say nothing about code that never ran.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;
#define WIN __attribute__((ms_abi))
#define PAGE 4096ull
#define NEAR 0x13FFF0000ull /* in reach of a 5-byte jump from the exe */
#define STACK 0x20000000ull
#define STACK_SIZE 0x800000ull
#define HEAP 0x30000000ull
#define HEAP_SIZE 0x10000000ull
#define TEB 0x1F000000ull

struct regs {
	u64 rax, rbx, rcx, rdx, rsi, rdi, rbp, rsp, r8, r9, r10, r11, r12, r13, r14, r15;
	u8 xmm[16][16];
} __attribute__((aligned(16)));
__attribute__((used)) static struct regs g_in, g_out;
__attribute__((used)) static u64 g_host_sp, g_ret, g_target;

/* ---- moving between the host and the guest ---- */
#define SAVE(r) "movq %rax," #r "(%rip)\n movq %rbx," #r "+8(%rip)\n movq %rcx," #r "+16(%rip)\n movq %rdx," #r "+24(%rip)\n" \
	"movq %rsi," #r "+32(%rip)\n movq %rdi," #r "+40(%rip)\n movq %rbp," #r "+48(%rip)\n movq %rsp," #r "+56(%rip)\n" \
	"movq %r8," #r "+64(%rip)\n movq %r9," #r "+72(%rip)\n movq %r10," #r "+80(%rip)\n movq %r11," #r "+88(%rip)\n" \
	"movq %r12," #r "+96(%rip)\n movq %r13," #r "+104(%rip)\n movq %r14," #r "+112(%rip)\n movq %r15," #r "+120(%rip)\n" \
	XS(0,r) XS(1,r) XS(2,r) XS(3,r) XS(4,r) XS(5,r) XS(6,r) XS(7,r) XS(8,r) XS(9,r) XS(10,r) XS(11,r) XS(12,r) XS(13,r) XS(14,r) XS(15,r)
#define XS(i, r) "movups %xmm" #i "," #r "+128+16*" #i "(%rip)\n"
#define XL(i, r) "movups " #r "+128+16*" #i "(%rip),%xmm" #i "\n"
#define LOAD(r) XL(0,r) XL(1,r) XL(2,r) XL(3,r) XL(4,r) XL(5,r) XL(6,r) XL(7,r) XL(8,r) XL(9,r) XL(10,r) XL(11,r) XL(12,r) XL(13,r) XL(14,r) XL(15,r) \
	"movq " #r "(%rip),%rax\n movq " #r "+8(%rip),%rbx\n movq " #r "+16(%rip),%rcx\n movq " #r "+24(%rip),%rdx\n" \
	"movq " #r "+32(%rip),%rsi\n movq " #r "+40(%rip),%rdi\n movq " #r "+48(%rip),%rbp\n movq " #r "+56(%rip),%rsp\n" \
	"movq " #r "+64(%rip),%r8\n movq " #r "+72(%rip),%r9\n movq " #r "+80(%rip),%r10\n movq " #r "+88(%rip),%r11\n" \
	"movq " #r "+96(%rip),%r12\n movq " #r "+104(%rip),%r13\n movq " #r "+112(%rip),%r14\n movq " #r "+120(%rip),%r15\n"

__attribute__((used)) uint64_t jumps[16]; /* the last buffers setjmp filled: each copy's own registers */
__attribute__((used)) uint32_t jumps_n;
void run_guest(void);  /* g_target with g_in; comes back when it returns to guest_done, with g_out */
void guest_done(void), hook_entry(void);
WIN int g_setjmp(u64 *b, void *frame);
WIN void jump(u64 *b, int v);
WIN void g_longjmp(u64 *b, int v);
__asm__(".text\n.globl run_guest\nrun_guest:\n push %rbx\n push %rbp\n push %r12\n push %r13\n push %r14\n push %r15\n"
        " pushq g_host_sp(%rip)\n movq %rsp, g_host_sp(%rip)\n" LOAD(g_in) " jmpq *g_target(%rip)\n"
        ".globl guest_done\nguest_done:\n" SAVE(g_out)
        " cld\n movq g_host_sp(%rip), %rsp\n popq g_host_sp(%rip)\n pop %r15\n pop %r14\n pop %r13\n pop %r12\n pop %rbp\n pop %rbx\n ret\n"
        ".globl hook_entry\nhook_entry:\n" SAVE(g_in)
        " cld\n movq g_host_sp(%rip), %rsp\n andq $-16, %rsp\n call on_hook\n" LOAD(g_out) " jmpq *g_ret(%rip)\n"
        ".globl g_setjmp\ng_setjmp:\n movl jumps_n(%rip),%eax\n incl jumps_n(%rip)\n andl $15,%eax\n leaq jumps(%rip),%r8\n movq %rcx,(%r8,%rax,8)\n movq %rbx,(%rcx)\n leaq 8(%rsp),%rax\n movq %rax,8(%rcx)\n movq %rbp,16(%rcx)\n movq %rsi,24(%rcx)\n"
        " movq %rdi,32(%rcx)\n movq %r12,40(%rcx)\n movq %r13,48(%rcx)\n movq %r14,56(%rcx)\n movq %r15,64(%rcx)\n movq (%rsp),%rax\n"
        " movq %rax,72(%rcx)\n movups %xmm6,80(%rcx)\n movups %xmm7,96(%rcx)\n movups %xmm8,112(%rcx)\n movups %xmm9,128(%rcx)\n"
        " movups %xmm10,144(%rcx)\n movups %xmm11,160(%rcx)\n movups %xmm12,176(%rcx)\n movups %xmm13,192(%rcx)\n movups %xmm14,208(%rcx)\n"
        " movups %xmm15,224(%rcx)\n xorl %eax,%eax\n ret\n"
        ".globl jump\njump:\n movl %edx,%eax\n testl %eax,%eax\n jnz 1f\n incl %eax\n1: movq (%rcx),%rbx\n movq 16(%rcx),%rbp\n"
        " movq 24(%rcx),%rsi\n movq 32(%rcx),%rdi\n movq 40(%rcx),%r12\n movq 48(%rcx),%r13\n movq 56(%rcx),%r14\n movq 64(%rcx),%r15\n"
        " movups 80(%rcx),%xmm6\n movups 96(%rcx),%xmm7\n movups 112(%rcx),%xmm8\n movups 128(%rcx),%xmm9\n movups 144(%rcx),%xmm10\n"
        " movups 160(%rcx),%xmm11\n movups 176(%rcx),%xmm12\n movups 192(%rcx),%xmm13\n movups 208(%rcx),%xmm14\n movups 224(%rcx),%xmm15\n"
        " movq 8(%rcx),%rsp\n jmpq *72(%rcx)\n");

/* A jump out of the function under test ends its run: where it goes and with what must be the same, and then it is made. */
static u64 under_test, escape_to, escape_value;
WIN void g_longjmp(u64 *b, int v)
{
	if (!under_test || b[1] <= under_test)
		jump(b, v);
	escape_to = (u64)b, escape_value = v;
	__asm__ volatile("jmp guest_done");
}

static void die(const char *format, ...) __attribute__((noreturn, format(printf, 1, 2)));
static void die(const char *format, ...)
{
	va_list a;
	va_start(a, format);
	vprintf(format, a);
	printf("\n");
	fflush(stdout);
	_exit(3);
}

/* ---- the C library: memory of its own, so that it goes back with everything else ---- */
struct heap { u64 at, spare[64], fail; };
#define H ((struct heap *)HEAP)

#define FREED (1ull << 55)
static WIN void *g_malloc(u64 n)
{
	int c = 4;
	u64 *p;
	if (H->fail && !--H->fail)
		return 0;
	while ((1ull << c) < n + 16)
		c++;
	if (c > 27)
		return 0;
	if (H->spare[c]) {
		p = (u64 *)H->spare[c];
		H->spare[c] = p[0];
	} else {
		if (H->at + (1ull << c) > HEAP + HEAP_SIZE)
			return 0;
		p = (u64 *)H->at;
		H->at += 1ull << c;
	}
	p[0] = c;
	p[1] = n | (u64)c << 56;
	memset(p + 2, 0xA5, n < 4096 ? n : 4096);
	return p + 2;
}
static WIN void g_FailAllocation(u64 n) { H->fail = n; } /* the workload asks: the nth from now; 0 for none */
static WIN const u8 *g_Input(u32 i, u32 *size);
static WIN void g_Guard(u64 *buffer);
static WIN void g_free(void *b)
{
	u64 *p = (u64 *)b - 2;
	if (!b)
		return;
	u64 c = p[0];
	if (c < 4 || c > 27)
		die("free of something else: %p", b);
	p[0] = H->spare[c];
	p[1] |= FREED;
	H->spare[c] = (u64)p;
}
static WIN void g_free_second(void *a, void *b) { g_free(b); }
static WIN void *g_calloc(u64 a, u64 b) { void *p = g_malloc(a * b); if (p) memset(p, 0, a * b); return p; }
static WIN void *g_realloc(void *b, u64 n)
{
	void *p = g_malloc(n);
	if (p && b)
		memcpy(p, b, (u32)((u64 *)b)[-1] < n ? (u32)((u64 *)b)[-1] : n);
	if (p)
		g_free(b);
	return p;
}
static WIN void *g_memcpy(void *d, const void *s, u64 n) { return memmove(d, s, n); }
static WIN void *g_memset(void *d, int v, u64 n) { return memset(d, v, n); }
static WIN int g_memcmp(const void *a, const void *b, u64 n) { int r = memcmp(a, b, n); return (r > 0) - (r < 0); }
static WIN void *g_memchr(const void *a, int c, u64 n) { return memchr(a, c, n); }
static WIN u64 g_strlen(const char *a) { return strlen(a); }
static WIN int g_strcmp(const char *a, const char *b) { int r = strcmp(a, b); return (r > 0) - (r < 0); }
static WIN int g_strncmp(const char *a, const char *b, u64 n) { int r = strncmp(a, b, n); return (r > 0) - (r < 0); }
static WIN char *g_strchr(const char *a, int c) { return strchr(a, c); }
static WIN char *g_strrchr(const char *a, int c) { return strrchr(a, c); }
static WIN char *g_strstr(const char *a, const char *b) { return strstr(a, b); }
static WIN char *g_strncpy(char *d, const char *s, u64 n) { return strncpy(d, s, n); }
static WIN char *g_strcpy(char *d, const char *s) { return strcpy(d, s); }
static WIN char *g_strcat(char *d, const char *s) { return strcat(d, s); }
static WIN char *g_strdup(const char *s) { char *p = g_malloc(strlen(s) + 1); return p ? strcpy(p, s) : 0; }
static WIN char *g_strerror(int e) { return ""; }
static WIN double g_fmod(double x, double y) { return fmod(x, y); }
static WIN int g_atoi(const char *s) { return atoi(s); }
static WIN int g_strtol(const char *s, char **e, int b) { return (int)strtol(s, e, b); }
static WIN long long g_strtoll(const char *s, char **e, int b) { errno = 0; long long r = strtoll(s, e, b); if (errno) *(int *)(HEAP + 1024) = 34; return r; }
static WIN double g_strtod(const char *s, char **e) { errno = 0; double r = strtod(s, e); if (errno) *(int *)(HEAP + 1024) = 34; return r; }
static WIN int *g_errno(void) { return (int *)(HEAP + 1024); }
static WIN void *g_localeconv(void) { return (void *)(HEAP + 1040); }
static WIN int g_isdigit(int c) { return c >= '0' && c <= '9'; }
static WIN int g_isxdigit(int c) { return g_isdigit(c) || (c | 32) >= 'a' && (c | 32) <= 'f'; }
static WIN int g_isspace(int c) { return c == ' ' || c >= 9 && c <= 13; }
static WIN int g_isalnum(int c) { return g_isdigit(c) || (c | 32) >= 'a' && (c | 32) <= 'z'; }
static WIN int g_isupper(int c) { return c >= 'A' && c <= 'Z'; }
static WIN int g_toupper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static WIN int g_tolower(int c) { return g_isupper(c) ? c + 32 : c; }
static WIN int g_rand(void) { u32 *s = (u32 *)(HEAP + 1032); *s = *s * 214013 + 2531011; return *s >> 16 & 0x7FFF; }
static WIN void g_srand(u32 v) { *(u32 *)(HEAP + 1032) = v; }
static WIN int g_clock(void) { return 12345; }
static WIN long long g_time(long long *t) { if (t) *t = 1450000000; return 1450000000; }
static WIN void *g_iob(u32 i) { return (void *)(u64)(i + 1); }
static WIN void *g_none(void) { return 0; }
static WIN void g_nothing(void) {}
#define MATH(f) static WIN double g_##f(double x) { return f(x); }
MATH(log) MATH(exp) MATH(floor) MATH(ceil) MATH(sqrt) MATH(sin) MATH(cos) MATH(atan) MATH(fabs)
static WIN double g_frexp(double x, int *e) { return frexp(x, e); }
static WIN double g_ldexp(double x, int e) { return ldexp(x, e); }
static WIN long g_lround(double x) { return lround(x); }
static WIN double g_pow(double x, double y) { return pow(x, y); }
typedef WIN int (*compare_t)(const void *, const void *);
static WIN void g_qsort(void *base, u64 n, u64 size, compare_t f)
{ /* the order of equal elements is the CRT's business: insertion sort, the same for both */
	u8 *b = base, t[512];
	for (u64 i = 1; i < n; i++)
		for (u64 j = i; j && f(b + (j - 1) * size, b + j * size) > 0; j--) {
			memcpy(t, b + j * size, size);
			memcpy(b + j * size, b + (j - 1) * size, size);
			memcpy(b + (j - 1) * size, t, size);
		}
}

static int format(char *out, u64 size, const char *f, u64 *a)
{
	char one[600], spec[32];
	u64 n = 0;
	for (; *f; f++) {
		int k = 0, wide = 0, len;
		if (*f != '%' || f[1] == '%') {
			if (*f == '%')
				f++;
			one[0] = *f;
			len = 1;
		} else {
			spec[k++] = *f++;
			while (strchr("-+ #0123456789.*", *f) && *f)
				if (*f == '*')
					k += sprintf(spec + k, "%d", (int)*a++), f++;
				else
					spec[k++] = *f++;
			if (!strncmp(f, "I64", 3))
				wide = 1, f += 3;
			while (*f == 'l' || *f == 'h' || *f == 'z')
				wide |= f[0] == 'l' && f[1] == 'l' || *f == 'z', f++;
			if (strchr("eEfgG", *f)) {
				spec[k++] = *f;
				spec[k] = 0;
				len = snprintf(one, sizeof one, spec, *(double *)a++);
			} else if (*f == 's') {
				spec[k++] = 's';
				spec[k] = 0;
				len = snprintf(one, sizeof one, spec, (char *)*a++);
			} else if (*f == 'c') {
				one[0] = (char)*a++;
				len = 1;
			} else if (*f == 'p') {
				len = snprintf(one, sizeof one, "%016lX", *a++);
			} else {
				spec[k++] = 'l';
				spec[k++] = *f;
				spec[k] = 0;
				u64 v = *a++;
				len = snprintf(one, sizeof one, spec, wide ? v : *f == 'd' || *f == 'i' ? (u64)(int64_t)(int)v : (u64)(u32)v);
			}
		}
		for (int i = 0; i < len; i++, n++)
			if (n + 1 < size)
				out[n] = one[i];
	}
	if (size)
		out[n < size ? n : size - 1] = 0;
	return (int)n;
}
static WIN int g_vsprintf(u64 options, char *out, u64 size, const char *f, void *locale, u64 *a) { return format(out, size, f, a); }
static WIN int g_vsnprintf(char *out, u64 size, const char *f, u64 *a)
{ /* Microsoft's _vsnprintf: no end when it doesn't fit */
	static char t[1 << 16];
	int n = format(t, sizeof t, f, a);
	memcpy(out, t, n < size ? n + 1 : size);
	return n > size ? -1 : n;
}
static WIN int g_snprintf(char *out, u64 size, const char *f, u64 b, u64 c, u64 d, u64 e, u64 g) { u64 v[] = {b, c, d, e, g}; return g_vsnprintf(out, size, f, v); }
static WIN int g_sprintf(char *out, const char *f, u64 a, u64 b, u64 c, u64 d, u64 e, u64 g, u64 h, u64 i) { u64 v[] = {a, b, c, d, e, g, h, i}; return format(out, 1 << 20, f, v); }

static const struct { const char *name; void *fn; } CRT[] = {
#define F(n) {#n, g_##n}
	F(malloc), F(FailAllocation), F(Input), F(Guard), F(free), F(free_second), F(calloc), F(realloc), F(memcpy), {"memmove", g_memcpy}, F(memset), F(memcmp), F(memchr), F(strlen), F(strcmp), F(strncmp),
	F(strchr), F(strrchr), F(strstr), F(strncpy), F(strcpy), F(strcat), F(strdup), F(strerror), F(fmod), F(atoi), {"atol", g_atoi}, F(strtol), {"strtoul", g_strtol}, {"_strtoi64", g_strtoll}, {"strtoll", g_strtoll}, F(strtod), {"_errno", g_errno},
	F(localeconv), F(isdigit), F(isxdigit), F(isspace), F(isalnum), F(isupper), F(toupper), F(tolower), F(rand), F(srand), F(clock),
	{"_time64", g_time}, {"time", g_time}, F(log), F(exp), F(floor), F(ceil), F(sqrt), F(sin), F(cos), F(atan), F(fabs), F(pow), F(frexp), F(ldexp), F(lround), F(qsort), F(sprintf),
	{"__stdio_common_vsprintf", g_vsprintf}, {"_vsnprintf", g_vsnprintf}, {"vsnprintf", g_vsnprintf}, {"_snprintf", g_snprintf}, {"snprintf", g_snprintf}, {"__intrinsic_setjmp", g_setjmp}, {"longjmp", g_longjmp}, {"getenv", g_none}, {"fopen", g_none}, {"__acrt_iob_func", g_iob}, {"fprintf", g_none}, {"printf", g_none}, {"fputc", g_none},
	{"InitializeCriticalSection", g_nothing}, {"EnterCriticalSection", g_nothing}, {"LeaveCriticalSection", g_nothing}, {"DeleteCriticalSection", g_nothing},
};
static const char *phase;
static WIN void g_missing(const char *name) { die("%s calls %s, which runner.c doesn't have", phase, name); }
static u64 crt(const char *name)
{
	for (unsigned i = 0; i < sizeof CRT / sizeof *CRT; i++)
		if (!strcmp(CRT[i].name, name))
			return (u64)CRT[i].fn;
	return 0;
}

/* ---- the job, from run.py ---- */
struct pair { u64 dll, exe; };
struct shared { u64 dll, exe, size; };
static struct {
	u64 exe, dll, size, arg_value[10];
	int ret, args, arg_set[10], nblocks;
	u64 *blocks;
	char name[96];
} J;
static struct pair *functions;
static struct shared *shared;
static u64 *symbols; /* the DLL's, in order: a table ends where the next begins */
static int nfunctions, nshared, nsymbols, exe_callees;
static u64 dll_lo, dll_hi, dll_data_lo, exe_lo, exe_hi, exe_data_lo, limit_ns = 4000000000ull;
static u8 *block_byte, *block_seen;

/* ---- pages written ---- */
struct region { u64 lo, hi; } R[5];
static int nregions;
struct page { u64 at; u8 *was, *made; };
struct run { struct page *p; int n, cap; };
static struct run runs[2], *tracking;
static u8 *pool;
static u64 pool_at, pool_size = 1ull << 32;
static const char *phase = "workload";
static int calls, in_check;

static u64 now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ull + t.tv_nsec; }
static void protect(int prot)
{
	for (int i = 0; i < nregions; i++)
		mprotect((void *)R[i].lo, R[i].hi - R[i].lo, prot);
}
static u8 *keep(u64 at)
{
	u8 *p = pool + pool_at;
	pool_at += PAGE;
	if (pool_at > pool_size)
		_exit(4);
	memcpy(p, (void *)at, PAGE);
	return p;
}
/* Where the workload goes on when the library crashes on damaged input, as the exe's does; both copies must. */
static u64 guard;
static WIN void g_Guard(u64 *buffer) { guard = (u64)buffer; }
static void on_fault(int sig, siginfo_t *info, void *context)
{
	ucontext_t *c = context;
	u64 at = (u64)info->si_addr, rip = c->uc_mcontext.gregs[REG_RIP];
	if (sig == SIGTRAP) {
		for (int i = 0; i < J.nblocks; i++)
			if (J.blocks[i] == rip - 1) {
				*(u8 *)(rip - 1) = block_byte[i];
				block_seen[i] = 1;
				c->uc_mcontext.gregs[REG_RIP] = rip - 1;
				return;
			}
	}
	if (sig == SIGSEGV && tracking && c->uc_mcontext.gregs[REG_ERR] & 2)
		for (int i = 0; i < nregions; i++)
			if (at >= R[i].lo && at < R[i].hi) {
				struct run *r = tracking;
				at &= ~(PAGE - 1);
				for (int k = r->n - 1; k >= 0 && k > r->n - 4; k--)
					if (r->p[k].at == at)
						goto crash;
				if (r->n == r->cap)
					_exit(4);
				r->p[r->n].at = at;
				r->p[r->n++].was = keep(at);
				mprotect((void *)at, PAGE, PROT_READ | PROT_WRITE);
				return;
			}
crash:
	if (guard && sig != SIGALRM && strcmp(phase, "comparing")) {
		c->uc_mcontext.gregs[REG_RIP] = (u64)g_longjmp;
		c->uc_mcontext.gregs[REG_RCX] = guard;
		c->uc_mcontext.gregs[REG_RDX] = 99;
		c->uc_mcontext.gregs[REG_RSP] = (c->uc_mcontext.gregs[REG_RSP] & ~15) - 264;
		c->uc_mcontext.gregs[REG_EFL] &= ~0x400;
		return;
	}
	const char *in = rip >= dll_lo && rip < dll_hi ? "the dll" : rip >= exe_lo && rip < exe_hi ? "the exe" : "the host";
	char line[256];
	int n = snprintf(line, sizeof line, "crash signal %d in %s of %s at %lx (%s), address %lx, call %d\n", sig, phase, J.name, rip, in, (u64)info->si_addr, calls);
	n = write(1, line, n);
	if (getenv("T7_STACK")) /* what may be return addresses */
		for (u64 *p = (u64 *)c->uc_mcontext.gregs[REG_RSP], *end = p + 300; p < end && (u64)p >= STACK && (u64)p < STACK + STACK_SIZE - 8; p++)
			if (*p > exe_lo && *p < exe_data_lo || *p > dll_lo && *p < dll_data_lo) {
				n = snprintf(line, sizeof line, "  %lx\n", *p);
				n = write(1, line, n);
			}
	_exit(3);
}

/* ---- comparing ---- */
static u64 resolve(u64 v)
{
	for (int i = 0; i < nfunctions; i++)
		if (functions[i].dll == v)
			return functions[i].exe;
	for (int i = 0; i < nshared; i++)
		if (v >= shared[i].dll && v < shared[i].dll + shared[i].size)
			return shared[i].exe + v - shared[i].dll;
	return v;
}
static struct pair learned[256];
static int nlearned;
static int exe_known(u64 v) { for (int i = 0; i < nfunctions; i++) if (functions[i].exe == v) return 1; return 0; }
static int dll_known(u64 v) { for (int i = 0; i < nfunctions; i++) if (functions[i].dll == v) return 1; return 0; }
static int is_symbol(u64 v) { for (int i = 0; i < nsymbols; i++) if (symbols[i] == v) return 1; return 0; }
static int in_dll(u64 v) { return v >= dll_lo && v < dll_hi; }
static int in_exe(u64 v) { return v >= exe_lo && v < exe_hi; }
static int same_pointer(u64 exe, u64 dll, int depth)
{
	if (exe == dll || resolve(dll) == exe)
		return 1;
	if (in_dll(dll) && dll < dll_data_lo && is_symbol(dll) && exe >= exe_lo && exe < exe_data_lo && !exe_known(exe) && !dll_known(dll)) {
		/* a function records/names.tsv hasn't: where the compiled one points to it, so does the exe's */
		for (int i = 0; i < nlearned; i++)
			if (learned[i].dll == dll || learned[i].exe == exe)
				return learned[i].dll == dll && learned[i].exe == exe;
		if (nlearned < 256 && *(u8 *)exe != 0) {
			learned[nlearned++] = (struct pair){dll, exe};
			return 1;
		}
	}
	if (!in_dll(dll) || !in_exe(exe) || depth > 6)
		return 0;
	const u8 *a = (u8 *)exe, *b = (u8 *)dll; /* tables and texts: the same contents */
	int lo = 0, hi = nsymbols, size = 64;
	while (lo < hi) {
		int mid = (lo + hi) / 2;
		if (symbols[mid] <= dll)
			lo = mid + 1;
		else
			hi = mid;
	}
	if (lo < nsymbols && symbols[lo] - dll <= size) {
		size = symbols[lo] - dll;
		for (int pad = 0; pad < 15 && size > 8 && !b[size - 1]; pad++) /* up to where the next one is aligned */
			size--;
		size = size + 7 & ~7;
	}
	for (int i = 0; i < size; i++) {
		if (a[i] == b[i]) {
			if (!a[i] && i >= 3 && a[0] >= 32 && a[1] >= 32)
				return 1; /* a text's end */
			continue;
		}
		u64 x, y, k = i & ~7;
		if (k + 8 > size)
			return 0;
		memcpy(&x, a + k, 8);
		memcpy(&y, b + k, 8);
		if (!same_pointer(x, y, depth + 1))
			return 0;
		i = k + 7;
	}
	return 1;
}
static u8 *value(struct run *r, u64 page, int made)
{
	for (int i = 0; i < r->n; i++)
		if (r->p[i].at == page)
			return made ? r->p[i].made : r->p[i].was;
	return 0;
}
static int big_numbers; /* the library's are libtommath's */
static u64 peek(int which, u64 at)
{
	u8 *p = value(&runs[which], at & ~(PAGE - 1ull), 1);
	if (!p)
		p = value(&runs[!which], at & ~(PAGE - 1ull), 0);
	return *(u64 *)(p ? p + (at & PAGE - 1) : (u8 *)at);
}
/* Whether nothing can read this of the heap any more: a freed block, a big number's padding, or its digits after its last, which keep
 * what an array on the stack had there. */
static int dead(int which, u64 at, u64 sp)
{
	u64 b = HEAP + 4096, end = peek(which, HEAP), size = 0;
	if (big_numbers && (u32)peek(0, at) == (u32)peek(1, at) && (u32)peek(0, at) < 2) { /* a number's padding, after its sign */
		u64 counts = peek(which, at - 8), digits = peek(which, at + 8);
		if (digits >= b && digits < end && !(digits & 15) && (u32)counts <= counts >> 32 && counts >> 32 && counts >> 52 == 0)
			return 1;
	}
	if (at < b || at >= end)
		return 0;
	for (; b < end; b += size) {
		size = 1ull << (peek(which, b + 8) >> 56);
		if (at < b + size)
			break;
	}
	if (peek(which, b + 8) & FREED)
		return 1;
	if (!big_numbers || at < b + 16)
		return 0;
	int owners = 0;
	for (int in_heap = 0; in_heap < 2; in_heap++)
		for (u64 x = in_heap ? HEAP + 4096 : sp & ~7ull; x < (in_heap ? end : STACK + STACK_SIZE); x += 8)
			if (peek(which, x) == b + 16) {
				u64 counts = peek(which, x - 16), used = (u32)counts, room = counts >> 32, past = b + 16 + used * 4;
				if (used > room || room * 4 > (u32)peek(which, b + 8) || at + 4 < past || at < past && (u32)peek(0, at) != (u32)peek(1, at))
					return 0;
				owners++;
			}
	return owners > 0;
}
static u32 huffman_tables; /* where a libjpeg decompressor (the first argument) points to its eight tables; get_dht copies all 256
                            * values, and what's after the last is from the stack */
static int unused_values(u64 decompressor, u64 at)
{
	for (int i = 0; huffman_tables && i < 8; i++) {
		u64 table = peek(0, decompressor + huffman_tables + 8 * i), count = 0;
		if (table < HEAP || at + 8 <= table || at >= table + 0x118 || peek(1, decompressor + huffman_tables + 8 * i) != table)
			continue;
		for (int k = 1; k <= 16; k++)
			count += (u8)(peek(0, table + (k & ~7)) >> 8 * (k & 7));
		for (int k = 0; k < 8; k++)
			if ((peek(0, at) ^ peek(1, at)) >> 8 * k & 0xFF && (at + k < table + 17 + count || at + k >= table + 273))
				return 0;
		return 1;
	}
	return 0;
}
static void start(struct run *r)
{
	r->n = 0;
	protect(PROT_READ);
	tracking = r;
}
static void stop(struct run *r)
{
	tracking = 0;
	protect(PROT_READ | PROT_WRITE);
	for (int i = 0; i < r->n; i++) {
		r->p[i].made = keep(r->p[i].at);
		memcpy((void *)r->p[i].at, r->p[i].was, PAGE);
	}
}
static void hook(int on)
{
	static u8 was[5];
	u8 *p = (u8 *)J.exe;
	if (on) {
		memcpy(was, p, 5);
		p[0] = 0xE9;
		*(int *)(p + 1) = (int)(NEAR - (J.exe + 5));
	} else
		memcpy(p, was, 5);
}
static void blocks(int on)
{
	for (int i = 0; i < J.nblocks; i++)
		if (!block_seen[i]) {
			if (on)
				block_byte[i] = *(u8 *)J.blocks[i], *(u8 *)J.blocks[i] = 0xCC;
			else
				*(u8 *)J.blocks[i] = block_byte[i];
		}
}
static void callees(int on)
{ /* the dll's other functions go on in the exe's */
	static u8 (*was)[14];
	if (!was)
		was = malloc(14 * nfunctions);
	for (int i = 0; i < nfunctions; i++) {
		u8 *p = (u8 *)functions[i].dll;
		if (functions[i].dll == J.dll)
			continue;
		if (on) {
			memcpy(was[i], p, 14);
			memcpy(p, "\xFF\x25\0\0\0\0", 6);
			memcpy(p + 6, &functions[i].exe, 8);
		} else
			memcpy(p, was[i], 14);
	}
}

static int report_done;
static void report(void)
{
	int seen = 0;
	for (int i = 0; i < J.nblocks; i++)
		seen += block_seen[i];
	if (!report_done++)
		printf("same %d calls, %d of %d blocks\n", calls, seen, J.nblocks);
	for (int i = 0; i < nlearned; i++)
		printf("learned %lx %lx\n", learned[i].dll, learned[i].exe);
	if (getenv("T7_BLOCKS"))
		for (int i = 0; i < J.nblocks; i++)
			if (!block_seen[i])
				printf("  not run: %lx\n", J.blocks[i]);
	fflush(stdout);
}
static u64 spent;
/* What a function reads before writing it (padding, an array's end) is the same for both. */
static void clear_stack(u64 sp) { u64 from = sp - 0x8000 > STACK ? sp - 0x8000 : STACK; memset((void *)from, 0, sp - from); }

static void escape(void)
{
	if (!escape_to)
		return;
	g_out.rcx = escape_to, g_out.rdx = escape_value;
	g_ret = (u64)jump;
}

__attribute__((used)) void on_hook(void)
{
	struct regs in = g_in, a, b;
	u64 sp = in.rsp, began = now();
	g_ret = *(u64 *)sp;
	hook(0);
	if (spent > limit_ns) { /* enough: the rest of the workload runs without */
		report();
		_exit(0);
	}
	static u64 seen, dice = 88172645463325252ull;
	seen++;
	dice ^= dice << 13, dice ^= dice >> 7, dice ^= dice << 17;
	if (dice % (1 + seen / (100 + limit_ns / 5700000))) { /* fewer and fewer of a function called all the time, to the workload's end */
		*(u64 *)sp = (u64)guest_done;
		phase = "the exe's copy, not compared";
		g_target = J.exe;
		under_test = sp, escape_to = 0;
		run_guest();
		under_test = 0;
		*(u64 *)sp = g_ret;
		g_out.rsp = sp + 8;
		escape();
		hook(1);
		phase = "workload";
		return;
	}
	calls++;
	pool_at = 0;
	/* 1: the exe's */
	*(u64 *)sp = (u64)guest_done;
	blocks(1);
	phase = "the exe's copy";
	clear_stack(sp);
	start(&runs[0]);
	g_target = J.exe;
	under_test = sp, escape_to = 0;
	run_guest();
	u64 to = escape_to, with = escape_value;
	a = g_out;
	stop(&runs[0]);
	blocks(0);
	/* 2: the compiled one */
	if (exe_callees)
		callees(1);
	for (int i = 0; i < nshared; i++)
		memcpy((void *)shared[i].dll, (void *)shared[i].exe, shared[i].size);
	g_in = in;
	for (int i = 0; i < 10; i++) /* what the exe's callers don't pass, the compiler having fixed it */
		if (J.arg_set[i]) {
			u64 *r[] = {&g_in.rcx, &g_in.rdx, &g_in.r8, &g_in.r9};
			if (i < 4)
				*r[i] = J.arg_value[i];
			else
				*(u64 *)(sp + 8 + 8 * i) = J.arg_value[i];
		}
	*(u64 *)sp = (u64)guest_done;
	phase = "the compiled copy";
	clear_stack(sp);
	start(&runs[1]);
	g_target = J.dll;
	escape_to = 0;
	run_guest();
	under_test = 0;
	b = g_out;
	for (int i = 0; i < nshared; i++) /* what it wrote to its own */
		if (memcmp((void *)shared[i].dll, (void *)shared[i].exe, shared[i].size))
			memcpy((void *)shared[i].exe, (void *)shared[i].dll, shared[i].size);
	stop(&runs[1]);
	if (exe_callees)
		callees(0);
	/* 3 */
	phase = "comparing";
	if (to != escape_to || to && with != escape_value) {
		printf("differs in how it ends, call %d: exe %s, compiled %s\n", calls, to ? "jumps out" : "returns", escape_to ? "jumps out" : "returns");
		fflush(stdout);
		_exit(2);
	}
	u64 mask = to || J.ret == 0 ? 0 : J.ret == 1 ? 0xFF : J.ret == 2 ? 0xFFFF : J.ret == 4 ? 0xFFFFFFFF : ~0ull;
	if (J.ret <= 8 && (a.rax ^ b.rax) & mask && !(J.ret == 8 && same_pointer(a.rax, b.rax, 0))) {
		printf("differs in the return value, call %d: exe %lx, compiled %lx\n", calls, a.rax & mask, b.rax & mask);
		fflush(stdout);
		_exit(2);
	}
	if (!to && J.ret > 8 && memcmp(a.xmm[0], b.xmm[0], J.ret - 100)) {
		printf("differs in the returned number, call %d\n", calls);
		fflush(stdout);
		_exit(2);
	}
	for (int which = 0; which < 2; which++)
		for (int i = 0; i < runs[which].n; i++) {
			struct page *p = &runs[which].p[i];
			u8 *other = value(&runs[!which], p->at, 1), *x = which ? other : p->made, *y = which ? p->made : other;
			if (which && other)
				continue;
			if (!x)
				x = p->was;
			if (!y)
				y = p->was;
			if (!memcmp(x, y, PAGE))
				continue;
			if (p->at >= dll_lo && p->at < dll_hi) { /* a global of the compiled library's: what it has of the exe's is in `shared` */
				for (u64 k = 0; k < PAGE; k += 8)
					if (which && memcmp(x + k, y + k, 8) && resolve(p->at + k) == p->at + k) {
						printf("writes a global of its own at %lx, call %d\n", p->at + k, calls);
						fflush(stdout);
						_exit(2);
					}
				continue;
			}
			for (u64 k = 0; k < PAGE; k += 8) {
				u64 at = p->at + k, v, w;
				memcpy(&v, x + k, 8);
				memcpy(&w, y + k, 8);
				if (v == w || at >= STACK && at < sp + 8 + 8 * (J.args < 4 ? 4 : J.args) || same_pointer(v, w, 0))
					continue;
				int buffer = 0;
				for (int j = 0; j < 16; j++)
					buffer |= at >= jumps[j] && at < jumps[j] + 256;
				if (buffer)
					continue;
				if (dead(0, at, sp) && dead(1, at, sp) || unused_values(in.rcx, at))
					continue;
				if (v >= STACK && v < sp && w >= STACK && w < sp)
					continue; /* into frames that are gone */
				if (at >= STACK + STACK_SIZE - 64 && at < STACK + STACK_SIZE)
					continue;
				printf("differs at %lx (%s%+ld), call %d: exe %lx, compiled %lx, before %lx; arguments %lx %lx %lx %lx\n", at,
				       at >= STACK && at < STACK + STACK_SIZE ? "stack" : at >= HEAP && at < HEAP + HEAP_SIZE ? "heap" : "exe",
				       at >= STACK && at < STACK + STACK_SIZE ? (long)(at - sp) : at >= HEAP && at < HEAP + HEAP_SIZE ? (long)(at - in.rcx) : 0,
				       calls, v, w, *(u64 *)(p->was + k), in.rcx, in.rdx, in.r8, in.r9);
				fflush(stdout);
				_exit(2);
			}
		}
	/* 4 */
	for (int i = 0; i < runs[0].n; i++)
		memcpy((void *)runs[0].p[i].at, runs[0].p[i].made, PAGE);
	*(u64 *)sp = g_ret;
	g_out = a;
	g_out.rsp = sp + 8;
	escape();
	hook(1);
	phase = "workload";
	spent += now() - began;
}

/* ---- loading ---- */
#define INPUT 0x28000000ull /* files for the workload, read-only */
static struct { u64 at, size; } inputs[64];
static int ninputs;
static u64 input_end = INPUT;
static u8 *read_file(const char *path, u64 *size);
static void add_input(const char *path)
{
	u64 size;
	u8 *b = read_file(path, &size);
	u64 room = (size + PAGE - 1) / PAGE * PAGE;
	if (ninputs == 64 || mmap((void *)input_end, room, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != (void *)input_end)
		die("%s: no room", path);
	memcpy((void *)input_end, b, size);
	mprotect((void *)input_end, room, PROT_READ);
	inputs[ninputs].at = input_end, inputs[ninputs++].size = size;
	input_end += room + PAGE;
	free(b);
}
static WIN const u8 *g_Input(u32 i, u32 *size) { if (i >= ninputs) return 0; *size = inputs[i].size; return (u8 *)inputs[i].at; }
static u8 *read_file(const char *path, u64 *size)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		die("%s: not there", path);
	fseek(f, 0, SEEK_END);
	*size = ftell(f);
	rewind(f);
	u8 *b = malloc(*size);
	if (fread(b, 1, *size, f) != *size)
		die("%s: can't be read", path);
	fclose(f);
	return b;
}
static void load(const char *path, u64 *lo, u64 *hi, u64 *data)
{
	u64 size;
	u8 *b = read_file(path, &size), *pe = b + *(u32 *)(b + 0x3C);
	u64 base = *(u64 *)(pe + 0x30), image = *(u32 *)(pe + 0x50);
	if (mmap((void *)base, image, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE | MAP_NORESERVE, -1, 0) != (void *)base)
		die("%s: its address is taken", path);
	u8 *s = pe + 24 + *(uint16_t *)(pe + 20);
	*lo = base;
	*hi = base + image;
	*data = 0;
	for (int i = 0; i < *(uint16_t *)(pe + 6); i++, s += 40) {
		u32 vs = *(u32 *)(s + 8), rva = *(u32 *)(s + 12), raw = *(u32 *)(s + 16), off = *(u32 *)(s + 20);
		memcpy((void *)(base + rva), b + off, raw < vs ? raw : vs);
		if (*(u32 *)(s + 36) & 0x80000000 && !*data)
			*data = base + rva; /* the first section that is written to */
	}
	free(b);
}

int main(int argc, char **argv)
{
	if (argc < 4)
		return 1;
	load(argv[1], &exe_lo, &exe_hi, &exe_data_lo);
	load(argv[2], &dll_lo, &dll_hi, &dll_data_lo);
	if (argc > 4)
		limit_ns = (u64)(atof(argv[4]) * 1e9);
	mmap((void *)STACK, STACK_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED | MAP_NORESERVE, -1, 0);
	mmap((void *)HEAP, HEAP_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED | MAP_NORESERVE, -1, 0);
	mmap((void *)TEB, 0x4000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
	mmap((void *)NEAR, PAGE, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
	memcpy((void *)NEAR, "\xFF\x25\0\0\0\0", 6);
	*(u64 *)(NEAR + 6) = (u64)hook_entry;
	*(u64 *)(TEB + 0x30) = TEB;
	*(u64 *)(TEB + 0x58) = TEB + 0x1000;
	for (int i = 0; i < 64; i++)
		*(u64 *)(TEB + 0x1000 + 8 * i) = TEB + 0x2000;
	syscall(SYS_arch_prctl, 0x1001 /* ARCH_SET_GS */, TEB);
	H->at = HEAP + 4096;
	strcpy((char *)HEAP + 1200, ".");
	*(u64 *)(HEAP + 1040) = HEAP + 1200;
	pool = mmap(0, pool_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	for (int i = 0; i < 2; i++)
		runs[i].cap = 1 << 18, runs[i].p = mmap(0, sizeof(struct page) << 18, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	R[nregions++] = (struct region){exe_data_lo, exe_hi};
	if (dll_data_lo)
		R[nregions++] = (struct region){dll_data_lo, dll_hi};
	R[nregions++] = (struct region){STACK, STACK + STACK_SIZE};
	R[nregions++] = (struct region){HEAP, HEAP + HEAP_SIZE};
	stack_t alt = {.ss_sp = malloc(1 << 16), .ss_size = 1 << 16};
	sigaltstack(&alt, 0);
	struct sigaction sa = {.sa_sigaction = on_fault, .sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER};
	sigaction(SIGSEGV, &sa, 0);
	sigaction(SIGBUS, &sa, 0);
	sigaction(SIGILL, &sa, 0);
	sigaction(SIGFPE, &sa, 0);
	sigaction(SIGTRAP, &sa, 0);
	sigaction(SIGALRM, &sa, 0); /* says where it was */

	/* jobs: import <slot> <name> | replace <exe function> <name> | function <dll> <exe> | shared <dll> <exe> <size> | symbol <dll> | work <dll> |
	   job <name> <exe> <dll> <ret> <arguments> <exe callees> [n=value ...] ; <blocks> */
	FILE *f = fopen(argv[3], "r");
	static char line[1 << 20], name[256];
	u64 work = 0, agreed = 0;
	u8 *stubs = mmap(0, 1 << 20, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	functions = calloc(1 << 16, sizeof *functions);
	shared = calloc(1 << 8, sizeof *shared);
	symbols = calloc(1 << 17, 8);
	while (fgets(line, sizeof line, f)) {
		u64 a, b, c;
		if (sscanf(line, "import %lx %255s", &a, name) == 2) {
			u64 at = crt(name);
			if (!at) { /* one that says which it is */
				u8 *p = stubs;
				stubs += 32;
				at = (u64)p;
				memcpy(p, "\x48\xB9........\x48\xB8........\xFF\xE0", 22);
				*(u64 *)(p + 2) = (u64)strdup(name);
				*(u64 *)(p + 12) = (u64)g_missing;
			}
			*(u64 *)a = at;
		} else if (sscanf(line, "replace %lx %255s", &a, name) == 2) {
			memcpy((void *)a, "\xFF\x25\0\0\0\0", 6);
			*(u64 *)(a + 6) = crt(name);
		} else if (sscanf(line, "function %lx %lx", &a, &b) == 2)
			functions[nfunctions++] = (struct pair){a, b};
		else if (sscanf(line, "shared %lx %lx %lx", &a, &b, &c) == 3)
			shared[nshared++] = (struct shared){a, b, c};
		else if (!strcmp(line, "big numbers\n"))
			big_numbers = 1;
		else if (sscanf(line, "huffman tables %x", &huffman_tables) == 1)
			;
		else if (sscanf(line, "input %255s", name) == 1)
			add_input(name);
		else if (sscanf(line, "symbol %lx", &a) == 1)
			symbols[nsymbols++] = a;
		else if (sscanf(line, "work %lx", &a) == 1)
			work = a;
		else if (!strncmp(line, "job ", 4)) {
			char *semi = strchr(line, ';'), *p;
			memset(&J, 0, sizeof J);
			sscanf(line, "job %95s %lx %lx %d %d %d", J.name, &J.exe, &J.dll, &J.ret, &J.args, &exe_callees);
			for (p = line; (p = strstr(p, " arg")) && p < semi; p++) {
				int i = p[4] - '0';
				J.arg_set[i] = 1;
				J.arg_value[i] = strtoull(p + 6, 0, 16);
			}
			J.blocks = calloc(1 << 14, 8);
			for (p = semi + 1; *p && *p != '\n';) {
				J.blocks[J.nblocks++] = strtoull(p, &p, 16);
				while (*p == ' ')
					p++;
			}
			if (J.exe && J.exe == agreed)
				continue; /* with callees of its own; no need of the exe's */
			printf("%s %lx: ", J.name, J.exe);
			fflush(stdout);
			pid_t child = fork();
			if (!child) {
				alarm(!J.exe ? 20 : limit_ns < 1000000000 ? 3 : 60);
				block_byte = calloc(J.nblocks + 1, 1);
				block_seen = calloc(J.nblocks + 1, 1);
				if (J.exe)
					hook(1);
				memset(&g_in, 0, sizeof g_in);
				g_in.rsp = STACK + STACK_SIZE - 0x1008;
				*(u64 *)g_in.rsp = (u64)guest_done;
				g_target = work;
				u64 began = now();
				run_guest();
				if (J.exe)
					report();
				else
					printf("the workload runs, result %d, %.2f s\n", (int)g_out.rax, (now() - began) / 1e9);
				fflush(stdout);
				_exit(0);
			}
			int status;
			waitpid(child, &status, 0);
			if (!status)
				agreed = J.exe;
			if (WIFSIGNALED(status))
				printf("ended by signal %d\n", WTERMSIG(status));
			fflush(stdout);
			free(J.blocks);
		}
	}
	return 0;
}
