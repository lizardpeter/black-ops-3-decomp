// More user32 and kernel32 declarations, for the swap chain's creation and resize and the present (winuser.h).
//
// Build environment, not game source: the Windows SDK's declarations, trimmed to what the reconstruction uses. In the
// hybrid build each function resolves to the original's import address table entry. windows.h has the common ones;
// these are the renderer's.
#pragma once

#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct HMONITOR__ *HMONITOR;

typedef struct tagMONITORINFO
{
	DWORD cbSize;
	RECT rcMonitor;
	RECT rcWork;
	DWORD dwFlags;
} MONITORINFO;

typedef struct tagMONITORINFOEXA
{
	MONITORINFO info;  // the SDK has these fields in place
	char szDevice[32];
} MONITORINFOEXA;
static_assert(sizeof(MONITORINFOEXA) == 0x48, "MONITORINFOEXA");
#define MONITOR_DEFAULTTONEAREST 2

typedef struct tagRAWINPUTDEVICE
{
	USHORT usUsagePage;
	USHORT usUsage;
	DWORD dwFlags;
	HWND hwndTarget;
} RAWINPUTDEVICE;

#define SM_CXSCREEN 0
#define SM_REMOTESESSION 0x1000
#define SM_CYSCREEN 1
#define PM_NOREMOVE 0x0000
#define RIDEV_INPUTSINK 0x00000100
#define HID_USAGE_PAGE_GENERIC 0x01
#define HID_USAGE_GENERIC_MOUSE 0x02
#define WAIT_OBJECT_0 0x00000000
#define WAIT_IO_COMPLETION 0x000000C0

#define WM_CREATE 0x1
#define WM_DESTROY 0x2
#define WM_MOVE 0x3
#define WM_SIZE 0x5
#define WM_ACTIVATE 0x6
#define WM_SETFOCUS 0x7
#define WM_KILLFOCUS 0x8
#define WM_CLOSE 0x10
#define WM_QUERYENDSESSION 0x11
#define WM_ENDSESSION 0x16
#define WM_ACTIVATEAPP 0x1c
#define WM_SETCURSOR 0x20
#define WM_GETMINMAXINFO 0x24
#define WM_DISPLAYCHANGE 0x7e
#define WM_KEYDOWN 0x100
#define WM_KEYUP 0x101
#define WM_CHAR 0x102
#define WM_SYSKEYDOWN 0x104
#define WM_SYSKEYUP 0x105
#define WM_SYSCOMMAND 0x112
#define WM_MENUCHAR 0x120
#define WM_MOUSEMOVE 0x200
#define WM_LBUTTONUP 0x202
#define WM_RBUTTONDOWN 0x204
#define WM_RBUTTONUP 0x205
#define WM_MBUTTONDOWN 0x207
#define WM_MBUTTONUP 0x208
#define WM_MOUSEWHEEL 0x20a
#define WM_XBUTTONDOWN 0x20b
#define WM_XBUTTONUP 0x20c
#define WM_POWERBROADCAST 0x218
#define WM_DEVICECHANGE 0x219
#define WM_ENTERSIZEMOVE 0x231
#define WM_EXITSIZEMOVE 0x232
#define WM_WTSSESSION_CHANGE 0x2b1
#define SIZE_MINIMIZED 0x1
#define ENDSESSION_CLOSEAPP 0x1
#define HTCLIENT 0x1
#define GWL_STYLE (-16)
#define VK_RETURN 0xd
#define VK_F4 0x73
#define SC_SCREENSAVE 0xf140
#define MNC_CLOSE 0x1
#define MK_RBUTTON 0x2
#define MK_MBUTTON 0x10
#define MK_XBUTTON1 0x20
#define MK_XBUTTON2 0x40
#define PBT_APMQUERYSTANDBY 0x1
#define BROADCAST_QUERY_DENY 0x424d5144
#define DBT_DEVNODES_CHANGED 0x7
#define WTS_SESSION_LOCK 0x7
#define WTS_SESSION_UNLOCK 0x8
#define ES_CONTINUOUS 0x80000000
#define ES_DISPLAY_REQUIRED 0x2
#define NORMAL_PRIORITY_CLASS 0x20
#define IDLE_PRIORITY_CLASS 0x40

#define DM_BITSPERPEL 0x00040000
#define DM_PELSWIDTH 0x00080000
#define DM_PELSHEIGHT 0x00100000
#define DM_DISPLAYFREQUENCY 0x00400000
#define CDS_FULLSCREEN 0x00000004
#define DISP_CHANGE_SUCCESSFUL 0
#define DISP_CHANGE_FAILED (-1)
#define SWP_FRAMECHANGED 0x0020

typedef struct HICON__ *HCURSOR;

typedef struct tagMINMAXINFO
{
	POINT ptReserved;
	POINT ptMaxSize;
	POINT ptMaxPosition;
	POINT ptMinTrackSize;
	POINT ptMaxTrackSize;
} MINMAXINFO;

int GetSystemMetrics(int nIndex);
BOOL GetMonitorInfoA(HMONITOR hMonitor, MONITORINFO *lpmi);
HMONITOR MonitorFromWindow(HWND hwnd, DWORD dwFlags);
BOOL RegisterRawInputDevices(const RAWINPUTDEVICE *pRawInputDevices, UINT uiNumDevices, UINT cbSize);
long long SendMessageA(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
BOOL GetMessageA(MSG *lpMsg, HWND hWnd, UINT wMsgFilterMin, UINT wMsgFilterMax);
long long DefWindowProcA(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
UINT RegisterWindowMessageA(const char *lpString);
BOOL WTSRegisterSessionNotification(HWND hWnd, DWORD dwFlags);
BOOL WTSUnRegisterSessionNotification(HWND hWnd);
DWORD SetThreadExecutionState(DWORD esFlags);
HANDLE GetCurrentProcess(void);
BOOL SetPriorityClass(HANDLE hProcess, DWORD dwPriorityClass);
BOOL AdjustWindowRect(RECT *lpRect, DWORD dwStyle, BOOL bMenu);
LONG GetWindowLongA(HWND hWnd, int nIndex);
BOOL MoveWindow(HWND hWnd, int X, int Y, int nWidth, int nHeight, BOOL bRepaint);
HCURSOR LoadCursorA(HINSTANCE hInstance, const char *lpCursorName);
HCURSOR SetCursor(HCURSOR hCursor);
BOOL SetWindowPos(HWND hWnd, HWND hWndInsertAfter, int X, int Y, int cx, int cy, UINT uFlags);
BOOL IsWindow(HWND hWnd);
BOOL DestroyWindow(HWND hWnd);
BOOL CloseHandle(HANDLE hObject);
DWORD WaitForSingleObjectEx(HANDLE hHandle, DWORD dwMilliseconds, BOOL bAlertable);

#ifdef __cplusplus
}
#endif
