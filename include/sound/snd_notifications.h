// WASAPI notification objects. Class names from RTTI at 142FAC8C0 and 142FAD540.
// Neither object destroys itself when its reference count reaches zero.
#pragma once

#include <windows.h>
#include <dxgi.h>

struct SndPropertyKey
{
	GUID format;
	unsigned long id;
};

struct CWinAudioDeviceNotifier
{
	void **vtable;            // IMMNotificationClient, 142F67AE0
	unsigned int references;
	void *enumerator;

	HRESULT QueryInterface(const GUID &iid, void **out);
	unsigned long AddRef();
	unsigned long Release();
	HRESULT OnDeviceStateChanged(const wchar_t *device, unsigned long state);
	HRESULT OnDeviceAdded(const wchar_t *device);
	HRESULT OnDeviceRemoved(const wchar_t *device);
	HRESULT OnDefaultDeviceChanged(int flow, int role, const wchar_t *device);
	HRESULT OnPropertyValueChanged(const wchar_t *device, SndPropertyKey key);
	CWinAudioDeviceNotifier *Destroy(unsigned int flags);
};
static_assert(sizeof(CWinAudioDeviceNotifier) == 0x18, "device notifier");

struct CAudioSessionNotifier
{
	void **vtable;            // IAudioSessionEvents, 142F770C8
	unsigned int references;

	HRESULT QueryInterface(const GUID &iid, void **out);
	unsigned long AddRef();
	unsigned long Release();
	HRESULT OnDisplayNameChanged(const wchar_t *name, const GUID *context);
	HRESULT OnIconPathChanged(const wchar_t *path, const GUID *context);
	HRESULT OnSimpleVolumeChanged(float volume, BOOL muted, const GUID *context);
	HRESULT OnChannelVolumeChanged(unsigned int count, float *volumes, unsigned int changed, const GUID *context);
	HRESULT OnGroupingParamChanged(const GUID *grouping, const GUID *context);
	HRESULT OnStateChanged(int state);
	HRESULT OnSessionDisconnected(int reason);
};
static_assert(sizeof(CAudioSessionNotifier) == 0x10, "session notifier");
