#include "sound/sd.h"
#include "sound/snd_wasapi.h"

#include <string.h>
#include <windows.h>

// 14265A350
void SD_DecoderThreadMain(unsigned int threadContext)
{
	while (g_sd.decodeThreadActive)
	{
		WaitForSingleObject(g_sd.decodeEvent, INFINITE);
		for (const sd_decoder_interface &decoder : g_sd.decoderInterfaces)
			if (decoder.ThreadUpdate)
				decoder.ThreadUpdate();
		g_sd.decodeProcessTime -= g_sd.decodeThreadWaitTime;
	}
}

// 14265A5F0
void SD_DecoderFree(bool invalidateStreams, sd_decoder *decoder)
{
	const int nextState = g_sd.decoderInterfaces[decoder->format].Free(decoder);
	SD_SourceShutdown(invalidateStreams, &decoder->source);
	memset(&decoder->source, 0, sizeof(decoder->source));
	decoder->state = nextState;
	decoder->lastBuffer = nullptr;
	decoder->eos = 1;
}

static sd_stream *SD_StreamAllocate(const char *name, const SndAssetBankEntry *entry, int fileHandle,
                                    const void *data, int dataSize)
{
	for (sd_stream &stream : g_sd_stream_globals.streamPool)
	{
		if (stream.used)
			continue;
		stream.filename = name;
		stream.used = 1;
		stream.filenameHash = entry->id;
		stream.fileHandle = fileHandle;
		stream.entry = entry;
		stream.readOffset = 0;
		stream.lastBuffer = nullptr;
		stream.primeData = const_cast<void *>(data);
		stream.primeSize = dataSize;
		return &stream;
	}
	return nullptr;
}

static sd_decoder *AcquireDecoder()
{
	for (int attempt = 0; attempt < 4; ++attempt)
	{
		for (sd_decoder &decoder : g_sd.decoderPool)
		{
			int expected = 0;
			if (!__atomic_load_n(&decoder.state, __ATOMIC_RELAXED) &&
			    __atomic_compare_exchange_n(&decoder.state, &expected, 1, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
				return &decoder;
		}
		SetEvent(unk_14D7FA940);
		Sleep(1);
	}
	return nullptr;
}

// 14265A3E0
sd_decoder *SD_DecoderAllocate(bool streamed, const SndAssetBankEntry *entry, const void *data,
                               int dataSize, const char *name, int fileHandle)
{
	if (entry->format != 8)
		return nullptr;
	sd_decoder *decoder = AcquireDecoder();
	if (!decoder)
		return nullptr;

	sd_source &source = decoder->source;
	source.entry = *entry;
	if (streamed)
	{
		source.stream = SD_StreamAllocate(name, entry, fileHandle, data, dataSize);
		source.primed = source.error = source.eos = source.stream == nullptr;
	}
	else
	{
		source.loadedData = data;
		source.stream = nullptr;
		source.primed = 1;
		source.error = source.eos = 0;
	}
	decoder->done = decoder->eos = decoder->error = 0;
	decoder->lastBuffer = nullptr;
	decoder->framesDecoded = 0;
	decoder->format = entry->format;
	decoder->starvingVoiceIndex = -1;
	decoder->outputHead = decoder->outputCount = decoder->outputStarving = 0;
	decoder->pitchFraction = 0.0f;
	g_sd.decoderInterfaces[decoder->format].Create(decoder, entry);
	if (!streamed)
		SD_SourceUpdate(&source, decoder);
	decoder->state = 2;
	return decoder;
}
