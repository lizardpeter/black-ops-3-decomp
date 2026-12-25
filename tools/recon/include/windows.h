// The few Win32 declarations the reconstruction uses (user32, kernel32).
//
// Build environment, not game source. The original includes the Windows SDK; these are the same declarations,
// trimmed. In the hybrid build each function resolves to the original's import address table entry.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#ifndef NULL
#define NULL 0
#endif

typedef int BOOL;
typedef unsigned long DWORD;
typedef unsigned short WORD;
typedef unsigned int UINT;
typedef long LONG;
typedef unsigned long long WPARAM;
typedef long long LPARAM;
typedef struct HWND__ *HWND;
typedef struct HINSTANCE__ *HINSTANCE;
typedef struct HHOOK__ *HHOOK;
typedef struct HMENU__ *HMENU;
typedef struct HINSTANCE__ *HMODULE;
typedef void *HANDLE;
typedef unsigned short USHORT;
typedef unsigned long ULONG;
typedef long long (*FARPROC)(void);

typedef struct tagPOINT
{
	LONG x;
	LONG y;
} POINT;

typedef struct tagRECT
{
	LONG left;
	LONG top;
	LONG right;
	LONG bottom;
} RECT;

#define WM_LBUTTONDOWN 0x0201
#define MK_LBUTTON 0x0001

#define HWND_MESSAGE ((HWND)-3)

typedef struct tagMSG
{
	HWND hwnd;
	UINT message;
	WPARAM wParam;
	LPARAM lParam;
	DWORD time;
	POINT pt;
	DWORD lPrivate;
} MSG;

#define WM_QUIT 0x0012
#define PM_REMOVE 0x0001
#define PM_NOYIELD 0x0002
#define QS_ALLINPUT 0x04FF

// Raw input (winuser.h)
typedef struct tagRAWINPUTHEADER
{
	DWORD dwType;
	DWORD dwSize;
	HANDLE hDevice;
	WPARAM wParam;
} RAWINPUTHEADER;

typedef struct tagRAWMOUSE
{
	USHORT usFlags;
	union
	{
		ULONG ulButtons;
		struct
		{
			USHORT usButtonFlags;
			USHORT usButtonData;
		};
	};
	ULONG ulRawButtons;
	LONG lLastX;
	LONG lLastY;
	ULONG ulExtraInformation;
} RAWMOUSE;

typedef struct tagRAWINPUT
{
	RAWINPUTHEADER header;
	union
	{
		RAWMOUSE mouse;
		unsigned char raw[40];
	} data;
} RAWINPUT;

#define RIM_TYPEMOUSE 0
#define MOUSE_MOVE_ABSOLUTE 0x01
#define QS_RAWINPUT 0x0400
#define MWMO_INPUTAVAILABLE 0x0004
#define WAIT_TIMEOUT 0x102
#define WAIT_FAILED 0xFFFFFFFF
#define INFINITE 0xFFFFFFFF

HWND GetForegroundWindow(void);
BOOL GetCursorPos(POINT *lpPoint);
BOOL SetCursorPos(int X, int Y);
BOOL ClipCursor(const RECT *lpRect);
int ShowCursor(BOOL bShow);
BOOL GetWindowRect(HWND hWnd, RECT *lpRect);
BOOL GetClientRect(HWND hWnd, RECT *lpRect);
BOOL ScreenToClient(HWND hWnd, POINT *lpPoint);
BOOL ClientToScreen(HWND hWnd, POINT *lpPoint);
BOOL PostMessageA(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
DWORD GetLastError(void);
HWND CreateWindowExA(DWORD dwExStyle, const char *lpClassName, const char *lpWindowName, DWORD dwStyle, int X, int Y,
                     int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, void *lpParam);
UINT GetRawInputBuffer(RAWINPUT *pData, UINT *pcbSize, UINT cbSizeHeader);
void Sleep(DWORD dwMilliseconds);
typedef union _LARGE_INTEGER
{
	struct
	{
		DWORD LowPart;
		LONG HighPart;
	};
	long long QuadPart;
} LARGE_INTEGER;
DWORD ResumeThread(HANDLE hThread);
HANDLE CreateEventA(void *lpEventAttributes, BOOL bManualReset, BOOL bInitialState, const char *lpName);
typedef struct _OSVERSIONINFOA
{
	DWORD dwOSVersionInfoSize;
	DWORD dwMajorVersion;
	DWORD dwMinorVersion;
	DWORD dwBuildNumber;
	DWORD dwPlatformId;
	char szCSDVersion[128];
} OSVERSIONINFOA;
BOOL GetVersionExA(OSVERSIONINFOA *lpVersionInformation);

typedef struct _devicemodeA
{
	char dmDeviceName[32];
	WORD dmSpecVersion;
	WORD dmDriverVersion;
	WORD dmSize;
	WORD dmDriverExtra;
	DWORD dmFields;
	LONG dmPositionX;
	LONG dmPositionY;
	DWORD dmDisplayOrientation;
	DWORD dmDisplayFixedOutput;
	short dmColor;
	short dmDuplex;
	short dmYResolution;
	short dmTTOption;
	short dmCollate;
	char dmFormName[32];
	WORD dmLogPixels;
	DWORD dmBitsPerPel;
	DWORD dmPelsWidth;
	DWORD dmPelsHeight;
	DWORD dmDisplayFlags;
	DWORD dmDisplayFrequency;
	DWORD dmICMMethod;
	DWORD dmICMIntent;
	DWORD dmMediaType;
	DWORD dmDitherType;
	DWORD dmReserved1;
	DWORD dmReserved2;
	DWORD dmPanningWidth;
	DWORD dmPanningHeight;
} DEVMODEA;
static_assert(sizeof(DEVMODEA) == 0x9C, "DEVMODEA");
#define ENUM_CURRENT_SETTINGS ((DWORD)-1)
BOOL EnumDisplaySettingsA(const char *lpszDeviceName, DWORD iModeNum, DEVMODEA *lpDevMode);

typedef struct _DISPLAY_DEVICEA
{
	DWORD cb;
	char DeviceName[32];
	char DeviceString[128];
	DWORD StateFlags;
	char DeviceID[128];
	char DeviceKey[128];
} DISPLAY_DEVICEA;
static_assert(sizeof(DISPLAY_DEVICEA) == 0x1A8, "DISPLAY_DEVICEA");
#define DISPLAY_DEVICE_ATTACHED_TO_DESKTOP 1
#define DISPLAY_DEVICE_PRIMARY_DEVICE 4
#define DISPLAY_DEVICE_MIRRORING_DRIVER 8
BOOL EnumDisplayDevicesA(const char *lpDevice, DWORD iDevNum, DISPLAY_DEVICEA *lpDisplayDevice, DWORD dwFlags);
BOOL QueryPerformanceCounter(LARGE_INTEGER *lpPerformanceCount);
BOOL QueryPerformanceFrequency(LARGE_INTEGER *lpFrequency);
DWORD WaitForSingleObject(HANDLE hHandle, DWORD dwMilliseconds);
DWORD timeGetTime(void);
HMODULE GetModuleHandleA(const char *lpModuleName);
FARPROC GetProcAddress(HMODULE hModule, const char *lpProcName);
HMODULE LoadLibraryA(const char *lpLibFileName);
void OutputDebugStringA(const char *lpOutputString);
BOOL PeekMessageA(MSG *lpMsg, HWND hWnd, UINT wMsgFilterMin, UINT wMsgFilterMax, UINT wRemoveMsg);
BOOL TranslateMessage(const MSG *lpMsg);
long long DispatchMessageA(const MSG *lpMsg);
BOOL SetEvent(HANDLE hEvent);
BOOL ResetEvent(HANDLE hEvent);
DWORD GetCurrentThreadId(void);
DWORD GetModuleFileNameW(HMODULE hModule, wchar_t *lpFilename, DWORD nSize);
BOOL CreateDirectoryW(const wchar_t *lpPathName, void *lpSecurityAttributes);
DWORD GetFileAttributesW(const wchar_t *lpFileName);
int WideCharToMultiByte(UINT CodePage, DWORD dwFlags, const wchar_t *lpWideCharStr, int cchWideChar,
                        char *lpMultiByteStr, int cbMultiByte, const char *lpDefaultChar, BOOL *lpUsedDefaultChar);

#ifdef __cplusplus
}
#endif
