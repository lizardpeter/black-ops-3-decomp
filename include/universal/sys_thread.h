// universal/sys_thread.h (reconstructed): which thread this is. Names from the PS4 builds.
#pragma once

#include <windows.h>

extern __declspec(thread) unsigned long long t_currentThreadId;  // TLS +0x2B0: this thread's id, once it was asked for
extern unsigned long long s_mainThreadId;                        // 1598047E0

inline bool Sys_IsMainThread()
{
	unsigned long long id = t_currentThreadId;
	if (!id)
	{
		id = GetCurrentThreadId();
		t_currentThreadId = id;
	}
	return id == s_mainThreadId;
}
