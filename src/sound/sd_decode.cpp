#include "sound/sd.h"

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
