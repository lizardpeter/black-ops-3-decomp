// The enhanced build's GDK save folder (P0022): the game's own folder, not the Xbox account's.
//
// The Store exe asks the GDK for its save folder at startup (141EEB900: XGameSaveFilesGetFolderWithUiAsync for the
// signed-in Xbox user; the completion, 141EEBB50, copies the folder to gdk_saveFolder and sets gdk_saveFolderReady).
// The offline GDK runtime in the game folder has no Xbox user or cloud saves, so that request fails and the
// filesystem's startup (1423862B0) stops: "GDK save directory not initialized!". The enhanced build sets the folder
// itself, before WinMain's game initialization: <game folder>\save, created if missing. Everything the game writes
// stays in its own folder, as in black-ops-2-decomp (GdkSavePath).
#include <windows.h>

#include "win32/win_gdk.h"

#define T7E extern "C" __declspec(dllexport)

// Called once by the offline GDK runtime's InitializeApiImpl (enhanced/offline/xgameruntime_stub.cpp), from the
// exe's GDK initialization in WinMain. Returns 0, or the Win32 error that stopped it (the folder is then unset and
// the game stops with its own message).
T7E unsigned int T7EnhancedPrepareSaveFolder()
{
	static const wchar_t folder[] = L"save";
	const DWORD capacity = 260;
	wchar_t path[260];
	DWORD length = GetModuleFileNameW(0, path, capacity);
	if (!length || length >= capacity)
		return length ? 122 : GetLastError();  // ERROR_INSUFFICIENT_BUFFER
	while (length && path[length - 1] != L'\\' && path[length - 1] != L'/')
		--length;
	if (!length || length + sizeof(folder) / sizeof(*folder) > capacity)
		return 122;
	for (unsigned i = 0; i < sizeof(folder) / sizeof(*folder); ++i)
		path[length + i] = folder[i];
	if (!CreateDirectoryW(path, 0))
	{
		const DWORD error = GetLastError();
		const DWORD attributes = GetFileAttributesW(path);
		if (error != 183 || attributes == 0xFFFFFFFFu || !(attributes & 0x10))  // ERROR_ALREADY_EXISTS, a directory
			return error != 183 ? error : 267;  // ERROR_DIRECTORY
	}
	if (!WideCharToMultiByte(65001, 0, path, -1, gdk_saveFolder, sizeof(gdk_saveFolder), 0, 0))
	{
		gdk_saveFolder[0] = 0;
		return GetLastError();
	}
	gdk_saveFolderReady = true;
	return 0;
}
