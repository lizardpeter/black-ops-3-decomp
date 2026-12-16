// win32/win_voice.h: the PC voice layer's mixer handling, as far as the reconstruction needs it. No BO3 build with
// symbols has it: names and the layout are black-ops-2-decomp's (its server PDB), as modern-warfare-3-decomp uses
// them, and the Store build's accesses match (records/names.tsv).
#pragma once

struct WaveInLineInfo
{
	int isValid;
	unsigned int mixerID;
	unsigned int dstWaveInLineID;
	int oldRecLevel;   // -1 if it couldn't be read
	int oldMuteState;  // 0 if it couldn't be read
};
static_assert(sizeof(WaveInLineInfo) == 20, "WaveInLineInfo (Store s_waveInLineInfo 1548F7460: 8 x 20 bytes)");

enum
{
	MAX_WAVEIN_LINES = 8,
};

extern WaveInLineInfo s_waveInLineInfo[MAX_WAVEIN_LINES];

void Mixer_InitWaveInLineInfo();
