#include "sound/snd_globals.h"
#include "sound/snd_quit.h"
#include "qcommon/common.h"

#include <string.h>
#include <windows.h>

extern SndCommandQueue unk_14358CE00;
extern void SND_CommandSND(unsigned int command, int size, void *data);
extern void SNDL_Update();
extern void sub_142348CB0(SndCommandBuffer *buffer);

static SndCommandBuffer *SND_QueueGetProcessBuffer(SndCommandQueue *queue)
{
	sub_14009E1C0(&queue->mutex);
	// Flush prepends, so the oldest buffer is at the end of the list.
	SndCommandBuffer **link = &queue->submitted;
	while (*link && (*link)->next)
		link = &(*link)->next;

	SndCommandBuffer *buffer = *link;
	if (buffer)
		*link = nullptr;
	SND_QueueUnlock(&queue->mutex);
	return buffer;
}

static void SND_QueuePutFreeBuffer(SndCommandBuffer *buffer)
{
	SndQueueBuffers *buffers = buffer->buffers;
	sub_14009E1C0(&buffers->mutex);
	buffer->next = buffers->freeList;
	buffers->freeList = buffer;
	buffer->used = 0;
	buffer->sequence = 0;
	SND_QueueUnlock(&buffers->mutex);
}

// 142348C10
void sub_142348C10(SndCommandBuffer *buffer)
{
	int offset = 0;
	while (offset < buffer->used)
	{
		SndCommandHeader header;
		memcpy(&header, buffer->data + offset, sizeof(header));
		offset += sizeof(header);
		if (g_snd.command_process_flag)
			SND_CommandSND(header.command, header.size, buffer->data + offset);
		offset += header.size;
	}
	SND_QueuePutFreeBuffer(buffer);
}

static void ProcessQueue(SndCommandQueue *queue, void (*process)(SndCommandBuffer *))
{
	while (SndCommandBuffer *buffer = SND_QueueGetProcessBuffer(queue))
		process(buffer);
	SND_QueueFlush(queue);
	while (SndCommandBuffer *buffer = SND_QueueGetProcessBuffer(queue))
		process(buffer);
}

// 142348F10
void SND_ProcessCLQueue()
{
	ProcessQueue(&unk_14358CE00, sub_142348CB0);
}

// 14234AF50
void SND_ProcessSNDQueue()
{
	LARGE_INTEGER start, end;
	QueryPerformanceCounter(&start);
	ProcessQueue(&unk_14358CE38, sub_142348C10);
	if (g_snd.init)
		SNDL_Update();
	QueryPerformanceCounter(&end);
	const unsigned long long ticks = static_cast<unsigned long long>(end.QuadPart) - start.QuadPart;
	g_snd.queueTimeUs = static_cast<long long>(ticks * com_msecPerTick * 1000.0);
}
