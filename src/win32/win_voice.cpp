// win32/win_voice.cpp: the recording devices voice chat saves, sets and restores. No BO3 build with symbols has it:
// black-ops-2-decomp's names (as modern-warfare-3-decomp uses them), the Store build's code.
//
// Voice_Init (141EE8070) registers winvoice_mic_mute (hash 0xB44DF883, off) and winvoice_mic_reclevel (0x63D3B49C,
// 0-65535, 65535 = 100%), calls Mixer_InitWaveInLineInfo, then sets every saved line's record level to
// winvoice_mic_reclevel (Mixer_SetRecordLevel, 141EEAA00) and its mute state to winvoice_mic_mute
// (Mixer_SetMuteState, 141EEAB60). The voice frame (141EE9F50) sets the level again whenever the dvar changes (the
// settings menu's microphone level, 14171DF60, writes it), and only Voice_Shutdown (141EE8580) puts the saved level
// and mute state back. Every one of those loops walks this table, so it decides which devices the game changes
// (B0099).
#include <string.h>
#include <mmsystem.h>
#include <windows.h>

#include "client/client.h"
#include "universal/dvar.h"
#include "universal/sys_critsect.h"
#include "win32/win_voice.h"
#include "win32/win_voice_frames.h"

// Reads one control (volume or mute) of a mixer line, or `failed`. Inlined twice into Mixer_InitWaveInLineInfo
// (black-ops-2-decomp's Mixer_GetRecordLevel and Mixer_GetMuteState).
static inline int Mixer_GetLineControl(UINT mixerID, DWORD lineID, DWORD controlType, int failed)
{
	HMIXER mixer;
	if (mixerOpen(&mixer, mixerID, 0, 0, 0) != MMSYSERR_NOERROR)
		return failed;
	MIXERLINEA line;
	line.cbStruct = sizeof(line);
	line.dwLineID = lineID;
	if (mixerGetLineInfoA((HMIXEROBJ)mixer, &line, MIXER_GETLINEINFOF_LINEID) == MMSYSERR_NOERROR)
	{
		MIXERCONTROLA control;
		MIXERLINECONTROLSA lineControls;
		lineControls.cbStruct = sizeof(lineControls);
		lineControls.dwLineID = line.dwLineID;
		lineControls.dwControlType = controlType;
		lineControls.cControls = 1;
		lineControls.cbmxctrl = sizeof(control);
		lineControls.pamxctrl = &control;
		if (mixerGetLineControlsA((HMIXEROBJ)mixer, &lineControls, MIXER_GETLINECONTROLSF_ONEBYTYPE) == MMSYSERR_NOERROR)
		{
			int value;
			MIXERCONTROLDETAILS details;
			details.cbStruct = sizeof(details);
			details.dwControlID = control.dwControlID;
			details.cChannels = 1;
			details.hwndOwner = 0;
			details.cbDetails = sizeof(value);
			details.paDetails = &value;
			if (mixerGetControlDetailsA((HMIXEROBJ)mixer, &details, MIXER_GETCONTROLDETAILSF_VALUE) == MMSYSERR_NOERROR)
			{
				mixerClose(mixer);
				return value;
			}
		}
	}
	mixerClose(mixer);
	return failed;
}

// 141EEA680  win32/win_voice.cpp
// Saves the wave-in destination line of every mixer with its record level and mute state. B0100: nothing stops it
// at MAX_WAVEIN_LINES; a ninth line is written past the table.
void Mixer_InitWaveInLineInfo()
{
	memset(s_waveInLineInfo, 0, sizeof(s_waveInLineInfo));
	UINT mixerDevCount = mixerGetNumDevs();
	if (!mixerDevCount || !waveInGetNumDevs())
		return;
	WaveInLineInfo *info = s_waveInLineInfo;
	for (UINT uMxId = 0; uMxId < mixerDevCount; ++uMxId)
	{
		MIXERCAPSA mixcaps;
		HMIXER phmx;
		if (mixerGetDevCapsA(uMxId, &mixcaps, sizeof(mixcaps)) != MMSYSERR_NOERROR)
			continue;
		if (mixerOpen(&phmx, uMxId, 0, 0, 0) != MMSYSERR_NOERROR)
			continue;
		MIXERLINEA mixerline;
		memset(&mixerline, 0, sizeof(mixerline));
		mixerline.cbStruct = sizeof(mixerline);
		mixerline.dwComponentType = MIXERLINE_COMPONENTTYPE_DST_WAVEIN;
		if (mixerGetLineInfoA((HMIXEROBJ)phmx, &mixerline, MIXER_GETLINEINFOF_COMPONENTTYPE) == MMSYSERR_NOERROR)
		{
			info->mixerID = uMxId;
			info->dstWaveInLineID = mixerline.dwLineID;
			info->oldRecLevel = Mixer_GetLineControl(uMxId, mixerline.dwLineID, MIXERCONTROL_CONTROLTYPE_VOLUME, -1);
			info->oldMuteState = Mixer_GetLineControl(uMxId, mixerline.dwLineID, MIXERCONTROL_CONTROLTYPE_MUTE, 0);
			info->isValid = 1;
			++info;
		}
		mixerClose(phmx);
	}
}

// ---- GameChat2's data frames ------------------------------------------------------------------------------------
// The Store build's voice is GameChat2's: it captures, encodes and decodes, and once a frame hands the game the
// packets it wants sent. Guaranteed (reliable) packets are queued per endpoint for sub_141EE9650, which sends them
// at once; best-effort ones (the audio) are queued for everyone and sent with the client's voice packets
// (sub_141FF5C30 drains them through sub_141EE91E0), but only while the local player holds +talk or winvoice_open_mic
// is set. Original names unknown.

// 141EE98E0  win32/win_voice.cpp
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
		else if (playersKb[0][KB_TALK].active || Dvar_GetBool(winvoice_open_mic))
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
