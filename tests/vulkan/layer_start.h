// The `start` part of test_layer.cpp: the renderer's start both ways, then a game's worth of it on Vulkan alone.
//
// The monitors and the window come from a Windows described by the test. The engine's data that the start fills is in one list
// (GLOBALS): after the original's reconstruction has run against a Direct3D that remembers, and the Vulkan version against
// Vulkan, every word of it must be the same, or be alike objects.
#pragma once

#include <setjmp.h>

// ---- Windows ----------------------------------------------------------------------------------------------------
struct Monitor
{
	const char *name;
	DWORD flags;
	int x, y;
	DEVMODEA modes[8];             // until one without a width
	u32 width, height, rate;       // now; 0: Windows doesn't say
	u32 desktop[3];                // the same, when no game changes it (filled in by the test)
};
static Monitor *s_monitors;
static u32 s_monitorTotal, s_windowOn;
static u32 s_rawInput;
static jmp_buf s_ended;

BOOL EnumDisplayDevicesA(const char *device, DWORD i, DISPLAY_DEVICEA *out, DWORD)
{
	CHECK(!device && out->cb == sizeof(*out), "EnumDisplayDevicesA");
	if (i >= s_monitorTotal)
		return 0;
	strcpy(out->DeviceName, s_monitors[i].name);
	out->StateFlags = s_monitors[i].flags;
	return 1;
}
BOOL EnumDisplaySettingsA(const char *device, DWORD i, DEVMODEA *out)
{
	CHECK(out->dmSize == sizeof(*out), "EnumDisplaySettingsA");
	for (u32 m = 0; m < s_monitorTotal; m++)
	{
		const Monitor *monitor = &s_monitors[m];
		if (strcmp(monitor->name, device))
			continue;
		if (i == ENUM_CURRENT_SETTINGS)
		{
			out->dmPositionX = monitor->x, out->dmPositionY = monitor->y;
			out->dmPelsWidth = monitor->width, out->dmPelsHeight = monitor->height, out->dmDisplayFrequency = monitor->rate;
			return monitor->width != 0;
		}
		if (i >= 8 || !monitor->modes[i].dmPelsWidth)
			return 0;
		out->dmPelsWidth = monitor->modes[i].dmPelsWidth, out->dmPelsHeight = monitor->modes[i].dmPelsHeight;
		out->dmBitsPerPel = monitor->modes[i].dmBitsPerPel, out->dmDisplayFrequency = monitor->modes[i].dmDisplayFrequency;
		return 1;
	}
	return 0;
}
HMONITOR MonitorFromWindow(HWND window, DWORD flags)
{
	CHECK(window == win_hWnd && flags == MONITOR_DEFAULTTONEAREST, "MonitorFromWindow");
	return (HMONITOR)(unsigned long long)(s_windowOn + 1);
}
BOOL GetMonitorInfoA(HMONITOR monitor, MONITORINFO *out)
{
	const u32 i = (u32)(unsigned long long)monitor - 1;
	if (i >= s_monitorTotal)
		return 0;
	const Monitor *m = &s_monitors[i];
	out->rcMonitor = {m->x, m->y, m->x + (int)m->width, m->y + (int)m->height};
	if (out->cbSize == sizeof(MONITORINFOEXA))
		strcpy(((MONITORINFOEXA *)out)->szDevice, m->name);
	return 1;
}
int GetSystemMetrics(int index) { return index == SM_CXSCREEN ? 1111 : index == SM_CYSCREEN ? 777 : 0; }
BOOL RegisterRawInputDevices(const RAWINPUTDEVICE *device, UINT count, UINT size)
{
	CHECK(count == 1 && size == sizeof(*device) && device->hwndTarget == win_hRawInputWnd && device->usUsage == HID_USAGE_GENERIC_MOUSE, "raw input");
	s_rawInput++;
	return 1;
}
long long SendMessageA(HWND window, UINT message, WPARAM wParam, LPARAM lParam)  // to the window's thread, which is this one here
{
	CHECK(window == win_hWnd, "a message to another window");
	return gfxvk::sub_1423F3CE0(window, message, wParam, lParam);
}
// Windows' side of a display mode: the monitors' present one is the desktop's until something changes it.
static bool s_refuseRate, s_refuseMode;
static LONG ChangeDisplaySettingsEx(const char *device, DEVMODEA *mode, HWND window, DWORD flags, void *)
{
	CHECK(!window, "a window");
	for (u32 m = 0; m < s_monitorTotal; m++)
	{
		Monitor *monitor = &s_monitors[m];
		if (strcmp(monitor->name, device))
			continue;
		if (!mode)
		{
			Log("restore %u %X;", m, flags);
			monitor->width = monitor->desktop[0], monitor->height = monitor->desktop[1], monitor->rate = monitor->desktop[2];
			return DISP_CHANGE_SUCCESSFUL;
		}
		const bool withRate = mode->dmFields & DM_DISPLAYFREQUENCY;
		Log("mode %u %ux%u@%u %X;", m, mode->dmPelsWidth, mode->dmPelsHeight, withRate ? mode->dmDisplayFrequency : 0, flags);
		CHECK(mode->dmBitsPerPel == 32 && mode->dmSize == sizeof(*mode) && (mode->dmFields & 0x1C0000) == 0x1C0000, "the mode's fields");
		for (const DEVMODEA &has : monitor->modes)
		{
			if (s_refuseMode || (s_refuseRate && withRate) || has.dmPelsWidth != mode->dmPelsWidth || has.dmPelsHeight != mode->dmPelsHeight ||
				(withRate && has.dmDisplayFrequency != mode->dmDisplayFrequency))
				continue;
			monitor->width = has.dmPelsWidth, monitor->height = has.dmPelsHeight, monitor->rate = has.dmDisplayFrequency;
			return DISP_CHANGE_SUCCESSFUL;
		}
		return -2;
	}
	return -5;
}
HMODULE GetModuleHandleA(const char *) { return (HMODULE)0x5E32; }
FARPROC GetProcAddress(HMODULE module, const char *name)
{
	return module == (HMODULE)0x5E32 && !strcmp(name, "ChangeDisplaySettingsExA") ? (FARPROC)ChangeDisplaySettingsEx : nullptr;
}
BOOL SetWindowPos(HWND window, HWND after, int x, int y, int width, int height, UINT flags)
{
	CHECK(window == win_hWnd && !after && flags == SWP_FRAMECHANGED, "SetWindowPos");
	Log("window %d %d %dx%d;", x, y, width, height);
	return 1;
}
static bool s_inFront = true;
HWND GetForegroundWindow() { return s_inFront ? win_hWnd : nullptr; }
long long DefWindowProcA(HWND, UINT, WPARAM, LPARAM) { return 0xDEF; }
UINT RegisterWindowMessageA(const char *) { return 0xC000; }
BOOL WTSRegisterSessionNotification(HWND, DWORD) { return 1; }
BOOL WTSUnRegisterSessionNotification(HWND) { return 1; }
DWORD SetThreadExecutionState(DWORD) { return 0; }
HANDLE GetCurrentProcess() { return nullptr; }
BOOL SetPriorityClass(HANDLE, DWORD) { return 1; }
BOOL AdjustWindowRect(RECT *, DWORD, BOOL) { return 1; }
LONG GetWindowLongA(HWND, int) { return 0; }
BOOL MoveWindow(HWND, int, int, int, int, BOOL) { return 1; }
BOOL GetClientRect(HWND, RECT *) { return 0; }
BOOL GetWindowRect(HWND, RECT *) { return 0; }
HCURSOR LoadCursorA(HINSTANCE, const char *) { return nullptr; }
HCURSOR SetCursor(HCURSOR) { return nullptr; }
BOOL IsWindow(HWND window) { return window != nullptr; }
BOOL DestroyWindow(HWND) { Log("window destroyed, surface %d;", gfxVk.swap.surface != VK_NULL_HANDLE); return 1; }
DWORD timeGetTime() { return 1; }
void Sleep(DWORD milliseconds)
{
	Log("sleep %u;", milliseconds);
	(sys_windowThreadQuit ? sys_windowThreadQuit : sys_rawInputThreadQuit) = false;
}
HANDLE CreateEventA(void *, BOOL manual, BOOL set, const char *) { Log("event %d %d;", manual, set); return (HANDLE)0x808; }
DWORD ResumeThread(HANDLE thread) { Log("resume %p;", thread); return 1; }
BOOL QueryPerformanceCounter(LARGE_INTEGER *out) { out->QuadPart = 0x123456789; return 1; }

// ---- the engine --------------------------------------------------------------------------------------------------
HWND win_hWnd = (HWND)0x10010, win_hRawInputWnd = (HWND)0x20020;
HANDLE sys_threadHandle[SYS_THREAD_VIDEO + 1];
int dx_desktopWidth, dx_desktopHeight, dx_monitorWidth, dx_monitorHeight, dx_gpuCountDetected;
bool dx_monitorSizeKnown, dx_needVideoChange, dx_needFullscreen, unk_158835227;
void *dx_stereoHandle;
int unk_159B7FA48;
char unk_159B7FA4C[0x200];
extern const GUID IID_IDXGIDevice1, IID_IDXGIAdapter1, IID_IDXGIFactory1;
const GUID IID_IDXGIDevice1 = {}, IID_IDXGIAdapter1 = {}, IID_IDXGIFactory1 = {};
char gfxCmdBufSourceState[STATE_ROOM], *backEndData;

// The value is also where a dvar here has it (test_layer.cpp): in the first field.
static struct TestDvar { dvar_t dvar; bool latched; } s_testDvars[16];
static u32 s_testDvarCount;
static dvar_t *NewDvar(bool latched)
{
	TestDvar *made = &s_testDvars[s_testDvarCount++];
	made->dvar.type = DVAR_TYPE_INT;
	made->latched = latched;
	return &made->dvar;
}
#define DVAR(name, latched) static dvar_t *const s_##name = NewDvar(latched); const dvar_t *name = s_##name;
DVAR(r_monitor, true) DVAR(r_currentMonitor, false) DVAR(r_monitorCount, false) DVAR(r_fullscreen, true) DVAR(unk_1486BEFB8, false) DVAR(r_modelLodLimit, false)
DVAR(r_mode, true) DVAR(r_refreshRate, true) DVAR(r_sceneResolutionMultiplier, true) DVAR(unk_1486BF0E0, false) DVAR(unk_1486BF1D0, false) DVAR(unk_1486BF2E0, false)
DVAR(unk_1486BEF80, false) DVAR(in_mouse, false) DVAR(cl_paused, false)
#undef DVAR
static int Value(const dvar_t *dvar) { return (int)dvar->name; }
static void SetNow(dvar_t *dvar, int value) { dvar->name = (unsigned int)value, dvar->current.integer = dvar->latched.integer = value; }
static void SetLatched(dvar_t *dvar, int value) { dvar->latched.integer = value; }
void Dvar_SetInt(const dvar_t *dvar, int value, DvarSetSource source)
{
	if (((const TestDvar *)dvar)->latched && source != DVAR_SOURCE_INTERNAL)
		SetLatched(const_cast<dvar_t *>(dvar), value);
	else
		SetNow(const_cast<dvar_t *>(dvar), value);
}
void Dvar_SetBool(const dvar_t *dvar, bool value, DvarSetSource) { SetNow(const_cast<dvar_t *>(dvar), value); }
void Dvar_SetVariant(const dvar_t *dvar, DvarValue value, DvarSetSource) { SetNow(const_cast<dvar_t *>(dvar), value.integer); }
bool Dvar_ValuesEqual(dvarType_t, DvarValue a, DvarValue b) { return a.integer == b.integer; }
const dvar_t *Dvar_GetSessionModeSpecificDvarInternal(const dvar_t *dvar, int) { return dvar; }
unsigned int com_sessionModeState;
void Dvar_SetModifiedCallback(const dvar_t *dvar, void (*callback)()) { Log("callback %d %d;", dvar == r_modelLodLimit, callback == sub_141DFDD80); }
void sub_141DFDD80() {}
const char *va(const char *format, ...)
{
	static char text[512];
	va_list args;
	va_start(args, format);
	vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	return text;
}
void sub_141DA7670(const char *message)
{
	Log("ended: %s;", message);
	longjmp(s_ended, 1);
}
void sub_141DD2FF0() { Log("2FF0;"); }
void sub_141DAA490() { Log("low;"); }
void sub_141DA9940(bool a) { Log("chosen %d;", a); }
void sub_142211480(const char *a) { Log("saved %d;", a != nullptr); }
void sub_141DA93E0(int width, int height, int source) { Log("r_mode %dx%d %d;", width, height, source); }
void sub_141DAB810(const GfxWindowParms *parms) { Log("place %d;", parms->displayWidth); }
void sub_141DAC3E0() { dx_needVideoChange = true; }

// s_memory: the same addresses on both sides
static size_t s_memoryUsed;
enum : size_t { MEMORY_ROOM = 1ull << 30 };
void *_PMem_Alloc(unsigned long long size, unsigned long long alignment, void *, int type)
{
	CHECK(type == 2, "memory of type %d", type);
	s_memoryUsed = (s_memoryUsed + alignment - 1) & ~(size_t)(alignment - 1);
	char *at = s_memory + s_memoryUsed;
	s_memoryUsed += size;
	if (s_memoryUsed > MEMORY_ROOM)
		abort();
	return at;
}
static GfxImage s_white[2], *s_whiteNow;
void *DB_FindXAssetHeader(int type, const char *name, bool, int)
{
	CHECK(type == ASSET_TYPE_IMAGE && !strcmp(name, "$white"), "an asset of type %d, %s", type, name);
	return s_whiteNow;
}
void sub_14156A7D0(void *function)
{
	Log("noise;");
	static const short values[64] = {1, 2, 3};
	static const unsigned short indices[12] = {0, 1, 2};
	sub_141D7EE20(nullptr, values, sizeof(values), indices, sizeof(indices));
	CHECK(((void **)function)[7] == function, "a function that isn't in itself");
}
static void *MakeHeap(void *memory, unsigned int size, int a, int b, void *, const char *name, int) { Log("heap %X %d %d %s;", size, a, b, name); return memory; }
void *sub_141D9C810(GfxGlyphMemory *, long) { return nullptr; }
void sub_141D9C840(GfxGlyphMemory *, void *) {}
void *sub_141D9C860(GfxGlyphMemory *, long, long, void *) { return nullptr; }
static int s_glyphsFail;
int FT_New_Library(GfxGlyphMemory *, void **library) { *library = (void *)0xF7F7; return s_glyphsFail; }
void FT_Add_Default_Modules(void *library) { Log("modules %p;", library); }
void sub_141D9CA40() { Log("glyphs;"); }
void sub_141D6AFC0() { Log("AFC0;"); }
void sub_141D86C50() { Log("6C50;"); }
void R_BeginFrame() { Log("frame;"); }
void sub_141DE28B0() { Log("28B0;"); }
void Material_Init() { Log("materials;"); }
unsigned int sub_141362390(void *) { return 0; }
void Sys_CreateThread(void *function, int index)
{
	Log("thread %d %d;", function == (void *)sub_141362390, index);
	sys_threadHandle[index] = (HANDLE)0x7E7E;
}
// What the start fills: everything is compared, so it is one list.
#define GLOBALS(X) \
	X(void *, unk_148704FD0, ) X(void *, unk_148704FD8, ) X(void *, unk_15467D100, [3]) X(void *, unk_15465FC68, [3]) X(void *, unk_1546790C8, [3]) \
	X(void *, unk_154660310, [3]) X(void *, unk_154660328, [3]) X(void *, unk_15467D118, [3]) X(void *, unk_15467D0D0, [3]) \
	X(void *, unk_15467D0B0, [4]) X(void *, unk_15467D0E8, [3]) X(GfxBuffer, unk_14A8607D0, [3]) X(GfxBuffer, unk_14A860740, [3]) \
	X(GfxBuffer, unk_14A860640, [3]) X(GfxBuffer, unk_14A8605A0, [3]) X(GfxBuffer, unk_14A8606C0, [3]) X(GfxBuffer, unk_14A860500, [3]) \
	X(GfxBuffer, unk_14A508640, [3]) X(GfxBuffer, unk_14A860870, [4]) X(GfxBuffer, unk_14A860460, [3]) X(float, unk_148704970, [4]) \
	X(GfxMeshData, unk_1487049B8, [24]) X(GfxMeshData, unk_148704EF8, [3]) X(char, unk_14A508AE0, [4 * SCENE_BUFFER_STRIDE]) \
	X(GfxSmallConstants, unk_14A322870, [30]) X(void *, unk_1486C3968, ) X(GfxCountedMemory, unk_14A503F40, [4]) \
	X(GfxCountedMemory, unk_14A503A60, [4]) X(GfxPoolMemory, unk_15488FA50, [4]) X(GfxPoolMemory, unk_15488F9B0, [4]) \
	X(char, unk_14A503FA0, [FRONTEND_BUFFERS * FRONTEND_BUFFER_STRIDE]) X(char, unk_14B21EE80, [4 * 0x21F0]) \
	X(GfxBuffer, unk_14A06DC60, [6 * 0x4A0A8 / sizeof(GfxBuffer) + 4]) X(GfxBuffer, unk_149FADB40, [6 * 0x18030 / sizeof(GfxBuffer) + 1]) X(GfxImage, unk_147C8D700, [2]) X(GfxRWTexture, unk_147C8D6E0, [2]) \
	X(void *, unk_150042D58, ) X(char *, unk_1430FA790, ) X(char, unk_1484B2B00, [0x200080]) X(char, unk_148A65B00, [0xC0100]) \
	X(char, unk_148B4AC00, [0x6000]) X(char, unk_148BEBF80, [0x23000]) X(char, unk_148C14060, [0x160]) X(bool, unk_150446E7B, ) \
	X(GfxIndexBufferState, unk_14A32C1E0, ) X(GfxImage, unk_150446D60, ) X(void *, unk_150446E68, ) X(void *, unk_150446E70, ) \
	X(GfxImage *, unk_1486EFAE8, ) X(GfxGlyphMemory, unk_15065F490, ) X(OcclusionQuery, occlusionQueryArray, [OCCLUSION_QUERY_COUNT]) X(GfxImage, unk_14FEB3A30, ) \
	X(void *, unk_14FE33198, ) X(void *, unk_1548A2C88, ) X(char, unk_143B10F80, [0x2300]) X(bool, unk_14F2B48B6, ) X(float, unk_14A333F7C, )
#define X(type, name, count) alignas(16) type name count;
GLOBALS(X)
#undef X
extern char unk_1486C3970[];
char unk_1486C3970[sizeof(GfxImage)];
char unk_1546607B0[4][0x6240], unk_1546790E0[4][0xFF0], unk_15467D130[4][0x1960], unk_15465F930[3][0x110], unk_14A32C778[16], unk_149AD7A50[16];
GfxMeshData unk_148704FE0[6], unk_148705130[6], unk_148705280[6], unk_1487053D0[6];
extern const char unk_142ECC630[0x400];
const char unk_142ECC630[0x400] = {1, 2, 3, 4, 5};
extern const void *const unk_142F27760[];
const void *const unk_142F27760[4] = {};
extern const unsigned char unk_142EC7630[0xD2C];
const unsigned char unk_142EC7630[0xD2C] = {9, 8, 7};
char unk_150447490[0x200000];
void *(*unk_14310FEC0)(void *, unsigned int, int, int, void *, const char *, int) = MakeHeap;
void *unk_1486EFA90 = (void *)0x90, *unk_1486EFAA8 = (void *)0xA8;
void *unk_150446E80;
bool unk_14FEB3B6E;

// ---- the test ------------------------------------------------------------------------------------------------------
static const struct Region { const char *name; void *at; size_t size; } s_regions[] = {
#define X(type, name, count) {#name, (void *)&name, sizeof(name)},
	GLOBALS(X)
#undef X
	{"the fences", unk_1486F0F18, sizeof(unk_1486F0F18)}, {"the next fence", &unk_1486F0F58, sizeof(unk_1486F0F58)}, {"the quad", &unk_148704980, sizeof(unk_148704980)},
	{"the input", unk_1484B11A0, STATE_INPUT_SIZE}, {"the vertex buffer", &gfxBuf_dynamicVertexBuffer, sizeof(gfxBuf_dynamicVertexBuffer)},
	{"the 16-bit buffer", &unk_14A32C210, sizeof(unk_14A32C210)}, {"the raw buffer", &unk_14A32C240, sizeof(unk_14A32C240)},
	{"the index buffer", &unk_14A32C238, sizeof(unk_14A32C238)}, {"$whiteArray", unk_1486C3970, sizeof(GfxImage)},
};

static u64 HashMemory()
{
	u64 hash = 0;
	for (size_t at = 0; at < s_memoryUsed; at += 8)
		if (const u64 word = *(const u64 *)(s_memory + at))
			hash = (hash ^ (word + at)) * 0x100000001B3ull;
	return hash;
}

static u8 s_whitePixels[8 * 8 * 4 + 4 * 4 * 4];

// Runs the start on one side and keeps what it left in the globals.
static char *RunStart(int side, const GfxWindowParms *parms, u64 *hash)
{
	size_t total = 0;
	for (const Region &r : s_regions)
		total += r.size, memset(r.at, 0, r.size);
	memset(occlusionQueryArray, 0xCC, sizeof(occlusionQueryArray));  // what the start sets to 0
	unk_1486F0F58 = 5;
	memset(gfxCmdBufSourceState, 0, STATE_ROOM);
	munmap(s_memory, MEMORY_ROOM);
	mmap(s_memory, MEMORY_ROOM, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0);
	s_memoryUsed = 0;
	s_log[0] = 0;
	s_statistics = s_statisticsHash = s_errors = 0;
	s_copies[side] = 0;
	UseVulkan(side == 1);
	GfxImage *white = s_whiteNow = &s_white[side];
	memset(white, 0, sizeof(*white));
	const D3D11_SUBRESOURCE_DATA pixels[2] = {{s_whitePixels, 32, 0}, {s_whitePixels + 256, 16, 0}};
	Image_Create2DTextureArray(white, 8, 8, 1, 2, 0, DXGI_FORMAT_R8G8B8A8_UNORM, pixels);
	white->width = white->height = 8, white->depth = 1, white->levelCount = 2, white->streaming = 3, white->format = DXGI_FORMAT_R8G8B8A8_UNORM;
	CHECK(::sub_141DAB5A0(parms), "the start failed");
	CHECK(!s_errors, "%u errors: %s", s_errors, gfxVk.error);
	*hash = HashMemory();
	char *kept = (char *)malloc(total), *at = kept;
	for (const Region &r : s_regions)
		memcpy(at, r.at, r.size), at += r.size;
	return kept;
}

static void StartBothWays(const GfxWindowParms *parms)
{
	void *const device = dx_device, *const context = dx_context;
	for (u8 &p : s_whitePixels)
		p = (u8)Random(256);
	s_memory = (char *)mmap(nullptr, MEMORY_ROOM, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	char *kept[2], log[2][sizeof(s_log)];
	u64 hash[2];
	u32 statistics[2], statisticsHash[2];
	size_t used[2];
	for (int side = 0; side < 2; side++)
	{
		dx_device = side ? device : (void *)&s_deviceObject;
		dx_context = side ? context : (void *)&s_nullObject;
		kept[side] = RunStart(side, parms, &hash[side]);
		memcpy(log[side], s_log, sizeof(s_log));
		statistics[side] = s_statistics, statisticsHash[side] = s_statisticsHash, used[side] = s_memoryUsed;
		CHECK((unk_150446E80 != nullptr) == !side, "the texture glyphs are written to first");
		unk_150446E80 = nullptr;
	}
	CHECK(!strcmp(log[0], log[1]), "other steps:\n%s\nthe original's:\n%s", log[1], log[0]);
	CHECK(!strcmp(log[0], "store;targets 32 24 64 48 0 0;heap 200000 2 2 FreeType;modules 0xf7f7;glyphs;AFC0;6C50;callback 1 1;frame;noise;event 1 0;"
		"thread 1 15;resume 0x7e7e;28B0;materials;"), "the steps: %s", log[0]);
	CHECK(statistics[0] == statistics[1] && statisticsHash[0] == statisticsHash[1], "the memory statistics differ (%u, %u)", statistics[0], statistics[1]);
	CHECK(used[0] == used[1] && hash[0] == hash[1], "the memory asked for differs (%zu, %zu)", used[0], used[1]);
	CHECK(s_copies[0] == 3 && s_copies[1] == 3, "%u copies of $white, the original %u", s_copies[1], s_copies[0]);
	u32 objects = 0;
	const char *a = kept[0], *b = kept[1];
	for (const Region &r : s_regions)
	{
		for (size_t at = 0; at < r.size; at += 8)
		{
			u64 want = 0, got = 0;
			const size_t n = r.size - at < 8 ? r.size - at : 8;
			memcpy(&want, a + at, n), memcpy(&got, b + at, n);
			if (want == got)
				continue;
			bool fake = false;
			for (u32 i = 0; i < s_fakeCount && !fake; i++)
				fake = (u64)s_fakeList[i] == want;
			char what[64];
			snprintf(what, sizeof(what), "%s +%zX", r.name, at);
			CHECK(fake, "%s: %llX, the original's %llX", what, got, want);
			if (fake)
				CompareView(what, (const void *)want, (void *)got), objects++;
		}
		a += r.size, b += r.size;
	}
	CHECK(objects > 800, "only %u objects made", objects);
	printf("%u objects, %zu MB\n", objects, used[1] >> 20);

	const GfxTextureObject *array = (const GfxTextureObject *)((GfxViewObject *)((GfxImage *)unk_1486C3970)->texture)->resource;
	const u8 nothing[64] = {};
	for (u32 slice = 0; slice < 3; slice++)
	{
		CheckLevel("$whiteArray", const_cast<GfxTextureObject *>(array), 0, slice, s_whitePixels, 256);
		CheckLevel("$whiteArray", const_cast<GfxTextureObject *>(array), 1, slice, nothing, 64);
	}
	for (int side = 0; side < 2; side++)
	{
		UseVulkan(side == 1);
		s_glyphsFail = 1;
		unk_150446E68 = nullptr;
		dx_device = side ? device : (void *)&s_deviceObject;
		CHECK(!::FontCache_Init(), "FreeType's failure goes unnoticed");
		CHECK(::FontCache_Init(), "a glyph cache that is there");  // the test's FreeType leaves a library all the same
	}
	dx_device = device, dx_context = context;
	UseVulkan(true);
}

// ---- fullscreen ------------------------------------------------------------------------------------------------------
static void FillParms(GfxWindowParms *parms)
{
	*parms = {};
	parms->hwnd = win_hWnd;
	parms->hz = (float)Value(s_r_refreshRate);
	parms->fullscreen = Value(s_r_fullscreen) == 1;
	parms->monitor = Value(s_r_monitor);
	parms->sceneWidth = parms->displayWidth = Value(s_r_mode) >> 16;
	parms->sceneHeight = parms->displayHeight = Value(s_r_mode) & 0xFFFF;
}

// The driver's side of having a monitor to oneself, which this machine's hasn't: who asked for what, and what it answers.
static u32 s_taken, s_asked, s_given, s_swapChainsForMonitor, s_monitorQueries;
static bool s_refuseMonitor, s_cantMonitor, s_loseAtPresent, s_loseAtAcquire;
static VkSwapchainKHR s_holder;
static const void *s_monitorAsked;
static void CheckExclusiveChain(const void *next)
{
	const GfxVkFullScreenExclusiveInfo *info = (const GfxVkFullScreenExclusiveInfo *)next;
	const GfxVkFullScreenExclusiveMonitor *monitor = info ? (const GfxVkFullScreenExclusiveMonitor *)info->pNext : nullptr;
	CHECK(info && info->sType == 1000255000 && info->fullScreenExclusive == 3 && monitor && monitor->sType == 1000255001 && !monitor->pNext, "what fullscreen is asked with");
	s_monitorAsked = monitor ? monitor->hmonitor : nullptr;
}
static VkResult VKAPI_PTR SurfaceCapabilities2(VkPhysicalDevice, const VkPhysicalDeviceSurfaceInfo2KHR *info, VkSurfaceCapabilities2KHR *caps)
{
	CheckExclusiveChain(info->pNext);
	CHECK(info->surface == gfxVk.swap.surface && caps->pNext, "a surface query");
	((GfxVkFullScreenExclusiveCaps *)caps->pNext)->fullScreenExclusiveSupported = !s_cantMonitor;
	s_monitorQueries++;
	return VK_SUCCESS;
}
static PFN_vkDestroySwapchainKHR s_destroySwapchain;
static VkResult VKAPI_PTR CreateSwapchainForMonitor(VkDevice device, const VkSwapchainCreateInfoKHR *info, const VkAllocationCallbacks *a, VkSwapchainKHR *out)
{
	VkSwapchainCreateInfoKHR plain = *info;
	plain.pNext = nullptr;
	CHECK(!s_holder, "a swap chain that still has the monitor is replaced");
	if (info->pNext)
		CheckExclusiveChain(info->pNext), s_swapChainsForMonitor++;
	s_swapChains++;
	return s_createSwapchain(device, &plain, a, out);
}
static VkResult VKAPI_PTR TakeMonitor(VkDevice, VkSwapchainKHR swapchain)
{
	s_asked++;
	CHECK(!s_holder && swapchain == gfxVk.swap.swapchain, "the monitor is taken twice");
	if (s_refuseMonitor)
		return VK_ERROR_INITIALIZATION_FAILED;
	s_taken++;
	s_holder = swapchain;
	return VK_SUCCESS;
}
static VkResult VKAPI_PTR GiveMonitor(VkDevice, VkSwapchainKHR swapchain)
{
	CHECK(s_holder == swapchain, "a monitor given back that isn't held");
	s_holder = VK_NULL_HANDLE;
	s_given++;
	return VK_SUCCESS;
}
static VkResult VKAPI_PTR AcquireOrLose(VkDevice device, VkSwapchainKHR swapchain, uint64_t timeout, VkSemaphore semaphore, VkFence fence, u32 *index)
{
	if (s_loseAtAcquire)
	{
		s_loseAtAcquire = false;
		s_holder = VK_NULL_HANDLE;
		return VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT;
	}
	return s_acquire(device, swapchain, timeout, semaphore, fence, index);
}
static VkResult VKAPI_PTR PresentOrLose(VkQueue queue, const VkPresentInfoKHR *info)
{
	const VkResult result = s_present(queue, info);
	if (!s_loseAtPresent)
		return result;
	s_loseAtPresent = false;
	s_holder = VK_NULL_HANDLE;
	return VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT;
}
static void SimulateExclusive()
{
	CHECK(!gfxVk.canBeExclusive, "the driver can do it after all: test with it");
	gfxVk.canBeExclusive = true;
	vk.GetPhysicalDeviceSurfaceCapabilities2KHR = SurfaceCapabilities2;
	vk.AcquireFullScreenExclusiveModeEXT = TakeMonitor;
	vk.ReleaseFullScreenExclusiveModeEXT = GiveMonitor;
	s_createSwapchain = vk.CreateSwapchainKHR, vk.CreateSwapchainKHR = CreateSwapchainForMonitor;
	s_acquire = vk.AcquireNextImageKHR, vk.AcquireNextImageKHR = AcquireOrLose;
	s_present = vk.QueuePresentKHR, vk.QueuePresentKHR = PresentOrLose;
}

static bool Frame()
{
	gfxvk::sub_141D46720();
	return GfxVk_LastPresented();
}
static bool Exclusive() { return gfxVk.swap.exclusive && s_holder == gfxVk.swap.swapchain; }

// The video settings as a player or the engine changes them, then the check that follows in the same frame. What Windows was asked for.
static const char *Change(dvar_t *dvar = nullptr, int value = 0, dvar_t *dvar2 = nullptr, int value2 = 0)
{
	if (dvar)
		SetLatched(dvar, value);
	if (dvar2)
		SetLatched(dvar2, value2);
	dx_needVideoChange = true;
	s_log[0] = 0;
	::sub_141DAC790();
	CHECK(!dx_needVideoChange && !dx_changingVideoMode && !dx_movingWindow && dx_needResize, "after the change: %d %d %d %d", dx_needVideoChange, dx_changingVideoMode,
		dx_movingWindow, dx_needResize);
	dx_needResize = false;
	static char windows[1024];
	windows[0] = 0;
	for (char *at = strtok(s_log, ";"); at; at = strtok(nullptr, ";"))
	{
		// setting the same mode again only puts the window back
		const size_t length = strlen(at), before = strlen(windows);
		const bool again = before > length && !strncmp(windows + before - length - 1, at, length);
		if (!again && (!strncmp(at, "mode ", 5) || !strncmp(at, "restore ", 8) || !strncmp(at, "window ", 7) || !strncmp(at, "sleep ", 6)))
			strcat(windows, at), strcat(windows, ";");
	}
	return windows;
}
#define CHANGED(call, expected) do { const char *got = call; CHECK(!strcmp(got, expected), "%s: %s", #call, got); } while (0)

static void Activate(WPARAM active, bool inFront)
{
	s_inFront = inFront;
	s_log[0] = 0;
	::sub_1423F3CE0(win_hWnd, WM_ACTIVATE, active, 0);
}

static void FullscreenTest()
{
	// started in fullscreen at 144 Hz, over a 60 Hz desktop
	CHECK(Exclusive() && s_swapChainsForMonitor == 1 && s_taken == 1 && s_monitorAsked == (void *)1, "at the start: %u chains, taken %u times", s_swapChainsForMonitor, s_taken);
	CHECK(s_monitors[0].rate == 144, "%u Hz", s_monitors[0].rate);
	// something takes the monitor away for a moment
	s_loseAtPresent = true;
	CHECK(!Frame() && !Exclusive() && !gfxVk.lost, "a present that lost the monitor");
	CHECK(Frame() && Exclusive() && s_taken == 2, "it is taken again");
	s_loseAtAcquire = true;
	CHECK(Frame() && Exclusive() && s_taken == 3, "lost before the picture was asked for: taken again in the same frame");
	// and keeps it for longer: frames still show, and the driver isn't asked every time
	s_refuseMonitor = true, s_loseAtPresent = true;
	const u32 chains = s_swapChains, asked = s_asked;
	CHECK(!Frame(), "lost");
	for (u32 i = 0; i < 2 * GFXVK_EXCLUSIVE_RETRY; i++)
		CHECK(Frame() && !Exclusive(), "a frame without the monitor");
	CHECK(s_swapChains == chains + 1 && s_asked - asked == 2, "asked %u times, with %u swap chains", s_asked - asked, s_swapChains - chains);
	s_refuseMonitor = false;
	for (u32 i = 0; i < GFXVK_EXCLUSIVE_RETRY; i++)
		CHECK(Frame(), "a frame until it is asked again");
	CHECK(Exclusive(), "the monitor is free again");

	// Alt+Tab: the desktop's mode at once, the window in the next check; and back
	Activate(0, false);
	CHECK(strstr(s_log, "restore 0 0;"), "leaving: %s", s_log);
	CHECK(s_monitors[0].rate == 60 && dx_needVideoChange && dx_needFullscreen && Value(s_r_fullscreen) == 1 && s_r_fullscreen->latched.integer == 0, "left");
	CHECK(Frame() && !Exclusive() && !s_holder && s_given >= 1 && !gfxVk.swap.controlsMonitor, "the monitor is given back");
	CHANGED(Change(), "");
	CHECK(Value(s_r_fullscreen) == 0 && dx_needFullscreen, "in a window");
	CHECK(Frame() && s_swapChainsForMonitor == 4, "%u swap chains for the monitor", s_swapChainsForMonitor);
	::sub_141DAC790();
	CHECK(Value(s_r_fullscreen) == 0 && !dx_needVideoChange, "back without being in front");
	Activate(1, true);
	CHECK(dx_needVideoChange && !dx_needFullscreen && s_r_fullscreen->latched.integer == 1, "back in front");
	CHANGED(Change(), "mode 0 1920x1080@144 4;window 0 0 1920x1080;");
	CHECK(Frame() && Exclusive() && Value(s_r_fullscreen) == 1, "in fullscreen again");

	// another rate, one Windows refuses, a size the monitor doesn't have
	CHANGED(Change(s_r_refreshRate, 60), "mode 0 1920x1080@60 4;window 0 0 1920x1080;");
	CHECK(Frame() && Exclusive() && s_monitors[0].rate == 60, "at 60 Hz");
	s_refuseRate = true;
	CHANGED(Change(s_r_refreshRate, 144), "mode 0 1920x1080@144 4;mode 0 1920x1080@0 4;window 0 0 1920x1080;");
	s_refuseRate = false;
	CHANGED(Change(s_r_refreshRate, 0), "window 0 0 1920x1080;");  // the fastest, which it is in now
	CHANGED(Change(s_r_mode, 800 << 16 | 600), "mode 0 800x600@1 4;window 0 0 800x600;");
	CHANGED(Change(s_r_mode, 1000 << 16 | 700), "mode 0 1000x700@0 4;window 0 0 800x600;");
	CHECK(Frame() && Exclusive(), "over a mode that stayed");

	// borderless and back: only the game's own mode ends
	CHANGED(Change(s_r_fullscreen, 2), "restore 0 0;");
	CHECK(Frame() && !Exclusive() && !gfxVk.swap.controlsMonitor && s_monitors[0].rate == 60, "borderless");
	CHANGED(Change(s_r_fullscreen, 1, s_r_mode, 1920 << 16 | 1080), "mode 0 1920x1080@144 4;window 0 0 1920x1080;");
	CHECK(Frame() && Exclusive(), "from borderless to fullscreen");
	// a driver that has the extension but not for this window
	s_cantMonitor = true;
	Change(s_r_fullscreen, 0);
	CHECK(Frame(), "in a window");
	Change(s_r_fullscreen, 1);
	const u32 before = s_asked;
	for (u32 i = 0; i < GFXVK_EXCLUSIVE_RETRY + 5; i++)
		CHECK(Frame() && !Exclusive(), "fullscreen without the driver's help");
	CHECK(s_asked == before && s_monitors[0].rate == 144, "asked all the same");
	s_cantMonitor = false;
}

static void MonitorsTest()
{
	CHECK(!Exclusive() && !s_swapChainsForMonitor && !s_monitorQueries, "a window asks for no monitor");
	// "left" is the second monitor the game counts: another size than its desktop's, at the only rate there is
	CHANGED(Change(s_r_fullscreen, 1), "mode 1 1280x960@75 4;window -1280 40 1280x960;");
	CHECK(Frame() && Exclusive() && s_monitorAsked == (void *)2 && Value(s_r_currentMonitor) == 2, "on monitor %d", Value(s_r_currentMonitor));
	// to the first, whose desktop has that mode already
	s_windowOn = 3;
	CHANGED(Change(s_r_monitor, 1, s_r_mode, 2560 << 16 | 1440), "restore 1 0;sleep 1000;window 0 0 2560x1440;");
	CHECK(Frame() && Exclusive() && s_monitorAsked == (void *)4 && Value(s_r_currentMonitor) == 1, "on monitor %d", Value(s_r_currentMonitor));
	// one there isn't: where the window is
	CHANGED(Change(s_r_monitor, 9), "sleep 1000;window 0 0 2560x1440;");
	CHECK(Value(s_r_currentMonitor) == 1, "on monitor %d", Value(s_r_currentMonitor));
	s_windowOn = 1;
	CHANGED(Change(s_r_monitor, 0, s_r_mode, 1280 << 16 | 960), "sleep 1000;mode 1 1280x960@75 4;window -1280 40 1280x960;");
	CHECK(Value(s_r_currentMonitor) == 2, "on monitor %d", Value(s_r_currentMonitor));
	// from one monitor straight to another, without leaving fullscreen between
	SetNow(s_r_monitor, 1), SetNow(s_r_mode, 2560 << 16 | 1440);
	s_log[0] = 0;
	::sub_141DAC020();
	CHECK(!strcmp(s_log, "restore 1 0;window 0 0 2560x1440;"), "straight to the first: %s", s_log);
	SetNow(s_r_monitor, 2), SetNow(s_r_mode, 1280 << 16 | 960);
	::sub_141DAC020();
	Frame();
}

// ---- the end ---------------------------------------------------------------------------------------------------------
void *unk_143B131F0[1], *unk_1486C3958, *unk_15467D0A8, *unk_15467D0A0, *unk_1546790C0, *unk_1546790B0, *unk_14FEB3A20, *unk_14FEB3B40, *unk_14FEB3A18;
void *unk_14FEB3A28, *unk_14FEB3B38, *unk_14FEB3A10, *unk_1486F0E58, *unk_1486F0E60, *unk_1486F0E70;
int unk_143B13244;
bool unk_14FEB3B6F;
GfxBuffer unk_14A5086B8, unk_14A860618, unk_14A8604D8, unk_14A860578, g_fxaaWorkQueueHBuffer, g_fxaaWorkQueueVBuffer, g_fxaaIndirectBuffer, g_smaaFilmicWorkQueueBuffer, g_smaaMorphologicalWorkQueueHBuffer, g_smaaMorphologicalWorkQueueVBuffer, g_smaaIndirectBuffer;
char unk_14FD313D0[16];
unsigned int unk_1486C3938;
void sub_141DAD010(bool *running) { *running = false; }
void sub_141364230(void *) {}
void sub_1414E0180() { Log("map;"); }
void sub_14156BF50(bool) {}
long long unk_14A956CA0, unk_14AA50400;
void sub_14238C5E0(void *) { Log("memory;"); }
extern "C" int MFShutdown() { return 0; }
int FT_Done_Library(void *) { return 0; }
extern "C" int NvAPI_Stereo_DestroyHandle(void *) { return 0; }

static void EndTest()
{
	static GfxRenderTarget targets[RENDER_TARGET_COUNT];
	memcpy(targets, s_targets, sizeof(s_targets));
	gfx_renderTargetState = targets;
	unk_143B1F343 = false;
	const bool changed = s_monitors[0].rate != s_monitors[0].desktop[2] || (s_monitorTotal > 1 && s_monitors[1].width == 1280 && s_monitors[1].height == 960);
	dx_windowHwnd = win_hWnd;
	GfxVkBuffer_Destroy(&s_readback);
	sub_141D4A500(SAMPLER_STATE_DEFAULT);
	// things nobody releases, of the kinds the start doesn't leave
	GfxVkBlendState blend = {};
	CHECK(GfxBlendObject_Get(&blend) && GfxViewObject_CreateBuffer(GfxBufferObject_Create(64, false, nullptr), VK_FORMAT_UNDEFINED, 0, 64, true)
		&& GfxQueryObject_Create(true), "%s", gfxVk.error);
	// what the start made, which the end is to let go of
	void **const made[] = {&unk_148704FD8, &unk_14A8607D0[2].buffer, &unk_14A8607D0[2].view, &unk_14A860870[3].buffer, &unk_14A508640[1].buffer, &unk_148704FE0[0].ib,
		&unk_1487053D0[5].vb.buffer, &unk_1487049B8[23].ib, &unk_148704EF8[2].vb.buffer, &unk_148705520[5], &unk_148704980.vb.buffer, &unk_14A860460[2].view,
		&unk_14A322870[29].buffer.buffer, &unk_1486C3968, (void **)(unk_14A503FA0 + 3 * 0x11A0 + 0x8), (void **)(unk_14A503FA0 + 0x938),
		(void **)(unk_14A503FA0 + 0x11A0 + 0x1118), (void **)(unk_14B21EE80 + 3 * 0x21F0 + 0x30 + 2 * 0xB40 + 0x440 + 31 * 0x38), (void **)(unk_1486C3970 + IMAGE_TEXTURE)};
	for (void **object : made)
		CHECK(*object, "object %d isn't there before the end", (int)(&object - made));
	s_log[0] = 0;
	::sub_141DAD310();
	for (void **object : made)
		CHECK(!*object, "an object is still there after the end");
	u32 memories = 0;
	for (const char *at = s_log; (at = strstr(at, "memory;")); at++)
		memories++;
	CHECK(memories == 24, "%u meshes' vertices given back", memories);
	const char *restore = strstr(s_log, "restore "), *closed = strstr(s_log, "window destroyed, surface 0;");
	CHECK((restore != nullptr) == changed && closed && (!restore || restore < closed), "the end: %s", s_log);
	CHECK(!dx_device && !dx_context && !dx_swapChain && !dx_windowHwnd && !gfxVk.device && !gfxVk.instance && !s_holder, "something is left");
	for (u32 m = 0; m < s_monitorTotal; m++)
		CHECK(s_monitors[m].width == s_monitors[m].desktop[0] && s_monitors[m].rate == s_monitors[m].desktop[2], "monitor %u's mode is left changed", m);
}

enum : DWORD { SHOWS = DISPLAY_DEVICE_ATTACHED_TO_DESKTOP, FIRST = SHOWS | DISPLAY_DEVICE_PRIMARY_DEVICE };
static DEVMODEA Mode(u32 width, u32 height, u32 rate, u32 bits = 32)
{
	DEVMODEA mode = {};
	mode.dmPelsWidth = width, mode.dmPelsHeight = height, mode.dmDisplayFrequency = rate, mode.dmBitsPerPel = bits;
	return mode;
}

static bool Ends(void (*call)())
{
	if (setjmp(s_ended))
		return true;
	call();
	return false;
}

static int StartTest(u64 number)
{
	s_random = number + 77;
	static Monitor one[] = {{"\\\\.\\DISPLAY1", FIRST, 0, 0, {Mode(1920, 1080, 144), Mode(640, 480, 60), Mode(1920, 1080, 60), Mode(1024, 768, 60, 16),
		Mode(1920, 1080, 60), Mode(800, 600, 1), Mode(1280, 599, 60), Mode(799, 600, 60)}, 1920, 1080, 60}};
	static Monitor several[] = {{"off", 0, 0, 0, {Mode(800, 600, 60)}, 800, 600, 60},
		{"left", SHOWS, -1280, 40, {Mode(1280, 1024, 75), Mode(1280, 960, 75), Mode(1280, 1024, 85)}, 1280, 1024, 75},
		{"mirror", SHOWS | DISPLAY_DEVICE_MIRRORING_DRIVER, 0, 0, {Mode(800, 600, 60)}, 800, 600, 60},
		{"main", FIRST, 0, 0, {Mode(2560, 1440, 165)}, 2560, 1440, 165},
		{"small", SHOWS, 2560, 0, {Mode(640, 480, 60)}, 720, 480, 0}};
	static Monitor many[10];
	for (Monitor &m : many)
		m = {"unknown", SHOWS, 0, 0, {}, 0, 0, 0};
	static const struct
	{
		Monitor *monitors;
		u32 count, windowOn;
		int number, fullscreen, wanted[3], current;
		bool lowest;
		int place[4], size[2];
		const char *modes, *settings, *entered;
	} cases[] = {
		{one, 1, 0, 0, 1, {1920, 1080, 144}, 1, false, {0, 0, 1920, 1080}, {1920, 1080}, "800x600@60 1920x1080@60 1920x1080@144;", "2FF0;chosen 0;saved 0;",
			"mode 0 1920x1080@144 4;window 0 0 1920x1080;"},
		{several, 5, 1, 2, 0, {1280, 960, 0}, 99, true, {-1280, 40, 1280, 1024}, {1280, 1024}, "2560x1440@165;1280x960@75 1280x1024@75 1280x1024@85;720x480@60;", "2FF0;low;", ""},
		{many, 10, 99, 3, 2, {1111, 777, 60}, 99, false, {0, 0, 1111, 777}, {1111, 777}, "1111x777@60;1111x777@60;1111x777@60;1111x777@60;1111x777@60;1111x777@60;1111x777@60;1111x777@60;",
			"2FF0;chosen 0;saved 0;", ""},
	};
	const auto &c = cases[number % 3];

	// what can stop the game from starting
	s_monitorTotal = 0;
	CHECK(Ends(gfxvk::sub_141DAA790) && strstr(s_log, "ended: No monitor") && !gfxVk.device, "without a monitor: %s", s_log);
	s_monitors = c.monitors, s_monitorTotal = c.count, s_windowOn = c.windowOn;
	for (u32 i = 0; i < c.count; i++)
		s_monitors[i].desktop[0] = s_monitors[i].width, s_monitors[i].desktop[1] = s_monitors[i].height, s_monitors[i].desktop[2] = s_monitors[i].rate;
	s_fillParms = FillParms;
	s_log[0] = 0;
	g_noVulkan = true;
	CHECK(Ends(gfxvk::sub_141DAA790) && strstr(s_log, "ended: Vulkan could not be started: ") && !dx_device, "without Vulkan: %s", s_log);
	g_noVulkan = false;
	s_log[0] = 0;

	SetNow(s_r_monitor, c.number), SetNow(s_r_fullscreen, c.fullscreen), SetNow(s_r_currentMonitor, 99);
	SetNow(s_r_mode, c.wanted[0] << 16 | c.wanted[1]), SetNow(s_r_refreshRate, c.wanted[2]);
	SetNow(s_unk_1486BF0E0, 1), SetNow(s_in_mouse, 1);
	unk_158835227 = c.lowest;
	dx_gpuCount = 7, dx_nvapiInitialized = dx_stereoActivated = true;
	static char cacheFolder[] = "/tmp/t7-layer-start-XXXXXX";
	g_cacheFolder = mkdtemp(cacheFolder);
	CHECK(!Ends(gfxvk::sub_141DAA790), "%s", s_log);
	CHECK(gfxVk.pipelineCache, "the start opens the cache");
	CHECK(!strcmp(s_log, c.settings), "the settings: %s", s_log);
	CHECK(Value(s_unk_1486BEFB8) == !c.lowest, "whether settings were chosen");
	char listed[1024] = "";
	for (int i = 0; i < dx_monitorCount; i++)
		for (u32 m = 0; m < dx_modeCount[i]; m++)
		{
			const DXGI_MODE_DESC *mode = &dx_modes[i][m];
			CHECK(mode->Format == DXGI_FORMAT_R8G8B8A8_UNORM && mode->RefreshRate.Denominator == 1, "a mode's format");
			sprintf(listed + strlen(listed), "%ux%u@%u%c", mode->Width, mode->Height, mode->RefreshRate.Numerator, m + 1 == dx_modeCount[i] ? ';' : ' ');
		}
	CHECK(!strcmp(listed, c.modes) && Value(s_r_monitorCount) == dx_monitorCount, "%d monitors: %s", dx_monitorCount, listed);
	CHECK(dx_gpuCount == 1 && dx_gpuCountDetected == 1 && !dx_nvapiInitialized && !dx_stereoActivated && unk_1486F0F5C == 2, "one GPU, no extensions");
	CHECK(Value(s_r_fullscreen) == c.fullscreen, "r_fullscreen is %d", Value(s_r_fullscreen));
	CHECK(!strcmp(unk_159B7FA4C, gfxVk.properties.deviceName) && unk_159B7FA48 > 0, "the card: %s, %d MB", unk_159B7FA4C, unk_159B7FA48);
	CHECK(((GfxObject *)dx_device)->kind == GFXOBJ_DEVICE && ((GfxObject *)dx_context)->kind == GFXOBJ_CONTEXT && gfxVk.recording, "the device");
	int place[4];
	gfxvk::sub_141DA9270(&place[0], &place[1], &place[2], &place[3]);
	CHECK(!memcmp(place, c.place, sizeof(place)), "the monitor chosen: %d %d %d %d", place[0], place[1], place[2], place[3]);
	s_log[0] = 0;
	gfxvk::sub_141DA94D0();
	char mode[64];
	sprintf(mode, "r_mode %dx%d 0;", c.place[2], c.place[3]);
	CHECK(!strcmp(s_log, mode), "the borderless mode: %s", s_log);
	gfxvk::sub_141DAC020();
	CHECK(Value(s_r_currentMonitor) == 99, "the window's monitor before there is a window");

	// the window, then everything else
	GfxWindowParms parms;
	FillParms(&parms);
	UseVulkan(true);
	SimulateExclusive();
	s_log[0] = 0;
	CHECK(gfxvk::sub_141DAB250(&parms) == 0 && dx_swapChain && gfxVk.swap.surface, "the window: %s", gfxVk.error);
	CHECK(!strcmp(s_log, c.entered), "the window: %s", s_log);
	CHECK(dx_monitorWidth == c.size[0] && dx_monitorHeight == c.size[1] && dx_monitorSizeKnown, "the window's monitor: %dx%d", dx_monitorWidth, dx_monitorHeight);
	CHECK(Value(s_r_currentMonitor) == c.current, "the window is on monitor %d", Value(s_r_currentMonitor));
	CHECK(s_rawInput == 1, "raw input");
	s_context = (GfxContext *)dx_context;
	for (u32 i = 0; i < 12; i++)
	{
		const GfxBufferObject *buffer = (const GfxBufferObject *)dx_constantBuffers[i];
		CHECK((buffer != nullptr) == s_constantBufferUsed[i], "constant buffer %u", i);
		if (buffer)
			CHECK(buffer->size == s_constantBufferSize[i] && buffer->constantSlot == (int)i && s_context->constants[GFXVK_PS][i] == buffer, "constant buffer %u", i);
	}
	const int fullscreen = Value(s_r_fullscreen);
	SetNow(s_r_fullscreen, 0);  // the borderless size was asked for above; the original asks DXGI for it
	RememberDirect3D();
	CHECK(GfxVkBuffer_Create(&s_readback, 1 << 20, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true), "readback");
	MakeTarget(&s_targets[0], 1, 64, 1, 1, true);
	MakeTarget(&s_targets[RENDER_TARGET_BACK_BUFFER], 1, 64, 1, 1, true);
	parms.displayWidth = 64, parms.displayHeight = 48;
	StartBothWays(&parms);
	memset(&s_targets[RENDER_TARGET_BACK_BUFFER], 0, sizeof(GfxRenderTarget));
	vidConfig_displayWidth = 64, vidConfig_displayHeight = 48;
	sub_141DD27B0(&s_targets[RENDER_TARGET_BACK_BUFFER]);
	for (u32 i = 0; i < 3; i++)
	{
		gfxvk::sub_141D46720();
		CHECK(GfxVk_LastPresented(), "a frame isn't shown: %s", gfxVk.error);
	}
	SetNow(s_r_fullscreen, fullscreen);
	if (number % 3 == 0)
		FullscreenTest();
	else if (number % 3 == 1)
		MonitorsTest();
	char *code = (char *)calloc(1, 100);
	const GfxVkShaderKey key = GfxVkDiskCache_Key(code, 100);
	DxbcShader shader = {};
	shader.wordCount = 6;
	shader.spirv = (u32 *)GfxVkPlatform_Alloc(24);
	shader.spirv[5] = 1 << 16;
	GfxVkDiskCache_KeepShader(&key, &shader);
	EndTest();
	CHECK(GfxVkDiskCache_Counts().shadersWritten == 1, "the end writes what is left to write");
	char path[64];
	sprintf(path, "%s/vulkan_shaders.bin", cacheFolder);
	CHECK(!unlink(path) && !rmdir(cacheFolder), "the cache's files");
	return s_failures;
}

// The window procedure's own.
UINT unk_159B818F8;
bool unk_15A3F81F0, unk_1548A646F, s_mouseInitialized, s_mouseActive;
int unk_1440E38F8, unk_149BBCB98, unk_149BBCB9C, unk_15A3F7DE8, unk_149059E0C, unk_1490E7E44;
HCURSOR unk_15A3F7DE0, unk_15A3F81F8[2];
int win_active, win_minimized, win_appActive, win_showCursor, win_inSizeMove, sys_timeInitialized, sys_timeBase;
DWORD win_lastMessageTime;
volatile bool sys_windowThreadQuit, sys_rawInputThreadQuit;
bool dx_changingVideoMode, dx_needResize, dx_movingWindow;
int _Init_thread_epoch;
extern "C" void _Init_thread_header(int *) {}
extern "C" void _Init_thread_footer(int *) {}
void Sys_QueEvent(int, int, int, int, int, int, void *) {}
char sub_1423F3C00(LPARAM, WPARAM) { return 0; }
void sub_1423BDAE0(int) {}
void sub_1423BD2E0(unsigned int) {}
void Cbuf_AddText(int, const char *) {}
void Cbuf_InsertText(int, const char *) {}
void sub_142219A10() { abort(); }
void IN_RecenterMouse() {}
DelayedRelease unk_1431422D0[DELAYED_RELEASE_COUNT], *unk_1431422C0, *unk_1431422C8 = unk_1431422D0;
