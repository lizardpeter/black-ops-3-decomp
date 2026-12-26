// Stopping the sound system on the way out (sound/snd_quit.h).

#include "sound/snd_quit.h"

// 14234AF20
// The command clears the threads' work and unk_14C767694, and waits for the mixer's thread 50 ms at most.
void SND_Shutdown()
{
	SND_ProcessCLQueue();
	SND_QueueAdd(&unk_14358CE38, SND_COMMAND_SHUTDOWN, 0, nullptr);
	SND_UpdateWait();
}
