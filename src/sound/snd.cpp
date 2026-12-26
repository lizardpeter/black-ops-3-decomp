#include "sound/snd.h"
#include "sound/sd.h"

#include <string.h>

static void FadeVoice(SndVoice &voice, float seconds)
{
	voice.aliasFadeOut = true;
	voice.fade.rate = seconds >= 1.192e-7f ? 1.0f / seconds : 0.0f;
	voice.fade.goal = 0.0f;
	if (!voice.fade.rate)
		voice.fade.value = 0.0f;
}

// 1426547B0
void SND_Stop(int voiceIndex)
{
	SndVoice &voice = g_snd.voice[voiceIndex];
	if (voice.alias->assetIdSustain)
		voice.softStop = true;
	else if (voice.alias->fadeOut && voice.played)
		FadeVoice(voice, voice.alias->fadeOut / 1000.0f);
	else
		SND_StopImmediate(voiceIndex);
}

// 142654880
// Store specializes this to 500 ms, the time passed by both callers.
void SND_Fade(int voiceIndex)
{
	SndVoice &voice = g_snd.voice[voiceIndex];
	if (voice.played)
		FadeVoice(voice, 0.5f);
	else
		SND_StopImmediate(voiceIndex);
}

// 1426532B0
void SND_StopDuck(SndDuckActive *duck)
{
	const int index = duck - g_snd.activeDucks;
	for (int &category : g_snd.duckCategoryIndex)
	{
		if (category == index)
		{
			category = -1;
			break;
		}
	}
	if (duck->voice && duck->voice->activeDuck == duck)
	{
		duck->voice->activeDuck = nullptr;
		duck->voice->duck = nullptr;
	}
	memset(duck, 0, sizeof(*duck));
}

static void SND_ResetVoiceInfo(int index)
{
	SndVoice &voice = g_snd.voice[index];
	if (voice.playback)
	{
		SndPlayback *playback = voice.playback;
		--playback->use;
		SND_QueueAdd(&g_snd.CGQ, 0x38, sizeof(playback), &playback);
		voice.playback = nullptr;
		voice.playbackId = -1;
	}
	SndDuckActive *duck = voice.activeDuck;
	if (duck)
	{
		if (voice.paused || duck->effect < 1.52879e-5f)
			SND_StopDuck(duck);
		else if (duck->duck->length == 0.0f)
			duck->endTime = g_snd.time;
	}
	memset(&voice, 0, sizeof(voice));
	g_snd.voiceAliasHash[index] = 0;
	voice.playbackId = voice.secondaryId = -1;
	memset(g_snd.voiceOrigin[index], 0, sizeof(g_snd.voiceOrigin[index]));
}

extern void SND_StopVoicePFutz(int voiceIndex);

// 142650400
void SND_StopImmediate(int voiceIndex)
{
	if (g_snd.voiceAliasHash[voiceIndex])
	{
		SND_StopVoicePFutz(voiceIndex);
		if (g_sd.voices[voiceIndex])
		{
			g_sd.voiceYearnsToBeFree[g_sd.voices[voiceIndex] - g_sd.voicePool] = 1;
			g_sd.voices[voiceIndex] = nullptr;
		}
		SND_ResetVoiceInfo(voiceIndex);
	}
}
