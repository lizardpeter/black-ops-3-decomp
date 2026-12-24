/* FLAC 1.5.0 for the enhanced build: the decoder only, native FLAC, 64-bit words. x86-64 decoding is plain C upstream
   too; the intrinsics are the encoder's. This repo's own, in place of what upstream's build systems generate. */
#define FLAC__HAS_OGG 0
#define FLAC__HAS_X86INTRIN 0
#define ENABLE_64_BIT_WORDS 1
#define CPU_IS_BIG_ENDIAN 0
#define CPU_IS_LITTLE_ENDIAN 1
#define HAVE_BSWAP32 1
#define HAVE_BSWAP16 1
#define FLAC__NO_DLL 1
#define PACKAGE_VERSION "1.5.0"
#define NDEBUG 1
#include <stdlib.h>
#define abs __builtin_abs
#define __min(a, b) ((a) < (b) ? (a) : (b))
#define __max(a, b) ((a) > (b) ? (a) : (b))
/* the encoder's parts of lpc.c: declared, never linked */
double frexp(double value, int *exponent);
long lround(double value);
