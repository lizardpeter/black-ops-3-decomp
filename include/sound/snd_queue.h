// sound/snd_queue.h: both directions use the same pool of command buffers.
#pragma once

struct tlAtomicMutex
{
	volatile unsigned long long ThreadId;
	int LockCount;
	int pad0C;
	tlAtomicMutex *ThisPtr;
};

struct SndCommandHeader
{
	unsigned short sequence;
	unsigned short magic;
	unsigned short command;
	unsigned short size;
};

struct SndQueueBuffers;

struct SndCommandBuffer
{
	unsigned int sequence;
	int used;
	char pad08[8];
	SndCommandBuffer *next;
	SndQueueBuffers *buffers;
	unsigned char data[0x8000];
};

struct SndQueueBuffers
{
	tlAtomicMutex mutex;
	SndCommandBuffer buffers[32];
	SndCommandBuffer *freeList;
};
static_assert(__builtin_offsetof(SndQueueBuffers, freeList) == 0x100418, "sound buffer free list");

struct SndCommandQueue
{
	tlAtomicMutex mutex;
	SndCommandBuffer *active;
	SndCommandBuffer *submitted;
	SndQueueBuffers *buffers;
	void (*processNotify)(SndCommandQueue *);
};
static_assert(sizeof(SndCommandQueue) == 0x38, "sound queue");

void sub_14009E1C0(tlAtomicMutex *mutex);
void SND_QueueBuffersInit(SndQueueBuffers *buffers);
void SND_QueueFlush(SndCommandQueue *queue);
void SND_QueueAdd(SndCommandQueue *queue, unsigned int command, unsigned int size, const void *data);

static inline void SND_QueueUnlock(tlAtomicMutex *mutex)
{
	if (--mutex->LockCount == 0)
	{
		__atomic_thread_fence(__ATOMIC_SEQ_CST);
		mutex->ThreadId = 0;
	}
}
