#include "sound/snd_notifications.h"

#include "gfx_d3d/com_call.h"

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
