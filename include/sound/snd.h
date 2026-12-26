// sound/snd.h: voice management.
#pragma once

#include "sound/snd_globals.h"
#include "sound/snd_bank.h"

void SND_StopImmediate(int voiceIndex);
void SND_Stop(int voiceIndex);
void SND_Fade(int voiceIndex);
