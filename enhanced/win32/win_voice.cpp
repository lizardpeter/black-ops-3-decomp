// P0057: voice chat leaves the Windows recording devices alone (B0099, B0100), as black-ops-2-decomp's P0001 and
// modern-warfare-3-decomp's P0021 do.
//
// The original sets every recording device's level to winvoice_mic_reclevel (100% by default) and its mute state to
// winvoice_mic_mute when voice starts (Voice_Init 141EE8070), sets the level again whenever the dvar changes (the voice
// frame 141EE9F50; the settings menu's microphone level writes the dvar), and restores both only on a clean
// Voice_Shutdown (141EE8580): after a crash or a forced exit the microphone stays at the game's level for every other
// program, and while the game runs its slider moves the Windows microphone level. Every one of those loops walks only
// the lines this function saves, so here it saves none and no device is ever changed, whatever the dvars say. That
// also ends the write past the eight-line table with more than eight devices (B0100).
//
// winvoice_mic_mute mutes the game's own voice instead (P0058, B0101): sub_141EE98E0 below. The menu's microphone
// level (winvoice_mic_reclevel) no longer does anything (B0102).
#include <string.h>

#include "client/client.h"
#include "universal/dvar.h"
#include "universal/sys_critsect.h"
#include "win32/win_voice.h"
#include "win32/win_voice_frames.h"

void Mixer_InitWaveInLineInfo()
{
	memset(s_waveInLineInfo, 0, sizeof(s_waveInLineInfo));
}

// P0058: winvoice_mic_mute mutes the player's voice in the game itself (B0101), as modern-warfare-3-decomp's P0021
// does in its Client_SendVoiceData: while it is set, none of GameChat2's best-effort (audio) packets is queued, so
// nothing the microphone picks up reaches the other players, whether +talk is held or winvoice_open_mic is set.
// Muting at the queue rather than at the send means nothing piles up while muted: unmuting sends only new speech,
// and the queue's drain (sub_141EE91E0) doesn't mark the player as talking. Guaranteed packets (GameChat2's own
// control traffic) are queued as before. Everything else is the faithful sub_141EE98E0 (src/win32/win_voice.cpp).
void sub_141EE98E0(int localClientNum)
{
	if (!s_voiceChatInitialized)
		return;
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_VOICE, SCOPED_CRITSECT_NORMAL);
	Voice_ChatManagerInstance();
	unsigned int frameCount;
	game_chat_data_frame_array frames;
	HRESULT hr = ChatManagerStartProcessingDataFrames(&frameCount, &frames);
	if (hr < 0)
	{
		GameChatFailFastWithInform(hr, L"xbox::services::game_chat_2::chat_manager::start_processing_data_frames");
		__debugbreak();
	}
	VoiceFramePacket packet;
	for (unsigned int i = 0; i < frameCount; ++i)
	{
		const game_chat_data_frame *frame = frames[i];
		if (frame->transport_requirement == game_chat_data_frame_transport_requirement_guaranteed)
			Voice_QueueGuaranteedFrame(frame, &packet);
		else if ((playersKb[0][KB_TALK].active || Dvar_GetBool(winvoice_open_mic)) && !Dvar_GetBool(winvoice_mic_mute))
			Voice_QueueAudioFrame(frame, &packet);
	}
	Voice_ChatManagerInstance();
	hr = ChatManagerFinishProcessingDataFrames(frames);
	if (hr < 0)
	{
		GameChatFailFastWithInform(hr, L"xbox::services::game_chat_2::chat_manager::finish_processing_data_frames");
		__debugbreak();
	}
	sub_141EE9650(localClientNum);
	ScopedCriticalSection_Destruct(&lock);
}
