#include "sound/sd.h"

#include <string.h>

extern void Stream_FreeRequest(int requestId, bool freeRequest);

static void ReleaseBuffer(sd_stream_buffer *buffer)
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

static void SD_StreamFree(bool invalidateStreams, sd_stream *stream)
{
	if (invalidateStreams)
	{
		for (sd_stream_buffer *buffer : stream->buffers)
			if (buffer)
				buffer->invalidateBuffer = 1;
		for (sd_stream_buffer &buffer : g_sd_stream_globals.streamBufferPool)
		{
			if (buffer.filenameHash != stream->filenameHash)
				continue;
			if (buffer.refCount)
				buffer.invalidateBuffer = 1;
			else
			{
				buffer.filenameHash = 0;
				buffer.offset = 0;
			}
		}
	}

	for (int i = 0; i < 2; ++i)
	{
		ReleaseBuffer(stream->buffers[i]);
		stream->buffers[i] = nullptr;
		stream->buffersSubmitted[i] = 0;
	}
	ReleaseBuffer(stream->ioBuffer);
	stream->ioBuffer = nullptr;
	stream->readOffset = 0;
	stream->lastBuffer = nullptr;
	stream->primeData = nullptr;
	stream->primeSize = 0;
	stream->entry = nullptr;
	stream->fileHandle = 0;
	stream->used = 0;
}

// 14265AFF0
void SD_SourceShutdown(bool invalidateStreams, sd_source *source)
{
	if (source->stream)
		SD_StreamFree(invalidateStreams, source->stream);
	memset(&source->entry, 0, sizeof(source->entry));
	source->stream = nullptr;
	source->loadedData = nullptr;
	source->primed = 0;
	source->error = 1;
	source->eos = 1;
}

extern bool sub_14265B1B0(sd_source *source, sd_decoder *decoder);

// 14265B540
void SD_SourceUpdate(sd_source *source, sd_decoder *decoder)
{
	if (source->stream)
	{
		for (int i = 0; i < 10; ++i)
			if (!sub_14265B1B0(source, decoder))
				return;
		source->error = 1;
	}
	else if (!decoder->eos)
	{
		const void *buffer = source->loadedData;
		g_sd.decoderInterfaces[decoder->format].BufferSubmit(decoder, buffer, source->entry.size, true);
		decoder->eos = 1;
		decoder->lastBuffer = buffer;
	}
	source->eos = 1;
}
