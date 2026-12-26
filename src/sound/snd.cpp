#include "sound/snd.h"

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
