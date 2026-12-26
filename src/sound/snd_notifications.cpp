#include "sound/snd_notifications.h"

#include "gfx_d3d/com_call.h"
#include "sound/snd_wasapi.h"

static const GUID unknownId = {0, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID deviceId = {0x7991EEC9, 0x7E89, 0x4D85, {0x83, 0x90, 0x6C, 0x70, 0x3C, 0xEC, 0x60, 0xC0}};
static const GUID sessionId = {0x24918ACC, 0x64B3, 0x37C1, {0x8C, 0xA9, 0x74, 0xA6, 0x6E, 0x99, 0x57, 0xA8}};

static bool SameId(const GUID &a, const GUID &b)
{
	if (a.Data1 != b.Data1 || a.Data2 != b.Data2 || a.Data3 != b.Data3)
		return false;
	for (int i = 0; i < 8; ++i)
		if (a.Data4[i] != b.Data4[i])
			return false;
	return true;
}

// 142344EB0
HRESULT CWinAudioDeviceNotifier::QueryInterface(const GUID &iid, void **out)
{
	if (SameId(iid, unknownId) || SameId(iid, deviceId))
	{
		ComCall<unsigned long>(this, UNK_AddRef);
		*out = this;
		return 0;
	}
	*out = nullptr;
	return 0x80004002;  // E_NOINTERFACE
}

// 142344E90
unsigned long CWinAudioDeviceNotifier::AddRef()
{
	return __atomic_add_fetch(&references, 1u, __ATOMIC_SEQ_CST);
}

// 142344EA0
unsigned long CWinAudioDeviceNotifier::Release()
{
	return __atomic_sub_fetch(&references, 1u, __ATOMIC_SEQ_CST);
}

// 142344F80
HRESULT CAudioSessionNotifier::QueryInterface(const GUID &iid, void **out)
{
	if (!out)
		return 0x80004003;  // E_POINTER
	*out = nullptr;
	if (!SameId(iid, unknownId) && !SameId(iid, sessionId))
		return 0x80004002;
	*out = this;
	ComCall<unsigned long>(this, UNK_AddRef);
	return 0;
}

// 142344FF0
unsigned long CAudioSessionNotifier::AddRef()
{
	return __atomic_add_fetch(&references, 1u, __ATOMIC_SEQ_CST);
}

// 142345000
unsigned long CAudioSessionNotifier::Release()
{
	return __atomic_sub_fetch(&references, 1u, __ATOMIC_SEQ_CST);
}

// 142344F20
HRESULT CWinAudioDeviceNotifier::OnDefaultDeviceChanged(int flow, int role, const wchar_t *device)
{
	if (flow == 0 && role == 0)  // eRender, eConsole
	{
		unk_14D7FA920 = 1;
		SetEvent(unk_14D7FA940);
	}
	return 0;
}

// 142344F50
HRESULT CAudioSessionNotifier::OnSessionDisconnected(int reason)
{
	if (reason == 0 || reason == 2)  // device removal or format change
	{
		unk_14D7FA920 = 1;
		SetEvent(unk_14D7FA940);
	}
	return 0;
}

// The other endpoint and session events acknowledge the notification without waking the mixer.

// 142344C90
HRESULT CWinAudioDeviceNotifier::OnDeviceStateChanged(const wchar_t *, unsigned long)
{
	return 0;
}

// 142344C70
HRESULT CWinAudioDeviceNotifier::OnDeviceAdded(const wchar_t *)
{
	return 0;
}

// 142344C80
HRESULT CWinAudioDeviceNotifier::OnDeviceRemoved(const wchar_t *)
{
	return 0;
}

// 142344CA0
HRESULT CWinAudioDeviceNotifier::OnPropertyValueChanged(const wchar_t *, SndPropertyKey)
{
	return 0;
}

// 142658240
HRESULT CAudioSessionNotifier::OnDisplayNameChanged(const wchar_t *, const GUID *)
{
	return 0;
}

// 142658250
HRESULT CAudioSessionNotifier::OnIconPathChanged(const wchar_t *, const GUID *)
{
	return 0;
}

// 142658260
HRESULT CAudioSessionNotifier::OnSimpleVolumeChanged(float, BOOL, const GUID *)
{
	return 0;
}

// 142658270
HRESULT CAudioSessionNotifier::OnChannelVolumeChanged(unsigned int, float *, unsigned int, const GUID *)
{
	return 0;
}

// 142658280
HRESULT CAudioSessionNotifier::OnGroupingParamChanged(const GUID *, const GUID *)
{
	return 0;
}

// 142658290
HRESULT CAudioSessionNotifier::OnStateChanged(int)
{
	return 0;
}

// 142344CB0
// The deleting destructor in the slot after the eight IMMNotificationClient methods.
extern void *unk_142F67AE0[];
void sub_142CFDB50(void *memory, unsigned long long size);

CWinAudioDeviceNotifier *CWinAudioDeviceNotifier::Destroy(unsigned int flags)
{
	vtable = unk_142F67AE0;
	if (enumerator)
	{
		ComCall<HRESULT>(enumerator, 7, this);  // UnregisterEndpointNotificationCallback
		ComCall<unsigned long>(enumerator, UNK_Release);
		enumerator = nullptr;
	}
	if (flags & 1)
		sub_142CFDB50(this, sizeof(*this));
	return this;
}
