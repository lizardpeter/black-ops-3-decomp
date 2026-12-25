// P0108: less delay between the mixer and the speakers (B0160). docs/sound.md.
//
// The original asks for a 25 ms buffer and fills it whenever a block fits, so each sound waits behind some 20 to 25 ms of
// others. Here:
// - The device is asked for the shortest period its driver has (IAudioClient3, Windows 10 and later). Windows' own HD Audio
//   driver goes down to 2.7 ms from the usual 10. Drivers that have only the usual one are opened as the original does.
// - Whatever the period, only what is needed is kept waiting: a block of the mixer's, a period of the device's, and a margin
//   for being late. When the device runs dry the margin grows, up to the whole buffer; when that isn't enough either, the
//   device is opened again with a period twice as long, up to the usual one and the original's buffer.
// - The mixer's thread is known to Windows as an audio thread, so that other work doesn't hold it up.
//
// snd_lowLatency 0 fills the whole buffer again. sub_142345010, which closes the device, is the original.

#include "sound/snd_wasapi.h"
#include "sound/snd_quit.h"

#include <mmsystem.h>
#include <string.h>

#include "gfx_d3d/com_call.h"
#include "../sound/snd_wasapi.h"
#include "universal/dvar.h"

const dvar_t *snd_lowLatency;

static const GUID IID_IAudioClient3_ = {0x7ED4EE07, 0x8E67, 0x4CD4, {0x8C, 0x1A, 0x2B, 0x7A, 0x59, 0x87, 0xAD, 0x42}};
static const int PERIODICITY_LOCKED = (int)0x88890028;  // AUDCLNT_E_ENGINE_PERIODICITY_LOCKED: another program chose the period

static unsigned int s_period;        // frames the device takes at a time
static unsigned int s_leastPeriod;   // shorter ones made it run dry
static unsigned int s_margin;        // frames kept waiting beyond a block and a period
static bool s_short;                 // that is less than the usual
static bool s_empty;                 // the device had nothing left when last asked
static DWORD s_asked;                // when that was

static bool LowLatency()
{
	return !snd_lowLatency || Dvar_GetBool(snd_lowLatency);  // the device may be opened before the dvars are there
}

static unsigned int PerMixedFrames(const SndWaveFormat *format, unsigned int frames)
{
	return (unsigned int)((unsigned long long)format->samplesPerSecond * frames / SND_MIX_RATE);
}

// What the mixer makes at a time, at the device's rate, as the original reckons it
static unsigned int BlockFrames(const SndWaveFormat *format)
{
	const int block = (int)(format->samplesPerSecond * SND_MIX_FRAMES / SND_MIX_RATE);
	return block < SND_MIX_FRAMES ? SND_MIX_FRAMES : (unsigned int)block;
}

static void NameThread()
{
	static bool s_named;
	if (s_named)
		return;
	s_named = true;
	typedef HANDLE (*AvSetMmThreadCharacteristicsA_t)(const char *task, DWORD *index);
	HMODULE avrt = LoadLibraryA("avrt.dll");
	AvSetMmThreadCharacteristicsA_t set = avrt ? (AvSetMmThreadCharacteristicsA_t)GetProcAddress(avrt, "AvSetMmThreadCharacteristicsA") : nullptr;
	DWORD index = 0;
	if (set)
		set("Pro Audio", &index);  // for as long as the thread lives
}

static void ReleaseClient()
{
	if (unk_14D7FA980)
		ComCall<int>(unk_14D7FA980, SND_Release);
	unk_14D7FA980 = nullptr;
}

static bool Activate(const GUID &interfaceId)
{
	ReleaseClient();
	return ComCall<int>(unk_14D7FA978, ENDPOINT_Activate, &interfaceId, 1u, (void *)nullptr, &unk_14D7FA980) >= 0;
}

static bool KnownFormat(const SndWaveFormat *format)
{
	static const unsigned long long tail = 0x719B3800AA000080ull;  // of KSDATAFORMAT_SUBTYPE_PCM and _IEEE_FLOAT
	const auto Is = [&](unsigned int tag) {
		return format->formatTag == tag || (format->formatTag == 0xFFFE && format->subFormat[0] == (0x0010000000000000ull | tag) && format->subFormat[1] == tail);
	};
	unk_14D7FA93C = Is(1);
	return (unk_14D7FA93C ? format->bitsPerSample == 16 : Is(3)) && format->samplesPerSecond >= 44100 && format->samplesPerSecond <= 192000;
}

// The client, which is an IAudioClient3, with a period shorter than the usual one. Otherwise there may be no client left.
static bool InitializeShort(const SndWaveFormat *format)
{
	unsigned int usual, step, shortest, longest;
	if (ComCall<int>(unk_14D7FA980, CLIENT3_GetSharedModeEnginePeriod, format, &usual, &step, &shortest, &longest) < 0)
		return false;
	// Less than half a block gains next to nothing, as the mixer makes whole ones
	const unsigned int block = BlockFrames(format);
	unsigned int first = s_leastPeriod > block / 2 ? s_leastPeriod : block / 2;
	if (step)
		first = (first + step - 1) / step * step;
	bool mayChoose = true;
	for (unsigned int period = first > shortest ? first : shortest; period < usual && period >= s_leastPeriod;)
	{
		const int result = ComCall<int>(unk_14D7FA980, CLIENT3_InitializeSharedAudioStream, 0x40000u, period, format, (void *)nullptr);
		if (result >= 0)
		{
			// Windows makes the buffer to suit the period: it has to hold a block besides, and another to spare
			unsigned int size;
			if (ComCall<int>(unk_14D7FA980, CLIENT_GetBufferSize, &size) >= 0 && size >= block * 2 + period)
			{
				s_period = period;
				s_short = true;
				return true;
			}
		}
		else if (result == PERIODICITY_LOCKED && mayChoose)
		{
			mayChoose = false;  // another program's period, if that is a short one too
			SndWaveFormat *current = nullptr;
			unsigned int theirs = 0;
			const int asked = ComCall<int>(unk_14D7FA980, CLIENT3_GetCurrentSharedModeEnginePeriod, &current, &theirs);
			if (current)
				CoTaskMemFree(current);
			if (asked < 0 || !Activate(IID_IAudioClient3_))
				return false;
			period = theirs;
			continue;
		}
		if (!mayChoose || !Activate(IID_IAudioClient3_))  // a client is only initialized once
			return false;
		period *= 2;
	}
	return false;
}

// As the original: shared, driven by the event, its volume not remembered, 25 ms
static bool InitializeUsual(const SndWaveFormat *format)
{
	if (ComCall<int>(unk_14D7FA980, CLIENT_Initialize, 0u, 0xC0000u, 250000ll, 0ll, format, (void *)nullptr) < 0)
		return false;
	long long usual = 0, shortest = 0;
	if (ComCall<int>(unk_14D7FA980, CLIENT_GetDevicePeriod, &usual, &shortest) < 0 || usual <= 0 || usual > 250000)
		usual = 100000;
	s_short = false;
	s_period = (unsigned int)((usual * format->samplesPerSecond + 9999999) / 10000000);
	return true;
}

// How much is kept waiting for the device
static unsigned int QueueFrames()
{
	const unsigned int block = BlockFrames(unk_14D7FA948);
	const unsigned int queue = block + s_period + s_margin;
	return !LowLatency() || queue > unk_14D7FA938 ? unk_14D7FA938 : queue;
}

static bool OpenClient()
{
	const bool newer = LowLatency() && Activate(IID_IAudioClient3_);
	if (!newer && !Activate(IID_IAudioClient))
		return false;
	if (ComCall<int>(unk_14D7FA980, CLIENT_GetMixFormat, &unk_14D7FA948) < 0 || !KnownFormat(unk_14D7FA948))
		return false;
	const SndWaveFormat *format = unk_14D7FA948;
	if (!(newer && InitializeShort(format)) && (!Activate(IID_IAudioClient) || !InitializeUsual(format)))
		return false;
	if (ComCall<int>(unk_14D7FA980, CLIENT_SetEventHandle, unk_14D7FA940) < 0 || ComCall<int>(unk_14D7FA980, CLIENT_GetBufferSize, &unk_14D7FA938) < 0)
		return false;
	if (ComCall<int>(unk_14D7FA980, CLIENT_GetService, &IID_IAudioRenderClient, &unk_14D7FA988) < 0)
		return false;
	if (ComCall<int>(unk_14D7FA980, CLIENT_GetService, &IID_IAudioSessionControl, &unk_14D7FA990) < 0)
		return false;
	if (ComCall<int>(unk_14D7FA990, SESSION_RegisterAudioSessionNotification, &unk_14D7FA968) < 0)
		return false;
	s_margin = PerMixedFrames(format, SND_MIX_FRAMES / 2);
	s_empty = true;
	s_asked = timeGetTime();
	const unsigned int silence = QueueFrames();
	void *space;
	if (ComCall<int>(unk_14D7FA988, RENDER_GetBuffer, silence, &space) < 0 || ComCall<int>(unk_14D7FA988, RENDER_ReleaseBuffer, silence, 2u) < 0)
		return false;
	return ComCall<int>(unk_14D7FA980, CLIENT_Start) >= 0;
}

// 1423450B0
void sub_1423450B0()
{
	NameThread();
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
		// P0109: the mixer only sees that it is to stop once it has made as many blocks as it should, and here that was never
		if (!unk_14C767694)
			return false;
		if (unk_14D7FA920)
		{
			Sleep(10);
			unk_14D7FA920 = 0;
			sub_142345010();
			if (!unk_14D7FA924)
				sub_1423450B0();
			unk_14D7FA928 = 1;
		}
		if (unk_15A122CF8 != unk_14C76769C)
		{
			Sleep(5);
			unk_15A122CF8 = unk_14C76769C;
		}
		return true;
	}
	const unsigned int block = BlockFrames(unk_14D7FA948);
	unsigned int padding;
	if (ComCall<int>(unk_14D7FA980, CLIENT_GetCurrentPadding, &padding) < 0)
		return false;
	const DWORD now = timeGetTime();
	if (padding)
	{
		s_empty = false;
	}
	else if (!s_empty)
	{
		// Ran dry. After being held up for longer than the whole buffer lasts nothing would have helped, so that doesn't count (the clock
		// goes by milliseconds).
		s_empty = true;
		if ((unsigned long long)(now - s_asked) * unk_14D7FA948->samplesPerSecond <= unk_14D7FA938 * 1000ull + unk_14D7FA948->samplesPerSecond)
		{
			if (QueueFrames() < unk_14D7FA938)
			{
				s_margin += PerMixedFrames(unk_14D7FA948, SND_MIX_FRAMES / 2);
			}
			else if (s_short)
			{
				s_leastPeriod = s_period * 2;
				unk_14D7FA920 = 1;  // the mixer's thread opens it again, as when the default device changes
			}
		}
	}
	s_asked = now;
	return (int)(QueueFrames() - padding) >= (int)block;
}
