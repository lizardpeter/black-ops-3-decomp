// sound/snd_quit.h: stopping the sound system on the way out. The original's file name isn't known.
#pragma once

struct SndCommandQueue;                       // a lock (+0x00), then the commands
extern SndCommandQueue unk_14358CE38;         // the sound system's
extern int unk_14C767694, unk_14C767698;      // the mixer's thread is to go on; it has ended
extern int unk_14D509780;                     // the streamed sounds' thread is to go on
extern void *unk_14D509790;                   // wakes it
extern void *unk_159804780, *unk_159804790;   // those two threads

enum { SND_COMMAND_SHUTDOWN = 0x2F };

void sub_14234AF20();                         // stops the sound system
void SND_CommandCG();                         // runs the client's queue
void SND_QueueAdd(SndCommandQueue *queue, unsigned int command, unsigned int size, const void *data);
void SND_UpdateWait();                          // runs the sound system's queue, on a worker thread, and waits for it
