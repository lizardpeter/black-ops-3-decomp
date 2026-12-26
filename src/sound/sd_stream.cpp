#include "sound/sd_stream.h"
#include "sound/snd_utils.h"
#include "win32/win_input.h"

#include <string.h>

bool Stream_AddRequest(int file, long long offset, unsigned long long size, void *data, int ms, int priority,
                       void (*callback)(int, int, long long, void *), void *context, int *request);

// 14265B5F0
// Reuse a read in progress or a completed read. Completed preloads give
// up the extra reference that had kept them in the pool.
sd_stream_buffer *sub_14265B5F0(unsigned int filenameHash, long long offset)
{
	for (sd_stream_buffer &buffer : g_sd_stream_globals.streamBufferPool)
	{
		if (buffer.filenameHash != filenameHash || buffer.offset != offset || buffer.primed || buffer.error)
			continue;

		__atomic_add_fetch(&buffer.refCount, 1, __ATOMIC_SEQ_CST);
		if (buffer.preloadExpires && !buffer.error && buffer.valid)
		{
			buffer.preloadExpires = 0;
			SD_StreamBufferFree(&buffer);
		}
		return &buffer;
	}
	return nullptr;
}

// 14265B690
sd_stream_buffer *sub_14265B690()
{
	for (sd_stream_buffer &buffer : g_sd_stream_globals.streamBufferPool)
	{
		if (buffer.preloadExpires && Sys_Milliseconds() > buffer.preloadExpires)
		{
			buffer.preloadExpires = 0;
			SD_StreamBufferFree(&buffer);
		}
		if (buffer.refCount)
			continue;

		__atomic_add_fetch(&buffer.refCount, 1, __ATOMIC_SEQ_CST);
		buffer.filename = nullptr;
		buffer.valid = buffer.error = 0;
		buffer.readSize = 0;
		buffer.requestStartTime = buffer.requestEndTime = 0;
		buffer.offset = 0;
		buffer.primed = buffer.invalidateBuffer = 0;
		return &buffer;
	}
	return nullptr;
}

// 14265B7B0
void SD_StreamReadCallback(int id, int result, long long numBytesRead, void *context)
{
	sd_stream_buffer *buffer = static_cast<sd_stream_buffer *>(context);
	if (buffer->readSize != numBytesRead || result == 4 || result == 6)
	{
		buffer->requestEndTime = Sys_Milliseconds();
		buffer->error = 1;
	}
	else if (result == 7 || result == 8)
	{
		buffer->readSize = numBytesRead;
		buffer->valid = 1;
		buffer->requestEndTime = Sys_Milliseconds();
		const unsigned int elapsed = buffer->requestEndTime - buffer->requestStartTime;
		if (elapsed > (buffer->requestLatency ? buffer->requestLatency : 1000))
			__atomic_add_fetch(&g_sd_stream_globals.streamStarvationCount, 1, __ATOMIC_SEQ_CST);
	}
	__atomic_sub_fetch(&buffer->refCount, 1, __ATOMIC_SEQ_CST);
	__atomic_sub_fetch(&g_sd_stream_globals.streamIoActive, 1, __ATOMIC_SEQ_CST);
}

// 14265B8B0
sd_stream_buffer *SD_StreamBufferRead(const char *filename, unsigned int latencyMs, long long offset,
                                      long long size, int fileHandle)
{
	const unsigned int hash = SND_HashName(filename);
	if (sd_stream_buffer *cached = sub_14265B5F0(hash, offset))
		return cached;
	sd_stream_buffer *buffer = sub_14265B690();
	if (!buffer)
		return nullptr;

	memset(buffer->data, 0xFF, size);
	buffer->filename = filename;
	buffer->filenameHash = hash;
	buffer->offset = offset;
	buffer->readSize = size;
	buffer->valid = buffer->error = 0;
	buffer->requestLatency = latencyMs;
	buffer->requestStartTime = Sys_Milliseconds();
	buffer->requestEndTime = 0;
	__atomic_add_fetch(&buffer->refCount, 1, __ATOMIC_SEQ_CST);
	__atomic_add_fetch(&g_sd_stream_globals.streamIoActive, 1, __ATOMIC_SEQ_CST);
	if (!Stream_AddRequest(fileHandle, offset, size, buffer->data, latencyMs, 2,
	                       SD_StreamReadCallback, buffer, &buffer->requestId))
	{
		buffer->requestEndTime = Sys_Milliseconds();
		buffer->error = 1;
		__atomic_sub_fetch(&buffer->refCount, 1, __ATOMIC_SEQ_CST);
		__atomic_sub_fetch(&g_sd_stream_globals.streamIoActive, 1, __ATOMIC_SEQ_CST);
	}
	return buffer;
}
