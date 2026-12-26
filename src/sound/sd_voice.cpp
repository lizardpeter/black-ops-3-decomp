#include "sound/sd.h"

// 14265BE10
// Consume a pending parameter change. The caller only visits voices that
// already have a current parameter block.
void sub_14265BE10(sd_voice *voice)
{
	const int index = voice - g_sd.voicePool;
	sd_voice_param **pending = &g_sd.voiceNewParam[index];
	if (!__atomic_load_n(pending, __ATOMIC_RELAXED))
		return;

	sd_voice_param *next;
	do
	{
		next = __atomic_load_n(pending, __ATOMIC_RELAXED);
	} while (!__atomic_compare_exchange_n(pending, &next, static_cast<sd_voice_param *>(nullptr),
	                                      false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
	if (!next)
		return;

	sd_voice_param *old = g_sd.voiceParam[index];
	old->state = 0;
	sd_voice_param *head;
	do
	{
		head = __atomic_load_n(&g_sd.voiceParamFreeList, __ATOMIC_RELAXED);
		old->next = head;
	} while (!__atomic_compare_exchange_n(&g_sd.voiceParamFreeList, &head, old,
	                                      false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
	__atomic_sub_fetch(&g_sd.voiceParamInUse, 1, __ATOMIC_SEQ_CST);
	g_sd.voiceParam[index] = next;
}
