#include "sound/snd_quit.h"
#include "sound/snd_utils.h"
#include "qcommon/common.h"

using SndEntHandle = unsigned long long;

// 14234AD90
void SND_StopSoundAliasOnEnt(SndEntHandle ent, unsigned int alias)
{
	struct SndCommandStopAlias
	{
		SndEntHandle ent;
		unsigned int alias;
	};
	SndCommandStopAlias cmd;
	cmd.ent = ent;
	cmd.alias = alias;
	SND_QueueAdd(&unk_14358CE38, 3, sizeof(cmd), &cmd);
}

// 14234ADC0
void SND_StopSoundsOnEnt(SndEntHandle ent)
{
	SND_QueueAdd(&unk_14358CE38, 4, sizeof(ent), &ent);
}

extern bool sub_1410D8C60(SndEntHandle handle);
extern unsigned char sub_1410D5B40(SndEntHandle handle);
extern SndEntHandle sub_1410C4230(unsigned int client, unsigned int ent);
extern void CG_GetSoundEntityOrientation(SndEntHandle handle, float *origin, float (*axis)[3], float *velocity);

// 14234ADF0
void SND_SetEntState(SndEntHandle handle)
{
	const unsigned int ent = handle & 0xFFF;
	const unsigned int client = (handle >> 34) & 7;
	if (ent == 0xFFF || !(clientUIActives[client].flags & 0x20) || !sub_1410D8C60(handle))
		return;
	if ((sub_1410D5B40(handle) ^ (handle >> 29)) & 31)
		return;

	struct SndCommandSetEntState
	{
		SndEntHandle ent;
		float origin[3];
		float velocity[3];
		float axis[3][3];
	};
	SndCommandSetEntState cmd;
	cmd.ent = sub_1410C4230(client, ent);
	if (!(cmd.ent & (1ull << 37)))
	{
		CG_GetSoundEntityOrientation(handle, cmd.origin, cmd.axis, cmd.velocity);
		SND_QueueAdd(&unk_14358CE38, 0x15, sizeof(cmd), &cmd);
	}
}

// 14234AEE0
void SND_SetGlobalFutz(const char *name, int callLocation)
{
	struct SndCommandSetGlobalFutz
	{
		unsigned int id;
		int callLocation;
	};
	const SndCommandSetGlobalFutz cmd = {SND_HashName(name), callLocation};
	SND_QueueAdd(&unk_14358CE38, 0x2B, sizeof(cmd), &cmd);
}
