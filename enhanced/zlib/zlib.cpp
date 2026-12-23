// zlib/zlib.cpp, enhanced (P0092, B0145): the game's zlib 1.2.8 is zlib 1.4.
//
// The game uses zlib through six functions and never looks into a stream's state: raw and zlib fastfiles
// (DB_DecompressIOStream 1414A1610, the streamed reader 1414A2150), and one-shot inflating and deflating of messages,
// stats and saved data (142393D30, 142393C40). All six are replaced, so a state is always made, used and freed by the
// same version. Everything between them is external/zlib-1.4, unmodified. The z_stream is the same since 1.2.8, and the
// memory still comes from the stream's own zalloc.
#include <stddef.h>

extern "C" {
#define Z_PREFIX
#define Z_SOLO
#include "../../external/zlib-1.4/zlib.h"
#undef inflateInit2_
#undef inflate
#undef inflateEnd
#undef deflateInit2_
#undef deflate
#undef deflateEnd
}

// the z_stream the exe's code fills in; its callers give this size, and "1.2.8", to the init functions, which check them
static_assert(offsetof(z_stream, next_out) == 0x10 && offsetof(z_stream, msg) == 0x20 && offsetof(z_stream, state) == 0x28 &&
              offsetof(z_stream, zalloc) == 0x30 && offsetof(z_stream, opaque) == 0x40 && offsetof(z_stream, adler) == 0x4C &&
              sizeof(z_stream) == 0x58, "z_stream");

// 1400027D0  zlib/inflate.c
extern "C" int inflateInit2_(z_streamp strm, int windowBits, const char *version, int stream_size)
{
	return z_inflateInit2_(strm, windowBits, version, stream_size);
}

// 140001030  zlib/inflate.c
extern "C" int inflate(z_streamp strm, int flush)
{
	return z_inflate(strm, flush);
}

// 140002770  zlib/inflate.c
extern "C" int inflateEnd(z_streamp strm)
{
	return z_inflateEnd(strm);
}

// 140003FA0  zlib/deflate.c
extern "C" int deflateInit2_(z_streamp strm, int level, int method, int windowBits, int memLevel, int strategy,
                             const char *version, int stream_size)
{
	return z_deflateInit2_(strm, level, method, windowBits, memLevel, strategy, version, stream_size);
}

// 140003620  zlib/deflate.c
extern "C" int deflate(z_streamp strm, int flush)
{
	return z_deflate(strm, flush);
}

// 140003EC0  zlib/deflate.c
extern "C" int deflateEnd(z_streamp strm)
{
	return z_deflateEnd(strm);
}
