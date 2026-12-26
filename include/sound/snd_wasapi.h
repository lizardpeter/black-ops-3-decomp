// sound/snd_wasapi.h: the sound mixer's output through WASAPI. The original's file name isn't known.
// Everything here runs on the mixer's thread (14265A120), except the notifications that set unk_14D7FA920.
#pragma once

#include <windows.h>
#include <dxgi.h>

struct SndWaveFormat   // WAVEFORMATEXTENSIBLE, packed
{
	unsigned short formatTag;       // +0x00  1 PCM, 3 float, 0xFFFE see subFormat
	unsigned short channels;        // +0x02
	unsigned int samplesPerSecond;  // +0x04
	unsigned int bytesPerSecond;    // +0x08
	unsigned short blockAlign;      // +0x0C
	unsigned short bitsPerSample;   // +0x0E
	unsigned short size;            // +0x10
	unsigned short validBits;       // +0x12
	unsigned int channelMask;       // +0x14
	unsigned long long subFormat[2];  // +0x18
};
static_assert(sizeof(SndWaveFormat) == 0x28, "WAVEFORMATEXTENSIBLE");

enum
{
	SND_MIX_FRAMES = 256,           // the mixer makes blocks of this many frames
	SND_MIX_RATE = 48000,           // at this rate
};

enum SndComSlot : unsigned int
{
	SND_QueryInterface = 0,
	SND_Release = 2,
	ENUMERATOR_GetDefaultAudioEndpoint = 4,
	ENDPOINT_Activate = 3,
	CLIENT_Initialize = 3,
	CLIENT_GetBufferSize = 4,
	CLIENT_GetCurrentPadding = 6,
	CLIENT_GetMixFormat = 8,
	CLIENT_GetDevicePeriod = 9,     // public
	CLIENT_Start = 10,
	CLIENT_Stop = 11,
	CLIENT_SetEventHandle = 13,
	CLIENT_GetService = 14,
	CLIENT3_GetSharedModeEnginePeriod = 18,         // public
	CLIENT3_GetCurrentSharedModeEnginePeriod = 19,  // public
	CLIENT3_InitializeSharedAudioStream = 20,       // public
	RENDER_GetBuffer = 3,
	RENDER_ReleaseBuffer = 4,
	SESSION_RegisterAudioSessionNotification = 10,
};

extern int unk_14D7FA920;            // the default device changed: open it again
extern int unk_14D7FA924;            // no device is to be opened
extern int unk_14D7FA928;            // a device was opened again
extern long long unk_14D7FA930;
extern unsigned int unk_14D7FA938;   // the device's buffer, in frames
extern int unk_14D7FA93C;            // the device takes 16-bit samples, not floats
extern void *unk_14D7FA940;          // the event the device sets when it has taken a period of sound
extern SndWaveFormat *unk_14D7FA948;
extern void *unk_14D7FA968[2];       // the session's notifications: an object whose vtable is here
extern void *unk_14D7FA978;          // IMMDevice, null without a device
extern void *unk_14D7FA980;          // IAudioClient
extern void *unk_14D7FA988;          // IAudioRenderClient
extern void *unk_14D7FA990;          // IAudioSessionControl
extern float unk_14D7FA998;
extern float unk_14D7FAA00[0x2000];  // downmixed samples
extern float unk_14D802A04;          // the resampler's state, for devices of other rates
extern unsigned long long unk_14D802A10[2], unk_14D802A20[2];
extern float unk_14D802A80[0x2000];  // eight channels at the output rate
extern int unk_14C76769C;            // turns of the mixer
extern long long unk_15A122CF8;

void sub_142345010();                // closes the device
void sub_1423450B0();                // opens the default one
bool sub_142345BE0();                // whether the mixer should make another block

extern "C" int CoCreateInstance(const GUID &clsid, void *outer, unsigned int context, const GUID &iid, void **out);
extern "C" void CoTaskMemFree(void *memory);

extern const GUID CLSID_MMDeviceEnumerator, IID_IMMDeviceEnumerator, IID_IAudioClient, IID_IAudioRenderClient, IID_IAudioSessionControl;

// Eight interleaved channels. The previous frame and fractional position carry between mixer blocks.
unsigned int sub_142344D10(unsigned int rate, float step, const float *input, float *output, float *phase, float *previous);

extern float unk_14D748480[3][8 * SND_MIX_FRAMES];  // three inputs to the final mix
extern float unk_14D74E480[8 * SND_MIX_FRAMES];
extern int unk_14D802A00;
void sub_1423453A0();  // mix and submit a block
