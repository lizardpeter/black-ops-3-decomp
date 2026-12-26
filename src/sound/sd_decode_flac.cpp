#include "sound/sd.h"

#include <string.h>

// 14233A4C0
// Store's frame callback for the format 8 decoder pool.
void sub_14233A4C0()
{
	for (sd_decoder &decoder : g_sd.decoderPool)
	{
		if (decoder.state != 2)
			continue;
		SD_SourceUpdate(&decoder.source, &decoder);
		if (decoder.source.error || decoder.error)
			decoder.error = 1;
		else if (decoder.source.primed && sub_14265A680(&decoder, &decoder.source, &decoder.output) && !decoder.output.count)
			decoder.done = 1;
	}
}

extern "C" FLAC__StreamDecoder *FLAC__stream_decoder_new();

// 14233A3C0
void sub_14233A3C0()
{
	memset(g_sd.decoderPool, 0, sizeof(g_sd.decoderPool) + sizeof(g_sd.flac));
	for (int i = 0; i < 288; ++i)
	{
		g_sd.decoderPool[i].instance = &g_sd.flac[i];
		g_sd.flac[i].decoder = FLAC__stream_decoder_new();
	}
}

// 14233A290
// The input ring contains interleaved signed samples. Only whole groups of
// eight samples are converted, even when the caller requests a partial group.
void sub_14233A290(sd_decoder *decoder, unsigned int frameCount, float *output)
{
	sd_flac *flac = static_cast<sd_flac *>(decoder->instance);
	unsigned int consumed = 0;
	while (consumed < frameCount)
	{
		const unsigned int available = flac->available;
		const unsigned int count = available < frameCount - consumed ? available : frameCount - consumed;
		const unsigned int channels = flac->channels;
		const short *samples = flac->samples + flac->readFrame * channels;
		for (unsigned int i = 0; i < ((count * channels) & ~7u); ++i)
			output[consumed * channels + i] = samples[i] * (1.0f / 32767.0f);
		flac->readFrame = (flac->readFrame + count) % (8192 / channels);
		consumed += count;
	}
	decoder->framesDecoded += frameCount;
	__atomic_sub_fetch(&flac->available, frameCount, __ATOMIC_SEQ_CST);
}

// 14233A550
// Read callback. libFLAC supplies an in/out byte count, but Store uses
// only its low 32 bits when determining how much to copy.
int sub_14233A550(const FLAC__StreamDecoder *, unsigned char *output, unsigned long long *bytes, sd_decoder *decoder)
{
	sd_flac *flac = static_cast<sd_flac *>(decoder->instance);
	const unsigned int requested = static_cast<unsigned int>(*bytes);
	unsigned int copied = 0;
	while (flac->input[0] && copied < requested)
	{
		unsigned int count = flac->inputSize[0] - flac->inputOffset;
		if (count > requested - copied)
			count = requested - copied;
		if (count > flac->size - flac->bytesRead)
			count = flac->size - flac->bytesRead;
		if (!count)
			break;
		memcpy(output + copied, flac->input[0] + flac->inputOffset, count);
		flac->inputOffset += count;
		copied += count;
		flac->bytesRead += count;
		if (flac->inputOffset == flac->inputSize[0])
		{
			if (!flac->looping || !flac->singleBuffer)
			{
				flac->inputSize[0] = flac->inputSize[1];
				__atomic_thread_fence(__ATOMIC_SEQ_CST);
				flac->input[0] = flac->input[1];
				flac->inputSize[1] = 0;
				__atomic_thread_fence(__ATOMIC_SEQ_CST);
				flac->input[1] = nullptr;
			}
			flac->inputOffset = 0;
		}
	}
	*bytes = copied;
	flac->bytesThisFrame += copied;
	return copied ? 0 : 1;
}

struct FLAC__Frame
{
	unsigned int blocksize;
	unsigned int sampleRate;
	unsigned int channels;
};

// 14233A660
// Write callback. Convert the planar input into interleaved 16-bit samples.
int sub_14233A660(const FLAC__StreamDecoder *, const FLAC__Frame *frame, const int *const *data, sd_decoder *decoder)
{
	sd_flac *flac = static_cast<sd_flac *>(decoder->instance);
	for (unsigned int c = 0; c < frame->channels; ++c)
	{
		for (unsigned int i = 0; i < frame->blocksize; ++i)
		{
			const unsigned int sample = (flac->writeFrame + i) * frame->channels + c;
			flac->samples[sample & 0x1FFF] = static_cast<short>(data[c][i]);
		}
	}
	flac->writeFrame = (flac->writeFrame + frame->blocksize) % (8192 / frame->channels);
	__atomic_add_fetch(&flac->available, frame->blocksize, __ATOMIC_SEQ_CST);
	flac->framesWritten += frame->blocksize;
	return 0;
}

// The remaining format 8 interface functions are leaf callbacks. Addresses
// come from the interface table setup at 142659121.

// 14233A1A0
void sub_14233A1A0(sd_decoder *)  // Lock
{
}

// 14233A1B0
void sub_14233A1B0(sd_decoder *)  // Unlock
{
}

// 14233A1C0
unsigned int sub_14233A1C0(sd_decoder *decoder, unsigned int requested)
{
	const sd_flac *flac = static_cast<sd_flac *>(decoder->instance);
	return flac->available;
}

// 14233A1D0
bool sub_14233A1D0(sd_decoder *decoder, const void *buffer)
{
	const sd_flac *flac = static_cast<sd_flac *>(decoder->instance);
	return flac->input[0] != buffer && flac->input[1] != buffer;
}

// 14233A200
bool sub_14233A200(sd_decoder *decoder)
{
	const sd_flac *flac = static_cast<sd_flac *>(decoder->instance);
	return !flac->input[0] || !flac->input[1];
}

// 14233A230
void sub_14233A230(sd_decoder *decoder, const void *data, long long size, bool eos)
{
	sd_flac *flac = static_cast<sd_flac *>(decoder->instance);
	decoder->eos = eos;
	decoder->lastBuffer = data;
	for (int i = 0; i < 2; ++i)
	{
		if (!flac->input[i])
		{
			flac->eos = eos;
			flac->inputSize[i] = static_cast<unsigned int>(size);
			__atomic_thread_fence(__ATOMIC_SEQ_CST);
			flac->input[i] = static_cast<const unsigned char *>(data);
			return;
		}
	}
}

// 14233A3B0
int sub_14233A3B0(sd_decoder *)
{
	return 3;  // the decoder thread releases it on the next pass
}

// 14233A440
void sub_14233A440()  // Shutdown
{
}

// 14233A450
void sub_14233A450(sd_decoder *decoder, const SndAssetBankEntry *entry)
{
	sd_flac *flac = static_cast<sd_flac *>(decoder->instance);
	flac->looping = entry->looping != 0;
	flac->frameCount = entry->frameCount;
	flac->singleBuffer = !decoder->source.stream || decoder->source.stream->entry->size <= 0x40000;
	flac->channels = entry->channelCount;
	flac->size = entry->size;
	flac->bytesRead = 0;
	flac->ended = false;
}

// 14233A720
void sub_14233A720(const FLAC__StreamDecoder *, int status, sd_decoder *decoder)  // error callback
{
}

// 14233A900
int sub_14233A900(sd_decoder *decoder)
{
	const sd_flac *flac = static_cast<sd_flac *>(decoder->instance);
	return flac->frameCount & ~7u;
}
