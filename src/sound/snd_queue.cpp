#include "sound/snd_queue.h"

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
