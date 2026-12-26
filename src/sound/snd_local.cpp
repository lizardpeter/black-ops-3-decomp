#include "sound/snd.h"

// 14265D010
void SND_ListenerDiscontinuity()
{
	if (g_snd.activeListenerCount != 1)
		return;
	for (int i = 0; i < 96; ++i)
	{
		if (!g_snd.voiceAliasHash[i])
			continue;
		SndVoice &voice = g_snd.voice[i];
		const SndAlias *alias = voice.alias;
		if (!(alias->flags & 2))
			continue;
		if (!alias->assetIdSustain && !(alias->flags & 1))
		{
			if (!(alias->flags2 & 0x40000000))
				continue;
			if (voice.unknown88)
			{
				SND_StopImmediate(i);
				continue;
			}
		}
		SND_Fade(i);
		voice.unknownF0 = 1;
	}
}

static int FindPlaybackVoice(int playbackId)
{
	if (playbackId != -1)
		for (int i = 0; i < 96; ++i)
			if (g_snd.voice[i].playbackId == playbackId)
				return i;
	return -1;
}

// 14265D620
void SNDL_StopPlayback(int playbackId)
{
	const int index = FindPlaybackVoice(playbackId);
	if (index < 0)
		return;
	const int secondary = g_snd.voice[index].secondaryId;
	if (secondary != -1)
		SNDL_StopPlayback(secondary);
	SND_Stop(index);
}

// 14265E310
int SNDL_GetPlaybackTime(int playbackId)
{
	const int index = FindPlaybackVoice(playbackId);
	if (index < 0)
		return 0;
	const SndVoice &voice = g_snd.voice[index];
	if (!voice.frameRate)
		return 0;
	return static_cast<int>(voice.played * 1000.0 / voice.frameRate);
}
