// win32/win_wndproc_bodies.h (reconstructed): the game window's procedure. File name descriptive.
//
// The body of 1423F3CE0, with the calls to the swap chain in a class, `Device`: Direct3D's in src/win32/win_wndproc.cpp,
// Vulkan's in enhanced/gfx_vk/layer_window.cpp. What a Device has:
//
//   static HRESULT Message(UINT message, WPARAM wParam, LPARAM lParam);  the renderer's own messages (gfx_d3d/r_videomode.h)
//   static void LeaveFullscreen();                                       the window has lost the focus in fullscreen
#pragma once

#include <winuser.h>

#include "game/g_cmds.h"
#include "gfx_d3d/r_dvars.h"
#include "gfx_d3d/r_dx.h"
#include "gfx_d3d/r_init.h"
#include "gfx_d3d/r_videomode.h"
#include "universal/dvar.h"
#include "win32/win_input.h"
#include "win32/win_wndproc.h"

namespace wndproc
{
inline void QueueKey(int key, bool down)
{
	Sys_QueEvent(win_lastMessageTime, SE_KEY, key, down, 0, 0, nullptr);
}

// The window has a new size the player gave it: r_mode follows, and the swap chain once there is one.
inline void SizeChanged(int width, int height)
{
	if (dx_movingWindow || !width || !height || (vidConfig_displayWidth == width && vidConfig_displayHeight == height))
		return;
	const bool resize = vidConfig_displayWidth || vidConfig_displayHeight;
	sub_141DA93E0(width, height, 0);
	dx_needResize = resize;
}

inline bool InFront()
{
	return Dvar_GetBool(in_mouse) && GetForegroundWindow() == win_hWnd;
}

inline void Moved(HWND window, LPARAM lParam, bool fullscreen)
{
	if (!fullscreen)
	{
		RECT frame = {0, 0, 1, 1};
		AdjustWindowRect(&frame, GetWindowLongA(window, GWL_STYLE), 0);
		Dvar_SetInt(unk_1486BF2E0, (short)lParam + frame.left, DVAR_SOURCE_INTERNAL);
		Dvar_SetInt(unk_1486BEF80, (short)(lParam >> 16) + frame.top, DVAR_SOURCE_INTERNAL);
		const_cast<dvar_t *>(OfSessionMode(unk_1486BF2E0))->modified = false;
		const_cast<dvar_t *>(OfSessionMode(unk_1486BEF80))->modified = false;
		if (!win_active)
			return;
		win_appActive = 1;
		if (!s_mouseInitialized)
			return;
		s_mouseActive = InFront();
		return;
	}
	if (!s_mouseInitialized)
		return;
	if (Dvar_GetBool(in_mouse))
	{
		if (s_mouseActive)
			return;
		if (GetForegroundWindow() == win_hWnd)
		{
			s_mouseActive = true;
			return;
		}
	}
	s_mouseActive = false;
}

// WM_ACTIVATE and WM_ACTIVATEAPP. The high word says whether the window is minimised.
template <typename Device>
void Activated(WPARAM wParam, bool fullscreen)
{
	const bool active = (short)wParam != 0;
	if (fullscreen && !dx_changingVideoMode && !unk_1548A646F && !active)
	{
		Device::LeaveFullscreen();
		Dvar_SetInt(r_fullscreen, 0, DVAR_SOURCE_EXTERNAL);
		sub_141DAC3E0();
		dx_needVideoChange = true;
		win_minimized = (unsigned short)(wParam >> 16);
		dx_needFullscreen = true;
		Cbuf_AddText(0, "clearKeyStates\n");
		win_active = 0;
		sub_1423BDAE0(0);
		return;
	}
	if (!fullscreen && !dx_changingVideoMode && dx_needFullscreen && (short)wParam == 1)
	{
		dx_needFullscreen = false;
		if (Dvar_GetBool(unk_1486BF0E0))
		{
			Dvar_SetInt(r_fullscreen, 1, DVAR_SOURCE_EXTERNAL);
			sub_141DAC3E0();
			dx_needVideoChange = true;
		}
	}
	win_minimized = (unsigned short)(wParam >> 16);
	Cbuf_AddText(0, "clearKeyStates\n");
	if (!active || win_minimized)
	{
		win_active = 0;
		sub_1423BDAE0(0);
		return;
	}
	win_active = 1;
	Sys_Milliseconds();
	Sys_Milliseconds();
	sub_1423BDAE0(win_active);
}

inline bool SetTheCursor()
{
	if (win_showCursor)
	{
		if (unk_15A3F7DE8 > _Init_thread_epoch)
		{
			_Init_thread_header(&unk_15A3F7DE8);
			if (unk_15A3F7DE8 == -1)
			{
				unk_15A3F7DE0 = LoadCursorA(nullptr, (const char *)32512);  // IDC_ARROW
				_Init_thread_footer(&unk_15A3F7DE8);
			}
		}
		SetCursor(unk_15A3F7DE0);
		return true;
	}
	if (!unk_1490E7E44)
		return false;
	HCURSOR cursor = unk_15A3F81F8[unk_149059E0C];
	if (!cursor)
	{
		const int resources[2] = {130, 131};
		const HMODULE module = GetModuleHandleA(nullptr);
		cursor = LoadCursorA(module, (const char *)(unsigned long long)(unsigned short)resources[unk_149059E0C]);
		unk_15A3F81F8[unk_149059E0C] = cursor;
	}
	SetCursor(cursor);
	return true;
}

template <typename Device>
long long WindowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)  // 1423F3CE0
{
	const bool fullscreen = Dvar_GetInt(r_fullscreen) == 1;
	SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED);
	if (message == unk_159B818F8)
	{
		const int key = (int)wParam > 0 ? K_MWHEELUP : K_MWHEELDOWN;
		QueueKey(key, true);
		QueueKey(key, false);
		return DefWindowProcA(window, message, wParam, lParam);
	}
	switch (message)
	{
	case WM_CREATE:
		win_hWnd = window;
		unk_159B818F8 = RegisterWindowMessageA("MSWHEEL_ROLLMSG");
		WTSRegisterSessionNotification(window, 0);
		break;
	case WM_DESTROY:
		WTSUnRegisterSessionNotification(window);
		win_hWnd = nullptr;
		break;
	case WM_MOVE:
		Moved(window, lParam, fullscreen);
		break;
	case WM_SIZE:
		if (wParam != SIZE_MINIMIZED && !unk_15A3F81F0 && !dx_changingVideoMode && !win_inSizeMove)
		{
			RECT client;
			GetClientRect(window, &client);
			if ((client.top || client.bottom) && !win_inSizeMove)
				SizeChanged((int)(lParam & 0xFFFF), (int)(lParam >> 16 & 0xFFFF));
		}
		break;
	case WM_ACTIVATE:
	case WM_ACTIVATEAPP:
		Activated<Device>(wParam, fullscreen);
		break;
	case WM_SETFOCUS:
	case WM_KILLFOCUS:
		SetPriorityClass(GetCurrentProcess(), message == WM_SETFOCUS ? NORMAL_PRIORITY_CLASS : IDLE_PRIORITY_CLASS);
		return 0;
	case WM_CLOSE:
		Cbuf_AddText(0, "quit\n");
		return 0;
	case WM_QUERYENDSESSION:
		if (lParam == ENDSESSION_CLOSEAPP)
			return 1;
		break;
	case WM_ENDSESSION:
		if (lParam == ENDSESSION_CLOSEAPP)
			sub_142219A10();
		break;
	case WM_SETCURSOR:
		if ((short)lParam == HTCLIENT && SetTheCursor())
			return 1;
		break;
	case WM_GETMINMAXINFO:
	{
		MINMAXINFO *info = (MINMAXINFO *)lParam;
		RECT smallest = {0, 0, 256, 256};
		info->ptMaxTrackSize.x = 0x7FFFFFFF;
		info->ptMaxTrackSize.y = 0x7FFFFFFF;
		info->ptMinTrackSize.x = 256;
		info->ptMinTrackSize.y = 256;
		if (AdjustWindowRect(&smallest, GetWindowLongA(window, GWL_STYLE), 0))
		{
			info->ptMinTrackSize.x = smallest.right - smallest.left;
			info->ptMinTrackSize.y = smallest.bottom - smallest.top;
		}
		break;
	}
	case WM_DISPLAYCHANGE:
	{
		// a window as large as the monitor is moved over it
		MONITORINFO monitor;
		const HMONITOR handle = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
		monitor.cbSize = sizeof(monitor);
		GetMonitorInfoA(handle, &monitor);
		RECT rect;
		GetWindowRect(window, &rect);
		const int width = rect.right - rect.left, height = rect.bottom - rect.top;
		if (width == monitor.rcMonitor.right - monitor.rcMonitor.left && height == monitor.rcMonitor.bottom - monitor.rcMonitor.top)
			MoveWindow(window, monitor.rcMonitor.left, monitor.rcMonitor.top, width, height, 1);
		IN_RecenterMouse();
		break;
	}
	case WM_SYSKEYDOWN:
		if (wParam == VK_F4)
		{
			if (unk_1440E38F8 != 9)
				Cbuf_AddText(0, "quit\n");
			return 0;
		}
		if (wParam == VK_RETURN)
		{
			if (unk_1440E38F8 == 9 || !r_fullscreen || Dvar_GetInt(r_fullscreen) == 2)
				return 0;
			Dvar_SetInt(r_fullscreen, Dvar_GetInt(r_fullscreen) != 1, DVAR_SOURCE_KEYBOARD);
			sub_141DAC3E0();
			return 0;
		}
		// fall through
	case WM_KEYDOWN:
	case WM_KEYUP:
	case WM_SYSKEYUP:
		if (const unsigned char key = (unsigned char)sub_1423F3C00(lParam, wParam))
			QueueKey(key, message == WM_KEYDOWN || message == WM_SYSKEYDOWN);
		return 0;
	case WM_CHAR:
		Sys_QueEvent(win_lastMessageTime, SE_CHAR, (int)wParam, 0, 0, 0, nullptr);
		break;
	case WM_SYSCOMMAND:
		if (wParam == SC_SCREENSAVE)
			return 0;
		break;
	case WM_MENUCHAR:
		return MNC_CLOSE << 16;
	case WM_MOUSEMOVE:
	case WM_LBUTTONDOWN:
	case WM_LBUTTONUP:
	case WM_RBUTTONDOWN:
	case WM_RBUTTONUP:
	case WM_MBUTTONDOWN:
	case WM_MBUTTONUP:
	case WM_XBUTTONDOWN:
	case WM_XBUTTONUP:
	{
		unsigned int buttons = wParam & MK_LBUTTON;
		if (wParam & MK_RBUTTON)
			buttons |= 2;
		if (wParam & MK_MBUTTON)
			buttons |= 4;
		if (wParam & MK_XBUTTON1)
			buttons |= 8;
		if (wParam & MK_XBUTTON2)
			buttons |= 16;
		sub_1423BD2E0(buttons);
		break;
	}
	case WM_MOUSEWHEEL:
	{
		const int key = (short)(wParam >> 16) > 0 ? K_MWHEELUP : K_MWHEELDOWN;
		QueueKey(key, true);
		QueueKey(key, false);
		break;
	}
	case WM_POWERBROADCAST:
		if (wParam <= PBT_APMQUERYSTANDBY)
			return BROADCAST_QUERY_DENY;
		break;
	case WM_DEVICECHANGE:
		if (wParam == DBT_DEVNODES_CHANGED)
			Cbuf_InsertText(0, "wait; gpadupdate;wait 60; gpadupdate;\n");
		break;
	case WM_ENTERSIZEMOVE:
		win_inSizeMove = 1;
		return 0;
	case WM_EXITSIZEMOVE:
	{
		win_inSizeMove = 0;
		RECT client;
		GetClientRect(win_hWnd, &client);
		int width = client.right - client.left, height = client.bottom - client.top;
		if (width != unk_149BBCB98 || height != unk_149BBCB9C)
			SizeChanged(width, height);
		GetClientRect(window, &client);
		SizeChanged(client.right - client.left, client.bottom - client.top);
		return 0;
	}
	case WM_WTSSESSION_CHANGE:
		// locked, the game is paused once more; unlocked, once less
		if (wParam == WTS_SESSION_LOCK)
		{
			const int paused = Dvar_GetInt(cl_paused) + 1;
			Dvar_SetInt(cl_paused, paused, DVAR_SOURCE_INTERNAL);
			if (paused == 1)
				Dvar_SetInt(cl_paused, 1, DVAR_SOURCE_INTERNAL);
		}
		else if (wParam == WTS_SESSION_UNLOCK)
		{
			const int paused = Dvar_GetInt(cl_paused) - 1;
			if (!paused)
				Dvar_SetInt(cl_paused, 0, DVAR_SOURCE_INTERNAL);
			Dvar_SetInt(cl_paused, paused, DVAR_SOURCE_INTERNAL);
		}
		break;
	case WM_T7_CREATE_SWAP_CHAIN:
	case WM_T7_PRESENT:
	case WM_T7_SET_FULLSCREEN:
		return Device::Message(message, wParam, lParam);
	}
	return DefWindowProcA(window, message, wParam, lParam);
}
}
