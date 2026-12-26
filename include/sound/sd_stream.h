// sound/sd_stream.h: asynchronous stream reads and shared buffer lifetime.
#pragma once

#include "sound/sd.h"

sd_stream_buffer *SD_StreamBufferRead(const char *filename, unsigned int latencyMs, long long offset,
                                      long long size, int fileHandle);

extern void Stream_FreeRequest(int requestId, bool freeRequest);

static inline void SD_StreamBufferFree(sd_stream_buffer *buffer)
{
	if (!buffer)
		return;
	__atomic_sub_fetch(&buffer->refCount, 1, __ATOMIC_SEQ_CST);
	if (!buffer->error && !buffer->valid && buffer->refCount == 1 && !buffer->primed)
		Stream_FreeRequest(buffer->requestId, true);
	if (!buffer->refCount && buffer->invalidateBuffer)
	{
		buffer->filenameHash = 0;
		buffer->offset = 0;
	}
}
