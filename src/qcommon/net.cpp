// qcommon/net.cpp (reconstructed): network statistics for the UI. Names and path from the PS4 symbol builds.
#include <windows.h>
#include "lui/ui_datamodel.h"
#include "win32/win_input.h"

enum { NETSTATS_COUNT = 5, NETSTATS_SECONDS = 60 };

extern int s_nextTick;                                                // 1431633DC: -1 until net stats start
extern volatile long s_netstatsPerMin[NETSTATS_SECONDS][NETSTATS_COUNT];  // 1590B09B0: per-second samples
extern unsigned short s_uiModels[NETSTATS_COUNT];                     // 1590B0998: the UI model of each stat
extern unsigned int s_averageTypes[1];                                // 1590B0994: bit i: stat i is averaged
extern int s_currSecond;                                              // 1590B09AC: seconds counted so far

// 1422417C0  qcommon/net.cpp
// Once a second: publishes each stat's total over the last minute (or its average, for the stats so marked) to its
// UI model, then clears the next second's samples.
void NetStats_Frame()
{
	if (s_nextTick == -1)
		return;
	if (Sys_Milliseconds() < s_nextTick)
		return;
	for (int stat = 0; stat < NETSTATS_COUNT; ++stat)
	{
		int value = 0;
		for (int second = 0; second < NETSTATS_SECONDS; ++second)
			value = (int)((unsigned int)value + (unsigned int)s_netstatsPerMin[second][stat]);  // wraps, as the original
		if (s_averageTypes[stat >> 5] & (1u << (stat & 31)))
		{
			int count = s_currSecond + 1;
			value /= count <= NETSTATS_SECONDS ? count : NETSTATS_SECONDS;
		}
		unsigned short model = s_uiModels[stat];
		if (model)
		{
			UIModelData *data = &s_modelNodePool[model].data;
			if (data->dataType != UI_MODEL_DT_INT || data->integer != value)
			{
				data->dataType = UI_MODEL_DT_INT;
				data->integer = value;
				UI_Model_NotifySubscriptions(model);
			}
		}
	}
	int next = (s_currSecond + 1) % NETSTATS_SECONDS;
	for (int stat = 0; stat < NETSTATS_COUNT; ++stat)
		__atomic_exchange_n(&s_netstatsPerMin[next][stat], 0, __ATOMIC_SEQ_CST);  // InterlockedExchange
	++s_currSecond;
	s_nextTick = Sys_Milliseconds() + 1000;
}
