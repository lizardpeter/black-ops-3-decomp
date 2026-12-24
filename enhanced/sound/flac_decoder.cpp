// The streamed sounds' FLAC decoder, enhanced (P0094, B0147): FLAC 1.5.0 instead of the exe's 1.2.1. From black-ops-2-decomp.
//
// The exe calls five of libFLAC's functions, from the code that keeps the 288 sound streams' buffers full (14233A3C0,
// 14233A730). Four are replaced here. The fifth, FLAC__stream_decoder_get_state (14296EE50), reads the first field of the
// decoder's first structure, which is still the state, with the same values (checked in stream_decoder_t7.c).
//
// A stream's buffer holds 0x4000 bytes and is filled while a frame of 0x400 samples has room, so a call must never write
// more than one frame: see flac150_forget_last_frame.
#include <stddef.h>

#define FLAC__NO_DLL
#include "../../external/flac-1.5.0/include/FLAC/stream_decoder.h"

// what the exe's write callback reads: the frame's block size, sample rate and channels
static_assert(offsetof(FLAC__Frame, header) == 0 && offsetof(FLAC__FrameHeader, blocksize) == 0 &&
              offsetof(FLAC__FrameHeader, sample_rate) == 4 && offsetof(FLAC__FrameHeader, channels) == 8, "FLAC__Frame");

extern "C" {

FLAC__StreamDecoder *flac150_new();
FLAC__StreamDecoderInitStatus flac150_init_stream(
	FLAC__StreamDecoder *decoder, FLAC__StreamDecoderReadCallback read, FLAC__StreamDecoderSeekCallback seek,
	FLAC__StreamDecoderTellCallback tell, FLAC__StreamDecoderLengthCallback length, FLAC__StreamDecoderEofCallback eof,
	FLAC__StreamDecoderWriteCallback write, FLAC__StreamDecoderMetadataCallback metadata,
	FLAC__StreamDecoderErrorCallback error, void *client);
FLAC__bool flac150_process_single(FLAC__StreamDecoder *decoder);
FLAC__bool flac150_reset(FLAC__StreamDecoder *decoder);
void flac150_forget_last_frame(FLAC__StreamDecoder *decoder);

// 14296F1B0  libFLAC/stream_decoder.c
FLAC__StreamDecoder *FLAC__stream_decoder_new()
{
	return flac150_new();
}

// 14296EE60  libFLAC/stream_decoder.c
FLAC__StreamDecoderInitStatus FLAC__stream_decoder_init_stream(
	FLAC__StreamDecoder *decoder, FLAC__StreamDecoderReadCallback read, FLAC__StreamDecoderSeekCallback seek,
	FLAC__StreamDecoderTellCallback tell, FLAC__StreamDecoderLengthCallback length, FLAC__StreamDecoderEofCallback eof,
	FLAC__StreamDecoderWriteCallback write, FLAC__StreamDecoderMetadataCallback metadata,
	FLAC__StreamDecoderErrorCallback error, void *client)
{
	return flac150_init_stream(decoder, read, seek, tell, length, eof, write, metadata, error, client);
}

// 14296F480  libFLAC/stream_decoder.c
FLAC__bool FLAC__stream_decoder_process_single(FLAC__StreamDecoder *decoder)
{
	const FLAC__bool result = flac150_process_single(decoder);
	flac150_forget_last_frame(decoder);
	return result;
}

// 14296F550  libFLAC/stream_decoder.c
FLAC__bool FLAC__stream_decoder_reset(FLAC__StreamDecoder *decoder)
{
	return flac150_reset(decoder);
}

}
