#include "sound/snd_queue.h"
#include "sound/snd_globals.h"
#include "qcommon/qcommon.h"

#include <string.h>
#include <windows.h>

static void Unlock(tlAtomicMutex *mutex)
{
	if (--mutex->LockCount == 0)
	{
		__atomic_thread_fence(__ATOMIC_SEQ_CST);
		mutex->ThreadId = 0;
	}
}

// 14234B550
// Store uses 32 buffers of 32 KiB each. The PS4 beta has 128 of 8 KiB.
void SND_QueueBuffersInit(SndQueueBuffers *buffers)
{
	memset(buffers, 0, sizeof(*buffers));
	buffers->mutex.ThisPtr = &buffers->mutex;
	sub_14009E1C0(&buffers->mutex);
	for (SndCommandBuffer &buffer : buffers->buffers)
	{
		buffer.next = buffers->freeList;
		buffers->freeList = &buffer;
		buffer.buffers = buffers;
		memset(buffer.data, 0x11, sizeof(buffer.data));
	}
	Unlock(&buffers->mutex);
}

// 14234BA20
void SND_QueueFlush(SndCommandQueue *queue)
{
	sub_14009E1C0(&queue->mutex);
	const bool hadData = queue->active && queue->active->used;
	if (hadData)
	{
		queue->active->next = queue->submitted;
		queue->submitted = queue->active;
		queue->active = nullptr;
	}
	Unlock(&queue->mutex);

	if (hadData && queue->processNotify)
		queue->processNotify(queue);
}

struct SndCommandHeader
{
	unsigned short sequence;
	unsigned short magic;
	unsigned short command;
	unsigned short size;
};

static SndCommandBuffer *GetFreeBuffer(SndQueueBuffers *buffers)
{
	sub_14009E1C0(&buffers->mutex);
	SndCommandBuffer *buffer = buffers->freeList;
	if (buffer)
	{
		buffers->freeList = buffer->next;
		buffer->next = nullptr;
	}
	Unlock(&buffers->mutex);
	return buffer;
}

// 14234BA90
// The same single attempt is inlined into SND_QueueAdd below.
bool sub_14234BA90(SndCommandQueue *queue, unsigned int command, unsigned int size, const void *data)
{
	sub_14009E1C0(&queue->mutex);
	SndCommandBuffer *buffer = queue->active;
	if (buffer && static_cast<int>(buffer->used + size) + sizeof(SndCommandHeader) > sizeof(buffer->data))
	{
		SND_QueueFlush(queue);
		buffer = queue->active = nullptr;
	}
	if (!buffer)
		buffer = queue->active = GetFreeBuffer(queue->buffers);

	if (buffer)
	{
		if (g_snd.init && g_snd.magic != 0x23459876)
			Com_Error_("", 0, ERR_SERVERDISCONNECT, "The sound globals have been overwritten %x\n", g_snd.magic);

		const SndCommandHeader header = {static_cast<unsigned short>(buffer->sequence++), 0x1539,
		                                 static_cast<unsigned short>(command), static_cast<unsigned short>(size)};
		memcpy(buffer->data + buffer->used, &header, sizeof(header));
		buffer->used += sizeof(header);
		memcpy(buffer->data + buffer->used, data, static_cast<int>(size));
		buffer->used += size;
	}
	Unlock(&queue->mutex);
	return buffer != nullptr;
}

extern int com_errorEntered;
extern unsigned char oneSpam;

// 14234BC00
void SND_QueueAdd(SndCommandQueue *queue, unsigned int command, unsigned int size, const void *data)
{
	for (int i = 0; i < 100; ++i)
	{
		if (sub_14234BA90(queue, command, size, data))
		{
			oneSpam = 0;
			return;
		}
		Sleep(1);
		if (!com_errorEntered && !oneSpam)
			oneSpam = 1;
	}
}
