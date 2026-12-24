// lzma/lzma.cpp, enhanced (P0095): the LZMA decoder of the fastfiles is 7-Zip 26.06's instead of 15.06's.
//
// Two functions: DB_LoadXFile (1414A2FF0) allocates a decoder and the streamed reader (1414A2150) decodes into its
// dictionary. Both also use the decoder's structure themselves, which external/config/lzma-26.06/lzma_t7.c keeps for them.
#include <stddef.h>

struct CLzmaDec;
struct ISzAlloc;

extern "C" {
int t7_lzma_allocate(CLzmaDec *p, const unsigned char *props, ISzAlloc *alloc);
int t7_lzma_decode(CLzmaDec *p, size_t dicLimit, const unsigned char *src, size_t *srcLen, int *status);
}

// 14009DEB0  lzma/LzmaDec.c
// The exe's caller doesn't pass the size, which is always 5.
extern "C" int LzmaDec_Allocate(CLzmaDec *p, const unsigned char *props, unsigned, ISzAlloc *alloc)
{
	return t7_lzma_allocate(p, props, alloc);
}

// 14009DC10  lzma/LzmaDec.c
// Nor the finish mode, which is always LZMA_FINISH_ANY.
extern "C" int LzmaDec_DecodeToDic(CLzmaDec *p, size_t dicLimit, const unsigned char *src, size_t *srcLen, int, int *status)
{
	return t7_lzma_decode(p, dicLimit, src, srcLen, status);
}
