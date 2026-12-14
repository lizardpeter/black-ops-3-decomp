// live/storage/live_storage_pub.cpp, enhanced.
#include <windows.h>

#include "live/storage/live_storage_pub.h"
#include "qcommon/qcommon.h"

// 141FBA790  live/storage/live_storage_pub.cpp
// P0055: a publisher file is accepted when the local Demonware service in the package's winhttp.dll made exactly
// this content in this process (T7LocalPublisherFileOwned, enhanced/offline/demonware_lobby.cpp): the playlists it
// generates when publisher\ has none. Its first line carries a random token, not Activision's signature, which a
// local service cannot make. Anything else, or no local service, fails as the original fails a bad signature. The
// original's own RSA check isn't kept: in the enhanced package every publisher file comes from that service, so a
// file signed by Activision (in publisher\) is refused too; docs/demonware.md.
char *LiveStorage_VerifyPublisherFile(int fileType, char *file, int size)
{
	using Owned = int (*)(const char *, unsigned int);
	HMODULE winhttp = GetModuleHandleA("winhttp.dll");
	Owned owned = winhttp ? (Owned)GetProcAddress(winhttp, "T7LocalPublisherFileOwned") : nullptr;
	if (owned && file && size > 0 && owned(file, (unsigned int)size))
	{
		for (int i = 0; i < size; ++i)
			if (file[i] == '\n')
				return file + i + 1;
	}
	Com_Error_("", 0, ERR_SERVERDISCONNECT, "Failed to verify file type %i", fileType);
	return nullptr;
}
