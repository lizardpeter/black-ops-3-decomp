#include "sound/snd_bank.h"

// 142654910
unsigned int SND_AssetBankGetFrameRate(const SndAssetBankEntry *entry)
{
	switch (entry->frameRate)
	{
	case 0: return 8000;
	case 1: return 12000;
	case 2: return 16000;
	case 3: return 24000;
	case 4: return 32000;
	case 5: return 44100;
	case 7: return 96000;
	case 8: return 192000;
	case 6:
	default: return 48000;
	}
}
