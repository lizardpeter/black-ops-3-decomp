#include "sound/sd.h"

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
