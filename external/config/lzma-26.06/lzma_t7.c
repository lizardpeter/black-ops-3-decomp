/* 7-Zip's LzmaDec.c, unmodified, and the game's decoder structure on top of it (enhanced/lzma/lzma.cpp). This repo's own.

   The fastfile reader has part of the library inlined: it sets the structure up (LzmaDec_Init), reads dic, dicPos and
   dicBufSize, puts dicPos back to 0 at the end of the dictionary, and frees probs and dic itself. Those fields stay where
   they were in 15.06. The current decoder's own structure, laid out differently since 18.x, is at the start of the memory
   the game knows as probs, with the real probs behind it, so it lives and goes with that. */
#define LzmaDec_Allocate lzma2606_Allocate
#define LzmaDec_DecodeToDic lzma2606_DecodeToDic
#define LzmaDec_Init lzma2606_Init
#include "../../lzma-26.06/C/LzmaDec.c"
#include <stddef.h>

typedef struct { /* 15.06's CLzmaDec */
    unsigned lc, lp, pb;
    UInt32 dicSize;
    void *probs;
    Byte *dic;
    const Byte *buf;
    UInt32 range, code;
    SizeT dicPos, dicBufSize;
    UInt32 processedPos, checkDicSize;
    unsigned state;
    UInt32 reps[4];
    unsigned remainLen;
    int needFlush, needInitState;
    UInt32 numProbs;
    unsigned tempBufSize;
    Byte tempBuf[20];
} GameLzmaDec;
_Static_assert(offsetof(GameLzmaDec, probs) == 0x10 && offsetof(GameLzmaDec, dic) == 0x18 && offsetof(GameLzmaDec, dicPos) == 0x30 &&
               offsetof(GameLzmaDec, dicBufSize) == 0x38 && offsetof(GameLzmaDec, remainLen) == 0x5C &&
               offsetof(GameLzmaDec, needInitState) == 0x64 && offsetof(GameLzmaDec, numProbs) == 0x68, "15.06's CLzmaDec");

#define HEADER ((sizeof(CLzmaDec) + 63) & ~(size_t)63)

typedef struct {
    ISzAlloc library; /* first: the library only knows this part */
    ISzAllocPtr game;
    Byte *block; /* the first allocation, probs, with the header in front */
} Alloc;

static void *Take(ISzAllocPtr p, size_t size)
{
    Alloc *a = (Alloc *)p;
    if (a->block)
        return a->game->Alloc(a->game, size);
    a->block = (Byte *)a->game->Alloc(a->game, HEADER + size);
    return a->block ? a->block + HEADER : NULL;
}

static void Give(ISzAllocPtr p, void *address)
{
    Alloc *a = (Alloc *)p;
    if (address && address == a->block + HEADER)
        address = a->block;
    a->game->Free(a->game, address);
}

int t7_lzma_allocate(GameLzmaDec *game, const Byte *props, ISzAllocPtr alloc)
{
    Alloc a = {{Take, Give}, alloc, NULL};
    CLzmaDec now;
    CLzmaProps p;
    int error = LzmaProps_Decode(&p, props, LZMA_PROPS_SIZE);
    if (error)
        return error; /* as before, with nothing changed */
    alloc->Free(alloc, game->probs);
    alloc->Free(alloc, game->dic);
    game->probs = NULL;
    game->dic = NULL;
    LzmaDec_CONSTRUCT(&now);
    if ((error = LzmaDec_Allocate(&now, props, LZMA_PROPS_SIZE, &a.library)) != SZ_OK)
        return error;
    game->lc = p.lc;
    game->lp = p.lp;
    game->pb = p.pb;
    game->dicSize = p.dicSize;
    game->probs = a.block;
    game->numProbs = now.numProbs;
    game->dic = now.dic;
    game->dicBufSize = now.dicBufSize;
    *(CLzmaDec *)a.block = now;
    return SZ_OK;
}

int t7_lzma_decode(GameLzmaDec *game, SizeT dicLimit, const Byte *src, SizeT *srcLen, int *status)
{
    CLzmaDec *now = (CLzmaDec *)game->probs;
    ELzmaStatus s;
    int error;
    if (game->needInitState) { /* the inlined LzmaDec_Init */
        LzmaDec_Init(now);
        game->needInitState = game->needFlush = 0;
    }
    now->dicPos = game->dicPos;
    error = LzmaDec_DecodeToDic(now, dicLimit, src, srcLen, LZMA_FINISH_ANY, &s);
    game->dicPos = now->dicPos;
    *status = s;
    return error;
}
