// The sound mixer's output device (sound/snd_wasapi.h): the default one, through WASAPI in shared mode.

#include "sound/snd_wasapi.h"

#include <string.h>

#include "gfx_d3d/com_call.h"

const GUID CLSID_MMDeviceEnumerator = {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
const GUID IID_IMMDeviceEnumerator = {0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
const GUID IID_IAudioClient = {0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
const GUID IID_IAudioRenderClient = {0xF294ACFC, 0x3146, 0x4483, {0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2}};
const GUID IID_IAudioSessionControl = {0xF4B1A599, 0x7266, 0x4319, {0xA8, 0xCA, 0xE7, 0x0A, 0xCB, 0x11, 0xE8, 0xCD}};

static const unsigned long long SUBTYPE_TAIL = 0x719B3800AA000080ull;  // of KSDATAFORMAT_SUBTYPE_PCM and _IEEE_FLOAT

// 142345010
void sub_142345010()
{
	if (unk_14D7FA948)
	{
		CoTaskMemFree(unk_14D7FA948);
		unk_14D7FA948 = nullptr;
	}
	if (unk_14D7FA990)
	{
		// registers again rather than unregistering (slot 11): the session then keeps the notifications
		ComCall<int>(unk_14D7FA990, SESSION_RegisterAudioSessionNotification, &unk_14D7FA968);
		ComCall<int>(unk_14D7FA990, SND_Release);
		unk_14D7FA990 = nullptr;
	}
	if (unk_14D7FA980)
	{
		ComCall<int>(unk_14D7FA980, CLIENT_Stop);
		ComCall<int>(unk_14D7FA980, SND_Release);
		unk_14D7FA980 = nullptr;
	}
	if (unk_14D7FA978)
	{
		ComCall<int>(unk_14D7FA978, SND_Release);
		unk_14D7FA978 = nullptr;
	}
}

static bool OpenClient()
{
	if (ComCall<int>(unk_14D7FA978, ENDPOINT_Activate, &IID_IAudioClient, 1u, (void *)nullptr, &unk_14D7FA980) < 0)
		return false;
	if (ComCall<int>(unk_14D7FA980, CLIENT_GetMixFormat, &unk_14D7FA948) < 0)
		return false;
	const SndWaveFormat *format = unk_14D7FA948;
	if (format->formatTag == 1 || (format->formatTag == 0xFFFE && format->subFormat[0] == 0x0010000000000001ull && format->subFormat[1] == SUBTYPE_TAIL))
	{
		if (format->bitsPerSample != 16)
			return false;
		unk_14D7FA93C = 1;
	}
	else if (format->formatTag == 3 || (format->formatTag == 0xFFFE && format->subFormat[0] == 0x0010000000000003ull && format->subFormat[1] == SUBTYPE_TAIL))
	{
		unk_14D7FA93C = 0;
	}
	else
	{
		return false;
	}
	if (format->samplesPerSecond < 44100 || format->samplesPerSecond > 192000)
		return false;
	// shared, driven by the event, its volume not remembered, 25 ms
	if (ComCall<int>(unk_14D7FA980, CLIENT_Initialize, 0u, 0xC0000u, 250000ll, 0ll, format, (void *)nullptr) < 0)
		return false;
	if (ComCall<int>(unk_14D7FA980, CLIENT_SetEventHandle, unk_14D7FA940) < 0 || ComCall<int>(unk_14D7FA980, CLIENT_GetBufferSize, &unk_14D7FA938) < 0)
		return false;
	if (ComCall<int>(unk_14D7FA980, CLIENT_GetService, &IID_IAudioRenderClient, &unk_14D7FA988) < 0)
		return false;
	if (ComCall<int>(unk_14D7FA980, CLIENT_GetService, &IID_IAudioSessionControl, &unk_14D7FA990) < 0)
		return false;
	if (ComCall<int>(unk_14D7FA990, SESSION_RegisterAudioSessionNotification, &unk_14D7FA968) < 0)
		return false;
	void *space;
	if (ComCall<int>(unk_14D7FA988, RENDER_GetBuffer, unk_14D7FA938, &space) < 0)
		return false;
	if (ComCall<int>(unk_14D7FA988, RENDER_ReleaseBuffer, unk_14D7FA938, 2u) < 0)  // full of silence
		return false;
	return ComCall<int>(unk_14D7FA980, CLIENT_Start) >= 0;
}

// 1423450B0
void sub_1423450B0()
{
	unk_14D7FA930 = 0;
	unk_14D7FA980 = nullptr;
	unk_14D7FA988 = nullptr;
	unk_14D7FA998 = 1.0f;
	unk_14D7FA938 = 0;
	unk_14D7FA93C = 0;
	unk_14D7FA948 = nullptr;
	unk_14D7FA978 = nullptr;
	memset(unk_14D7FAA00, 0, sizeof(unk_14D7FAA00));
	unk_14D802A10[0] = unk_14D802A10[1] = 0;
	unk_14D802A04 = 0.0f;
	unk_14D802A20[0] = unk_14D802A20[1] = 0;
	memset(unk_14D802A80, 0, sizeof(unk_14D802A80));
	void *enumerator;
	if (CoCreateInstance(CLSID_MMDeviceEnumerator, nullptr, 1, IID_IMMDeviceEnumerator, &enumerator) < 0)
		return;
	const int result = ComCall<int>(enumerator, ENUMERATOR_GetDefaultAudioEndpoint, 0u, 0u, &unk_14D7FA978);
	ComCall<int>(enumerator, SND_Release);
	if (result >= 0 && !OpenClient())
		sub_142345010();
}

// 142345BE0
bool sub_142345BE0()
{
	if (!unk_14D7FA978)
	{
		if (unk_14D7FA920)
		{
			Sleep(10);
			unk_14D7FA920 = 0;
			sub_142345010();
			if (!unk_14D7FA924)
				sub_1423450B0();
			unk_14D7FA928 = 1;
		}
		// without a device the mixer goes on, a block every 5 ms
		if (unk_15A122CF8 != unk_14C76769C)
		{
			Sleep(5);
			unk_15A122CF8 = unk_14C76769C;
		}
		return true;
	}
	// a block at the device's rate, and never less than one at the mixer's
	int needed = (int)(unk_14D7FA948->samplesPerSecond * SND_MIX_FRAMES / SND_MIX_RATE);
	if (needed < SND_MIX_FRAMES)
		needed = SND_MIX_FRAMES;
	unsigned int padding;
	if (ComCall<int>(unk_14D7FA980, CLIENT_GetCurrentPadding, &padding) < 0)
		return false;
	return unk_14D7FA938 - padding >= (unsigned int)needed;
}

// 142344D10
// The first interval bridges the block boundary. It advances the same index as the
// rest, so the interval between input frames 0 and 1 is skipped.
unsigned int sub_142344D10(unsigned int rate, float step, const float *input, float *output, float *phase, float *previous)
{
	float fraction = *phase;
	unsigned int written = 0;
	int frame = 0;
	while (frame < SND_MIX_FRAMES - 1)
	{
		const float *start = frame ? input + 8 * frame : previous;
		const float *end = frame ? start + 8 : input;
		while (fraction < 1.0f)
		{
			for (int c = 0; c < 8; ++c)
				output[8 * written + c] = (1.0f - fraction) * start[c] + fraction * end[c];
			++written;
			fraction += step;
		}
		while (fraction >= 1.0f)
		{
			fraction -= 1.0f;
			++frame;
		}
	}
	memcpy(previous, input + 8 * (SND_MIX_FRAMES - 1), 8 * sizeof(float));
	*phase = fraction;
	return written;
}
