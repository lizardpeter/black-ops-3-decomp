// runtime/loader/xinput_proxy.c: XINPUT9_1_0.dll in the game folder, which loads the enhanced build.
//
// BlackOps3.exe (Store) imports XInputGetState and XInputSetState from XINPUT9_1_0.dll, and Windows looks in the
// game's folder before the system folder for it. This DLL forwards XInput (all four of xinput9_1_0's exports) to the
// system's xinput9_1_0.dll, so controllers work as before. When the process is the supported Store executable
// (checked by PE timestamp and image size), it also:
// - loads the offline GDK runtime, xgameruntime.dll, from the game folder. The exe loads xgameruntime.dll later with
//   LoadLibraryExA(..., LOAD_LIBRARY_SEARCH_SYSTEM32) (14291FC80); a module of that name is already loaded, so the
//   loader hands back this one and the system's Xbox runtime is never loaded. Nothing outside the game folder is
//   installed or changed;
// - loads the enhanced build, recon.dll, from the game folder, and checks its redirect table (`t7_redirects`,
//   tools/runtime_link.py): every replaced exe function must still start with the bytes the build saw;
// - writes the redirects (a 14-byte jump at each replaced function's entry) when the offline GDK runtime calls
//   T7LoaderInstallRedirects, from the exe's own GDK initialization in WinMain: after the exe's TLS callbacks, before
//   the game's own initialization. With `+vulkan` on the command line the game draws with Vulkan: recon.dll's
//   t7_vulkan_redirects are written first, then t7_redirects without the functions that table already replaces.
// BlackOps3.exe stops if any of that fails. Other executables only get forwarding. Nothing on disk is changed;
// deleting the loader, xgameruntime.dll and recon.dll restores the game.
//
// What happened is written to t7_enhanced.log next to the DLL.

typedef unsigned char BYTE;
typedef unsigned short WORD;
typedef unsigned int DWORD;
typedef int BOOL;
typedef unsigned long long ULONG_PTR;
typedef unsigned long long SIZE_T;
typedef void *HANDLE;
typedef void *HMODULE;
typedef unsigned short WCHAR;
typedef void (*FARPROC)(void);

#define WINAPI __stdcall
#define DLL_PROCESS_ATTACH 1
#define PAGE_EXECUTE_READWRITE 0x40
#define GENERIC_WRITE 0x40000000
#define FILE_SHARE_READ 1
#define CREATE_ALWAYS 2
#define FILE_ATTRIBUTE_NORMAL 0x80
#define INVALID_HANDLE_VALUE ((HANDLE)(long long)-1)
#define MAX_PATH 260

#define EXE_TIMESTAMP 0x67363F2Au  // BlackOps3_MSStore
#define EXE_IMAGE_SIZE 0x1A53F000u

__declspec(dllimport) HMODULE WINAPI LoadLibraryW(const WCHAR *name);
__declspec(dllimport) FARPROC WINAPI GetProcAddress(HMODULE module, const char *name);
__declspec(dllimport) HMODULE WINAPI GetModuleHandleW(const WCHAR *name);
__declspec(dllimport) DWORD WINAPI GetModuleFileNameW(HMODULE module, WCHAR *path, DWORD size);
__declspec(dllimport) DWORD WINAPI GetSystemDirectoryW(WCHAR *path, DWORD size);
__declspec(dllimport) BOOL WINAPI VirtualProtect(void *address, SIZE_T size, DWORD protect, DWORD *old);
__declspec(dllimport) HANDLE WINAPI GetCurrentProcess(void);
__declspec(dllimport) BOOL WINAPI TerminateProcess(HANDLE process, DWORD exitCode);
__declspec(dllimport) void WINAPI OutputDebugStringA(const char *text);
__declspec(dllimport) BOOL WINAPI FlushInstructionCache(HANDLE process, const void *address, SIZE_T size);
__declspec(dllimport) BOOL WINAPI DisableThreadLibraryCalls(HMODULE module);
__declspec(dllimport) HANDLE WINAPI CreateFileW(const WCHAR *name, DWORD access, DWORD share, void *security,
                                               DWORD disposition, DWORD flags, HANDLE templ);
__declspec(dllimport) BOOL WINAPI WriteFile(HANDLE file, const void *data, DWORD size, DWORD *written, void *overlapped);
__declspec(dllimport) BOOL WINAPI CloseHandle(HANDLE handle);
__declspec(dllimport) const WCHAR *WINAPI GetCommandLineW(void);

// -- the system xinput9_1_0.dll's exports; each export of this DLL jumps through its slot (xinput_stubs.s)
FARPROC xinput_slots[4];
static const char *const xinput_names[4] = {"XInputGetCapabilities", "XInputGetDSoundAudioDeviceGuids",
                                            "XInputGetState", "XInputSetState"};

static DWORD WINAPI NotConnected(void) { return 1167; }  // ERROR_DEVICE_NOT_CONNECTED, if the system DLL is missing

static DWORD Append(WCHAR *path, DWORD n, const char *name)
{
	for (DWORD i = 0; ; ++i)
	{
		path[n + i] = (WCHAR)name[i];
		if (!name[i])
			return n + i;
	}
}

static void LoadSystemXInput(void)
{
	WCHAR path[MAX_PATH];
	DWORD n = GetSystemDirectoryW(path, MAX_PATH - 20);
	HMODULE real = n && n < MAX_PATH - 20 ? (Append(path, n, "\\xinput9_1_0.dll"), LoadLibraryW(path)) : 0;
	for (int i = 0; i < 4; ++i)
	{
		FARPROC f = real ? GetProcAddress(real, xinput_names[i]) : 0;
		xinput_slots[i] = f ? f : (FARPROC)NotConnected;
	}
}

// -- the log
static HANDLE s_log = INVALID_HANDLE_VALUE;

static void Log(const char *text)
{
	DWORD n = 0, written;
	while (text[n])
		++n;
	if (s_log != INVALID_HANDLE_VALUE)
		WriteFile(s_log, text, n, &written, 0);
}

static void LogHex(unsigned long long v)
{
	char buf[19] = "0x";
	for (int i = 0; i < 16; ++i)
		buf[2 + i] = "0123456789ABCDEF"[(v >> (60 - 4 * i)) & 0xF];
	buf[18] = 0;
	Log(buf);
}

static BOOL Fail(const char *message)
{
	Log(message);
	OutputDebugStringA(message);
	if (s_log != INVALID_HANDLE_VALUE)
		CloseHandle(s_log);
	s_log = INVALID_HANDLE_VALUE;
	// Terminate even if the proxy was loaded dynamically or some jumps were already written.
	TerminateProcess(GetCurrentProcess(), 1114);  // ERROR_DLL_INIT_FAILED
	return 0;
}

static BOOL SameName(const WCHAR *path, const char *name)
{
	while (*name)
	{
		WCHAR ch = *path++;
		if (ch >= 'A' && ch <= 'Z')
			ch += 'a' - 'A';
		if (ch != (WCHAR)*name++)
			return 0;
	}
	return *path == 0;
}

// Whether the word is there by itself, not within a path or a quoted name.
static BOOL OnCommandLine(const WCHAR *line, const char *word)
{
	BOOL quoted = 0, start = 1;
	for (; *line; ++line)
	{
		DWORD n = 0;
		while (start && !quoted && word[n] && line[n] == (WCHAR)word[n])
			++n;
		if (!word[n] && (!line[n] || line[n] == ' ' || line[n] == '\t'))
			return 1;
		if (*line == '"')
			quoted = !quoted;
		start = *line == ' ' || *line == '\t';
	}
	return 0;
}

// -- the enhanced build's redirect table (tools/runtime_link.py)
struct Redirect
{
	unsigned long long rva;     // the exe function
	unsigned long long target;  // its replacement in recon.dll
	BYTE prologue[16];          // the exe function's first bytes when the build was made
};

struct Redirects
{
	unsigned long long count;
	struct Redirect entries[1];
};

struct RedirectIdentity
{
	DWORD timestamp;
	DWORD imageSize;
};

static BYTE *s_exe;
static const struct Redirects *s_table, *s_vulkanTable;
static HMODULE s_enhanced;
static volatile long s_installed;

// Every replaced function's first bytes and its replacement's address.
static BOOL CheckEntries(const struct Redirects *table, const BYTE *dll, DWORD dllSize)
{
	for (unsigned long long i = 0; i < table->count; ++i)
	{
		const struct Redirect *r = &table->entries[i];
		if (r->rva > EXE_IMAGE_SIZE - sizeof(r->prologue) || r->target - (ULONG_PTR)dll >= dllSize)
			return Fail("T7 loader: invalid redirect address.\r\n");
		for (int b = 0; b < 16; ++b)
			if (s_exe[r->rva + b] != r->prologue[b])
				return Fail("T7 loader: recon.dll does not match this executable.\r\n");
	}
	return 1;
}

// Checks the table against the running exe: its identity, its length within the DLL, and every replaced function's
// first bytes and target. Nothing is written.
static BOOL CheckRedirects(HMODULE enhanced)
{
	const struct Redirects *table = (const struct Redirects *)GetProcAddress(enhanced, "t7_redirects");
	const struct RedirectIdentity *identity =
		(const struct RedirectIdentity *)GetProcAddress(enhanced, "t7_redirects_identity");
	if (!table || !identity)
		return Fail("T7 loader: recon.dll has no compatible redirect table.\r\n");
	const BYTE *dll = (const BYTE *)enhanced;
	const BYTE *dllNt = dll + *(const DWORD *)(dll + 0x3C);
	DWORD dllSize = *(const DWORD *)(dllNt + 0x18 + 0x38);
	ULONG_PTR tableOffset = (ULONG_PTR)table - (ULONG_PTR)dll;
	ULONG_PTR identityOffset = (ULONG_PTR)identity - (ULONG_PTR)dll;
	if (dllSize < sizeof(*identity) || identityOffset > dllSize - sizeof(*identity) ||
	    tableOffset > identityOffset || identityOffset - tableOffset < sizeof(table->count))
		return Fail("T7 loader: invalid redirect table.\r\n");
	ULONG_PTR entriesSize = identityOffset - tableOffset - sizeof(table->count);
	if (entriesSize % sizeof(struct Redirect) || table->count != entriesSize / sizeof(struct Redirect))
		return Fail("T7 loader: invalid redirect table.\r\n");
	if (identity->timestamp != EXE_TIMESTAMP || identity->imageSize != EXE_IMAGE_SIZE)
		return Fail("T7 loader: recon.dll does not match this executable.\r\n");
	if (!CheckEntries(table, dll, dllSize))
		return 0;
	const struct Redirects *vulkan = (const struct Redirects *)GetProcAddress(enhanced, "t7_vulkan_redirects");
	ULONG_PTR offset = (ULONG_PTR)vulkan - (ULONG_PTR)dll;
	if (!vulkan || offset > dllSize - sizeof(vulkan->count) || !vulkan->count ||
	    vulkan->count > (dllSize - offset - sizeof(vulkan->count)) / sizeof(struct Redirect))
		return Fail("T7 loader: recon.dll has no usable Vulkan redirect table.\r\n");
	if (!CheckEntries(vulkan, dll, dllSize))
		return 0;
	s_vulkanTable = vulkan;
	s_enhanced = enhanced;
	s_table = table;
	return 1;
}

static BOOL Replaced(const struct Redirects *table, unsigned long long rva)
{
	for (unsigned long long i = 0; table && i < table->count; ++i)
		if (table->entries[i].rva == rva)
			return 1;
	return 0;
}

// Writes a table's jumps, except for functions that `before`, already written, replaces.
static BOOL WriteRedirects(const struct Redirects *table, const struct Redirects *before)
{
	unsigned long long count = 0;
	for (unsigned long long i = 0; i < table->count; ++i)
	{
		const struct Redirect *r = &table->entries[i];
		if (Replaced(before, r->rva))
			continue;
		BYTE *code = s_exe + r->rva;
		for (int b = 0; b < 16; ++b)
			if (code[b] != r->prologue[b])
				return Fail("T7 loader: an exe function changed before its redirect was written.\r\n");
		DWORD old;
		if (!VirtualProtect(code, 14, PAGE_EXECUTE_READWRITE, &old))
			return Fail("T7 loader: could not make a redirect writable.\r\n");
		BYTE jump[14] = {0xFF, 0x25, 0, 0, 0, 0};  // jmp qword ptr [rip + 0]
		for (int b = 0; b < 8; ++b)
			jump[6 + b] = (BYTE)(r->target >> (8 * b));
		for (int b = 0; b < 14; ++b)
			code[b] = jump[b];
		if (!VirtualProtect(code, 14, old, &old))
			return Fail("T7 loader: could not restore executable page protection.\r\n");
		if (!FlushInstructionCache(GetCurrentProcess(), code, 14))
			return Fail("T7 loader: could not flush the instruction cache.\r\n");
		++count;
	}
	LogHex(count);
	return 1;
}

// Direct3D or Vulkan: +direct3d or +vulkan on the command line, or the "Vulkan" setting in config.ini. recon.dll starts
// Vulkan to find out whether it can (enhanced/gfx_vk/renderer_choice.cpp); when it can't, the game runs on Direct3D.
static BOOL UseVulkan(void)
{
	static const char *const results[] = {
		"Direct3D\r\n", "Vulkan\r\n", "Direct3D, because Vulkan could not be started: ",
		"Direct3D this time, because the last start on Vulkan ended before the game was up\r\n"};
	const WCHAR *line = GetCommandLineW();
	int choice = 0;
	const char *why = 0;
	if (!OnCommandLine(line, "+direct3d"))
	{
		int (*choose)(int, const char **) = (int (*)(int, const char **))GetProcAddress(s_enhanced, "T7EnhancedChooseRenderer");
		if (choose)
			choice = choose(OnCommandLine(line, "+vulkan"), &why);
	}
	Log("renderer: ");
	Log(results[choice & 3]);
	if (choice == 2)
	{
		Log(why);
		Log("\r\n");
	}
	return choice == 1;
}

// Sizes and positions in each monitor's own pixels (P0104). The game only calls SetProcessDPIAware, with which Windows scales the
// window, and what it says of a monitor, on every monitor whose scaling differs from the main one's: a blurred picture of
// the wrong size. Before Windows 10 1703 there is no such function, and the game's own call counts.
static void SeeMonitorsAsTheyAre(void)
{
	HMODULE user32 = GetModuleHandleW(L"user32.dll");
	BOOL (*set)(HANDLE) = user32 ? (BOOL (*)(HANDLE))GetProcAddress(user32, "SetProcessDpiAwarenessContext") : 0;
	if (set)
		set((HANDLE)(ULONG_PTR)-4);  // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
}

// Called once by the offline GDK runtime (xgameruntime.dll InitializeApiImpl), from the exe's WinMain. Returns 0 on
// success; any failure ends the process.
__declspec(dllexport) int T7LoaderInstallRedirects(void)
{
	if (!s_table)
		return 0;  // not the supported exe: forwarding only
	if (__sync_lock_test_and_set(&s_installed, 1))
		return 0;
	SeeMonitorsAsTheyAre();
	const struct Redirects *vulkan = UseVulkan() ? s_vulkanTable : 0;
	if (vulkan)
	{
		Log("Vulkan redirects written: ");
		if (!WriteRedirects(vulkan, 0))
			return 0;
		Log("\r\n");
	}
	Log("redirects written: ");
	if (!WriteRedirects(s_table, vulkan))
		return 0;
	Log("\r\nenhanced build active\r\n");
	return 0;
}

static HMODULE LoadBeside(WCHAR *path, DWORD dir, const char *name)
{
	Append(path, dir, name);
	return LoadLibraryW(path);
}

static BOOL Install(HMODULE self)
{
	BYTE *exe = (BYTE *)GetModuleHandleW(0);
	const BYTE *nt = exe + *(const DWORD *)(exe + 0x3C);
	DWORD timestamp = *(const DWORD *)(nt + 8);
	DWORD imageSize = *(const DWORD *)(nt + 0x18 + 0x38);
	if (timestamp != EXE_TIMESTAMP || imageSize != EXE_IMAGE_SIZE)
	{
		WCHAR exePath[MAX_PATH];
		DWORD end = GetModuleFileNameW(0, exePath, MAX_PATH);
		if (!end || end >= MAX_PATH)
			return Fail("T7 loader: could not identify the executable.\r\n");
		DWORD start = end;
		while (start && exePath[start - 1] != '\\')
			--start;
		if (!SameName(exePath + start, "blackops3.exe"))
			return 1;
		return Fail("T7 loader: unsupported BlackOps3.exe version.\r\n");
	}
	s_exe = exe;

	WCHAR path[MAX_PATH + 32];
	DWORD n = GetModuleFileNameW(self, path, MAX_PATH);
	if (!n || n >= MAX_PATH)
		return Fail("T7 loader: could not find the game folder.\r\n");
	while (n && path[n - 1] != '\\')
		--n;
	Append(path, n, "t7_enhanced.log");
	s_log = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
	Log("t7_enhanced: BlackOps3.exe (Store)\r\n");

	// The offline GDK runtime first: the exe asks for xgameruntime.dll by name, and the loaded one is what it gets.
	HMODULE gdk = LoadBeside(path, n, "xgameruntime.dll");
	if (!gdk)
		return Fail("T7 loader: could not load xgameruntime.dll from the game folder.\r\n");
	if (GetModuleHandleW(L"xgameruntime.dll") != gdk)
		return Fail("T7 loader: another xgameruntime.dll is already loaded.\r\n");
	if (!GetProcAddress(gdk, "T7OfflineGameRuntime"))
		return Fail("T7 loader: xgameruntime.dll in the game folder is not the offline runtime.\r\n");
	Log("offline GDK runtime: ");
	LogHex((ULONG_PTR)gdk);
	Log("\r\n");

	HMODULE enhanced = LoadBeside(path, n, "recon.dll");
	if (!enhanced)
		return Fail("T7 loader: could not load recon.dll from the game folder.\r\n");
	if (!CheckRedirects(enhanced))
		return 0;
	Log("recon.dll: ");
	LogHex((ULONG_PTR)enhanced);
	Log(", redirects checked: ");
	LogHex(s_table->count);
	Log("\r\n");
	return 1;
}

BOOL WINAPI ProxyMain(HMODULE self, DWORD reason, void *reserved)
{
	(void)reserved;
	if (reason == DLL_PROCESS_ATTACH)
	{
		DisableThreadLibraryCalls(self);
		LoadSystemXInput();
		return Install(self);
	}
	return 1;
}
