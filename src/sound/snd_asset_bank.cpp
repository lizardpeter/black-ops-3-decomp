#include "sound/snd_bank.h"

// 142654900
// Passed to qsort by SND_TocCheck and SND_EnqueueLoadedAssets.
int SND_EntryCompare(const void *a, const void *b)
{
	const unsigned int left = ((const SndAssetBankEntry *)a)->id;
	const unsigned int right = ((const SndAssetBankEntry *)b)->id;
	return left > right ? 1 : left < right ? -1 : 0;
}
