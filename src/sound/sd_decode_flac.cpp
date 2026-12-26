#include "sound/sd.h"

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
