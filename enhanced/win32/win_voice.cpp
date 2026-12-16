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
// What that leaves (B0101): winvoice_mic_mute and the menu's microphone level no longer do anything, because the
// game's own capture path, where they belong (muting what is sent, scaling the captured samples), isn't
// reconstructed yet.
#include <string.h>

#include "win32/win_voice.h"

void Mixer_InitWaveInLineInfo()
{
	memset(s_waveInLineInfo, 0, sizeof(s_waveInLineInfo));
}
