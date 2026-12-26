#include "sound/snd_globals.h"
#include "sound/snd_quit.h"
#include "qcommon/common.h"
#include "qcommon/qcommon.h"
#include "qcommon/com_clients.h"
#include "universal/dvar.h"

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

extern int print;  // SND_AllocatePlayback's count of consecutive failures

static void CheckSoundGlobals()
{
	if (g_snd.init && g_snd.magic != 0x23459876)
		Com_Error_("", 0, ERR_SERVERDISCONNECT, "The sound globals have been overwritten %x\n", g_snd.magic);
}

// 142347010
SndPlayback *SND_AllocatePlayback(unsigned int aliasId, unsigned long long entHandle)
{
	CheckSoundGlobals();
	SndPlayback *playback;
	do
	{
		playback = __atomic_load_n(&g_snd.playbackFreeList, __ATOMIC_RELAXED);
		if (!playback)
		{
			if (print < 3)
				++print;
			return nullptr;
		}
	} while (!__atomic_compare_exchange_n(&g_snd.playbackFreeList, &playback, playback->next,
	                                      false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));

	playback->aliasId = aliasId;
	playback->entHandle = entHandle;
	playback->attenuation = 1.0f;
	playback->timingMs[0] = playback->timingMs[1] = 0;
	__atomic_add_fetch(&g_snd.playbacksInUse, 1, __ATOMIC_SEQ_CST);
	const unsigned int id = __atomic_add_fetch(&g_snd.playbackIdCounter, 1, __ATOMIC_SEQ_CST);
	++playback->use;
	playback->id = id;
	print = 0;
	return playback;
}

extern void SND_SetEntState(unsigned long long handle);
extern void CG_SubtitlePrint(unsigned int lengthMs, const char *subtitle);
extern void CG_PlayFacialAnimation(unsigned long long handle, unsigned int animation);
extern void sub_1410F1E30(int entnum, const char *roomName);
extern void CL_AddReliableCommand(int localClientNum, const char *command);
extern const char *va(const char *format, ...);

static void FreePlayback(SndPlayback *playback)
{
	CheckSoundGlobals();
	--playback->use;
	playback->id = -1;
	__atomic_sub_fetch(&g_snd.playbacksInUse, 1, __ATOMIC_SEQ_CST);

	// Store reads the head twice. The exchange uses the second read, but the
	// retry compares the previous head with the first, saved in next.
	SndPlayback *previous;
	do
	{
		playback->next = __atomic_load_n(&g_snd.playbackFreeList, __ATOMIC_RELAXED);
		previous = __atomic_load_n(&g_snd.playbackFreeList, __ATOMIC_RELAXED);
		__atomic_compare_exchange_n(&g_snd.playbackFreeList, &previous, playback,
		                            false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
	} while (previous != playback->next);
}

// The payload immediately follows its header, without alignment between commands.
template <typename T>
static T ReadCommandField(const unsigned char *data)
{
	T value;
	memcpy(&value, data, sizeof(value));
	return value;
}

static void SND_CommandCG(unsigned int command, const unsigned char *data)
{
	switch (command)
	{
	case 0x34: // SND_COMMAND_ENT_UPDATE
		SND_SetEntState(ReadCommandField<unsigned long long>(data));
		break;
	case 0x35: // SND_COMMAND_SUBTITLE
		CG_SubtitlePrint(ReadCommandField<unsigned int>(data), ReadCommandField<const char *>(data + 8));
		break;
	case 0x36: // SND_COMMAND_LENGTH
	{
		const int ent = ReadCommandField<int>(data + 4);
		const int length = ReadCommandField<int>(data);
		if (Dvar_GetBool(sv_running))
		{
			const int client = primaryLocalClient;
			if (clientUIActives[client].flags & 1)
				CL_AddReliableCommand(client, va("sl %i %i", ent, length));
		}
		break;
	}
	case 0x37: // SND_COMMAND_PLAYBACK_UPDATE
	{
		SndPlayback *playback = ReadCommandField<SndPlayback *>(data);
		playback->attenuation = ReadCommandField<float>(data + 8);
		memcpy(playback->timingMs, data + 12, sizeof(playback->timingMs));
		break;
	}
	case 0x38: // SND_COMMAND_PLAYBACK_FREE
		FreePlayback(ReadCommandField<SndPlayback *>(data));
		break;
	case 0x39: // SND_COMMAND_AMBIENT_STATE
		if (g_snd.init && ReadCommandField<int>(data) != 0xFFF)
			sub_1410F1E30(ReadCommandField<int>(data), reinterpret_cast<const char *>(data + 4));
		break;
	case 0x3A: // SND_COMMAND_BANK_FREE
		--g_snd.banksLoading;
		break;
	case 0x3D: // SND_COMMAND_FACIAL_ANIMATION
		CG_PlayFacialAnimation(ReadCommandField<unsigned long long>(data + 8), ReadCommandField<unsigned int>(data));
		break;
	}
}

// 142348CB0
void sub_142348CB0(SndCommandBuffer *buffer)
{
	int offset = 0;
	while (offset < buffer->used)
	{
		const SndCommandHeader header = ReadCommandField<SndCommandHeader>(buffer->data + offset);
		offset += sizeof(header);
		SND_CommandCG(header.command, buffer->data + offset);
		offset += header.size;
	}
	SND_QueuePutFreeBuffer(buffer);
}

extern unsigned int perspectiveHash, npcHash;
extern int unk_149331808;

// 142346BF0
SndEntState *SND_FindEntState(unsigned long long handle, bool createNew)
{
	const unsigned int ent = handle & 0xFFF;
	if (ent == 0xFFF || (handle & (1ull << 37)) || ent == 0xFFE)
		return nullptr;
	if (ent > 0x700)
		Com_Error_("", 0, ERR_SERVERDISCONNECT, "Invalid sound handle");

	SndEntState *state = &g_snd.entState[ent];
	if (state->handle == handle)
		return state;
	if (!createNew)
		return nullptr;

	memset(state, 0, sizeof(*state));
	state->handle = handle;

	if (perspectiveHash)
	{
		unsigned int index = 0;
		if (!unk_149331808)
		{
			const SndDriverGlobals *globals = g_snd.global_constants;
			if (!globals)
				return state;
			for (; index < globals->contextCount; ++index)
				if (globals->contexts && globals->contexts[index].typeId == perspectiveHash)
					break;
			if (index == globals->contextCount || static_cast<int>(index) < 0)
				return state;
		}
		if (ent < 0x700)
			state->contexts[index] = npcHash;
	}
	return state;
}

// 142346D70
bool SND_GetEntPosition(unsigned long long handle, float *origin, float *velocity, float *orientation)
{
	const SndEntState *state = SND_FindEntState(handle, false);
	if (!state || !state->hasPosition)
	{
		if (!(handle & (1ull << 28)))
			SND_QueueAdd(&unk_14358CE00, 0x34, sizeof(handle), &handle);
		return false;
	}
	memcpy(origin, state->origin, sizeof(state->origin));
	memcpy(velocity, state->velocity, sizeof(state->velocity));
	memcpy(orientation, state->orientation, sizeof(state->orientation));
	return true;
}

// 142346EF0
void SNDL_SetEntState(unsigned long long handle, const float *origin, const float *velocity, const float *orientation)
{
	SndEntState *state = SND_FindEntState(handle, true);
	if (!state || state->lastUsed == g_snd.frame)
		return;
	if (state->handle != handle)
		memset(state, 0, sizeof(*state));
	memcpy(state->origin, origin, sizeof(state->origin));
	memcpy(state->velocity, velocity, sizeof(state->velocity));
	memcpy(state->orientation, orientation, sizeof(state->orientation));
	state->hasPosition = 1;
	state->lastUsed = g_snd.frame;
}
