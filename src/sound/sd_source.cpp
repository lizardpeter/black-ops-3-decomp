#include "sound/sd_stream.h"

#include <string.h>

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
		SD_StreamBufferFree(stream->buffers[i]);
		stream->buffers[i] = nullptr;
		stream->buffersSubmitted[i] = 0;
	}
	SD_StreamBufferFree(stream->ioBuffer);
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

bool sub_14265B1B0(sd_source *source, sd_decoder *decoder);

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

static const int STREAM_CHUNK_SIZE = 0x40000;

static void FinishRead(sd_source *source, sd_stream *stream, long long size, bool prime)
{
	stream->readOffset += size;
	const long long total = stream->entry->size;
	if (stream->readOffset != total)
		return;

	// A loop fitting in one buffer is replayed by the decoder.
	if (source->entry.looping && (prime ? total > STREAM_CHUNK_SIZE : total != stream->ioBuffer->readSize))
		stream->readOffset = 0;
	else
	{
		source->eos = 1;
		stream->lastBuffer = stream->ioBuffer;
	}
}

// 14265B1B0
// One iteration of the streamed source update. Changes to the buffers
// request another pass. Submitting them finishes the update for this frame.
bool sub_14265B1B0(sd_source *source, sd_decoder *decoder)
{
	sd_stream *stream = source->stream;
	sd_stream_buffer *io = stream->ioBuffer;
	const bool ready = io && !io->error && io->valid;
	if (source->error || decoder->done)
		return false;
	if (io && io->error)
	{
		source->eos = 1;
		source->primed = 0;
		source->error = 1;
		return false;
	}

	if (!source->primed)
	{
		if (stream->primeData)
		{
			sd_stream_buffer &prime = stream->primeBuffer;
			prime.offset = stream->readOffset;
			prime.readSize = stream->primeSize;
			prime.valid = 1;
			prime.primed = 1;
			prime.filename = nullptr;
			prime.filenameHash = 0;
			prime.data = stream->primeData;
			++prime.refCount;
			stream->ioBuffer = &prime;
			source->primed = 1;
			FinishRead(source, stream, prime.readSize, true);
			return true;
		}
		if (ready)
		{
			source->primed = 1;
			return true;
		}
	}

	if (stream->buffersSubmitted[0] &&
	    g_sd.decoderInterfaces[decoder->format].BufferComplete(decoder, stream->buffers[0]->data))
	{
		SD_StreamBufferFree(stream->buffers[0]);
		stream->buffers[0] = nullptr;
		stream->buffersSubmitted[0] = 0;
		return true;
	}

	if (stream->buffers[1])
	{
		if (!stream->buffers[0])
		{
			stream->buffersSubmitted[0] = stream->buffersSubmitted[1];
			stream->buffers[0] = stream->buffers[1];
			stream->buffers[1] = nullptr;
			stream->buffersSubmitted[1] = 0;
			return true;
		}
	}
	else if (ready)
	{
		stream->buffers[1] = stream->ioBuffer;
		stream->buffersSubmitted[1] = 0;
		stream->ioBuffer = nullptr;
		return true;
	}

	if (!stream->ioBuffer && !source->eos &&
	    (!stream->buffers[1] || stream->buffers[1]->readSize < STREAM_CHUNK_SIZE))
	{
		const SndAssetBankEntry *entry = stream->entry;
		const long long remaining = entry->size - stream->readOffset;
		const long long size = remaining < STREAM_CHUNK_SIZE ? remaining : STREAM_CHUNK_SIZE;
		const unsigned int latency = stream->readOffset ? 1000 / entry->channelCount : 0;
		stream->ioBuffer = SD_StreamBufferRead(stream->filename, latency, entry->offset + stream->readOffset,
		                                       size, stream->fileHandle);
		if (stream->ioBuffer)
		{
			FinishRead(source, stream, size, false);
			return true;
		}
	}

	if (source->primed)
	{
		for (int i = 0; i < 2; ++i)
		{
			if (stream->buffersSubmitted[i] || !stream->buffers[i])
				continue;
			if (!g_sd.decoderInterfaces[decoder->format].BufferReady(decoder) || decoder->error)
				continue;

			sd_stream_buffer *buffer = stream->buffers[i];
			const bool last = buffer == stream->lastBuffer;
			void *data = buffer->data;
			g_sd.decoderInterfaces[decoder->format].BufferSubmit(decoder, data, buffer->readSize, last);
			decoder->eos = last;
			decoder->lastBuffer = data;
			stream->buffersSubmitted[i] = 1;
		}
	}
	return false;
}
