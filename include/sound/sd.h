// sound/sd.h: Store audio driver state.
#pragma once

struct sd_decoder;
struct sd_decoder_interface
{
	char pad00[0x48];
	int (*Free)(sd_decoder *);
	int (*Create)(sd_decoder *);
	void (*Frame)();
	void (*ThreadUpdate)();
	char pad68[8];
};

struct sd_voice
{
	char pad00[0x1F0];
};

struct sd_voice_param
{
	int state;
	sd_voice_param *next;
};

struct SdGlobals
{
	char pad00[0x3420];
	sd_decoder_interface decoderInterfaces[11];  // +0x3420
	char pad38F0[0xDA5500 - 0x38F0];
	volatile int decodeThreadActive;             // +0xDA5500
	char padDA5504[4];
	float decodeProcessTime;
	float decodeThreadWaitTime;
	void *decodeEvent;
	sd_voice_param *voiceParamFreeList;          // +0xDA5518
	char padDA5520[0xDBE180 - 0xDA5520];
	sd_voice voicePool[144];                     // +0xDBE180
	int voiceYearnsToBeFree[144];                // +0xDCF880
	char padDCFAC0[0x40];
	sd_voice_param *voiceNewParam[144];          // +0xDCFB00
	sd_voice_param *voiceParam[144];             // +0xDCFF80
	char padDD0400[0x1096280 - 0xDD0400];
	sd_voice *voices[96];                        // +0x1096280
	char pad1096580[0x80];
	int voiceParamInUse;                         // +0x1096600
};
static_assert(__builtin_offsetof(SdGlobals, voicePool) == 0xDBE180, "driver voices");
static_assert(__builtin_offsetof(SdGlobals, voiceParamInUse) == 0x1096600, "voice parameters");
extern SdGlobals g_sd;
