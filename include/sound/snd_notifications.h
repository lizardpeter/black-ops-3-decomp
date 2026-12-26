// WASAPI notification objects. Class names from RTTI at 142FAC8C0 and 142FAD540.
// Both objects have static storage, even when their reference counts reach zero.
#pragma once

#include <windows.h>
#include <dxgi.h>

struct CWinAudioDeviceNotifier
{
	void **vtable;            // IMMNotificationClient, 142F67AE0
	unsigned int references;
	void *enumerator;

	HRESULT QueryInterface(const GUID &iid, void **out);
	unsigned long AddRef();
	unsigned long Release();
};
static_assert(sizeof(CWinAudioDeviceNotifier) == 0x18, "device notifier");

struct CAudioSessionNotifier
{
	void **vtable;            // IAudioSessionEvents, 142F770C8
	unsigned int references;

	HRESULT QueryInterface(const GUID &iid, void **out);
	unsigned long AddRef();
	unsigned long Release();
};
static_assert(sizeof(CAudioSessionNotifier) == 0x10, "session notifier");
