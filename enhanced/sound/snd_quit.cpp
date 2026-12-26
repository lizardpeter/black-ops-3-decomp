// P0109: the sound system's threads have ended before the game goes on quitting (B0159). docs/sound.md.
//
// The original tells the mixer's thread to stop, gives it 50 ms, and goes on whether it did or not; the thread that reads
// and decodes streamed sounds isn't even told. The mixer hands work to the worker threads every few blocks, so one that is
// still going at the end does so while the C runtime destroys the queue's lock (142DA1960), and that work then writes
// through a null pointer. Without a sound device it always was still going (enhanced/sound/snd_wasapi.cpp).

#include "sound/snd_quit.h"

#include <windows.h>

enum { STOP_TIMEOUT = 2000 };  // in milliseconds: a thread stuck in a driver must not keep the game from closing

static void WaitForThread(void *thread)
{
	if (thread)
		WaitForSingleObject(thread, STOP_TIMEOUT);
}

// 14234AF20
void SND_Shutdown()
{
	SND_ProcessCLQueue();
	SND_QueueAdd(&unk_14358CE38, SND_COMMAND_SHUTDOWN, 0, nullptr);
	SND_UpdateWait();
	WaitForThread(unk_159804780);
	unk_14D509780 = 0;
	SetEvent(unk_14D509790);
	WaitForThread(unk_159804790);
	SND_UpdateWait();  // what the mixer handed to the workers last
}
