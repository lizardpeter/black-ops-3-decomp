// P0059: the local player is a profile kept in the game folder, players\profile.json, so the game always has a signed-in
// player with a lasting id and a name, the way an Xbox user would be, without one (B0103).
//
// The Store build takes the player's name from the signed-in user's gamertag (XUserGetGamertag) and nowhere else: it
// registers no `name` dvar. So the name belongs to the user the local runtime signs in (gdk_local_user.cpp), and that
// user is this profile. Everything that shows a name (the menus' player card, lobbies, the scoreboard, what peers are
// told) gets it through the game's own gamertag calls.
//
// The file is the one tools/enhanced/profile.py writes: {"format":1,"id":"<16 hex digits>","name":"<name>"}. With no
// file, the first start makes one: a random non-zero id and the name "Unknown Soldier", written whole (a temporary file
// moved over the name). To rename the player, edit "name" (1 to 31 letters, digits, spaces, _ or -, not starting or
// ending with a space) while the game is closed. A file that can't be read as a profile is never rewritten: with a
// good id and a bad name the player keeps the id and is "Unknown Soldier" for that run; with a bad id there is no
// player, as with no profile before. `+direct_player <id> <name>` on the command line (the diagnostic launcher's)
// still takes precedence over the file and leaves it alone.
#include "profile.h"

#ifdef _WIN32
#define T7_IMPORT extern "C" __declspec(dllimport)
#else
#define T7_IMPORT extern "C"
#endif

using Handle = void *;
T7_IMPORT unsigned int GetModuleFileNameW(void *module, wchar_t *path, unsigned int size);
T7_IMPORT Handle CreateFileW(const wchar_t *path, unsigned int access, unsigned int share, void *security,
                             unsigned int disposition, unsigned int flags, Handle templateFile);
T7_IMPORT int ReadFile(Handle file, void *buffer, unsigned int size, unsigned int *read, void *overlapped);
T7_IMPORT int WriteFile(Handle file, const void *buffer, unsigned int size, unsigned int *written, void *overlapped);
T7_IMPORT int CloseHandle(Handle handle);
T7_IMPORT int CreateDirectoryW(const wchar_t *path, void *security);
T7_IMPORT int MoveFileExW(const wchar_t *from, const wchar_t *to, unsigned int flags);
T7_IMPORT int DeleteFileW(const wchar_t *path);
T7_IMPORT unsigned int GetLastError();
T7_IMPORT void OutputDebugStringA(const char *text);
T7_IMPORT long BCryptGenRandom(void *algorithm, unsigned char *buffer, unsigned int size, unsigned int flags);

namespace
{
constexpr unsigned int kGenericRead = 0x80000000u, kGenericWrite = 0x40000000u;
constexpr unsigned int kShareRead = 1, kOpenExisting = 3, kCreateAlways = 2;
constexpr unsigned int kErrorFileNotFound = 2, kErrorPathNotFound = 3;
constexpr unsigned int kMoveReplace = 1, kMoveWriteThrough = 8;
constexpr unsigned int kMaxFile = 512;  // a profile is under 100 bytes
constexpr unsigned int kPathChars = 1024;
const char kDefaultName[] = "Unknown Soldier";

Handle InvalidHandle() { return (Handle)(long long)-1; }

// <game folder>\players\<file>, from the exe's own path.
bool PlayersPath(const wchar_t *file, wchar_t *out, unsigned int capacity, unsigned int *folderEnd)
{
	unsigned int n = GetModuleFileNameW(nullptr, out, capacity);
	if (!n || n >= capacity)
		return false;
	while (n && out[n - 1] != L'\\' && out[n - 1] != L'/')
		--n;
	if (!n)
		return false;
	const wchar_t players[] = L"players";
	for (unsigned int i = 0; players[i]; ++i)
	{
		if (n + 1 >= capacity)
			return false;
		out[n++] = players[i];
	}
	*folderEnd = n;
	if (n + 1 >= capacity)
		return false;
	out[n++] = L'\\';
	for (unsigned int i = 0; file[i]; ++i)
	{
		if (n + 1 >= capacity)
			return false;
		out[n++] = file[i];
	}
	out[n] = 0;
	return true;
}

bool IsHex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

struct Parser
{
	const char *p, *end;
	void Space()
	{
		while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n'))
			++p;
	}
	bool Take(char c)
	{
		Space();
		if (p >= end || *p != c)
			return false;
		++p;
		return true;
	}
	// A string without escapes (a profile's strings never need any), copied into out.
	bool String(char *out, unsigned int capacity)
	{
		if (!Take('"'))
			return false;
		unsigned int n = 0;
		while (p < end && *p != '"')
		{
			if (*p == '\\' || (unsigned char)*p < 0x20 || n + 1 >= capacity)
				return false;
			out[n++] = *p++;
		}
		if (p >= end)
			return false;
		++p;
		out[n] = 0;
		return true;
	}
};
}  // namespace

// Reads a profile's text. Returns 2 (id and name read), 1 (the id read, the name not: out name left empty) or 0.
extern "C" int T7DirectProfileParse(const char *text, unsigned int size, char *id, char *name)
{
	id[0] = name[0] = 0;
	Parser r{text, text + size};
	if (!r.Take('{'))
		return 0;
	bool haveFormat = false, haveId = false, haveName = false, nameOk = false;
	for (int field = 0; field < 3; ++field)
	{
		if (field && !r.Take(','))
			return 0;
		char key[8];
		if (!r.String(key, sizeof(key)) || !r.Take(':'))
			return 0;
		if (key[0] == 'f' && !haveFormat && key[1] == 'o' && key[2] == 'r' && key[3] == 'm' && key[4] == 'a' &&
		    key[5] == 't' && !key[6])
		{
			r.Space();
			if (r.p >= r.end || *r.p != '1')
				return 0;
			++r.p;
			if (r.p < r.end && *r.p >= '0' && *r.p <= '9')
				return 0;
			haveFormat = true;
		}
		else if (key[0] == 'i' && key[1] == 'd' && !key[2] && !haveId)
		{
			char value[17];
			if (!r.String(value, sizeof(value)))
				return 0;
			for (int i = 0; i < 16; ++i)
				if (!IsHex(value[i]))
					return 0;
			for (int i = 0; i <= 16; ++i)
				id[i] = value[i];
			haveId = true;
		}
		else if (key[0] == 'n' && key[1] == 'a' && key[2] == 'm' && key[3] == 'e' && !key[4] && !haveName)
		{
			char value[64];
			Parser save = r;
			unsigned int length = 0;
			if (r.String(value, sizeof(value)))
				while (value[length])
					++length;
			if (length && length < 32)
			{
				for (unsigned int i = 0; i <= length; ++i)
					name[i] = value[i];
				nameOk = true;
			}
			else if (length)
				name[0] = 0;  // read, but longer than a name can be
			else
			{
				// skip a name too long or with characters a name can't have, so the id can still be used
				r = save;
				if (!r.Take('"'))
					return 0;
				while (r.p < r.end && *r.p != '"')
				{
					if (*r.p == '\\' && r.p + 1 < r.end)
						++r.p;
					++r.p;
				}
				if (r.p >= r.end)
					return 0;
				++r.p;
				name[0] = 0;
			}
			haveName = true;
		}
		else
			return 0;
	}
	if (!r.Take('}'))
		return 0;
	r.Space();
	if (r.p != r.end || !haveFormat || !haveId || !haveName)
		return 0;
	return nameOk ? 2 : 1;
}

// A profile's text for an id (16 lower-case hex digits) and name; returns its length, or 0 if it doesn't fit.
extern "C" unsigned int T7DirectProfileFormat(const char *id, const char *name, char *out, unsigned int capacity)
{
	const char *parts[] = {"{\"format\":1,\"id\":\"", id, "\",\"name\":\"", name, "\"}\n"};
	unsigned int n = 0;
	for (const char *part : parts)
		for (; *part; ++part)
		{
			if (n + 1 >= capacity)
				return 0;
			out[n++] = *part;
		}
	out[n] = 0;
	return n;
}

namespace
{
bool WriteProfile(const char *id, const char *name)
{
	wchar_t path[kPathChars], temporary[kPathChars];
	unsigned int folderEnd = 0;
	if (!PlayersPath(L"profile.json", path, kPathChars, &folderEnd) ||
	    !PlayersPath(L"profile.json.tmp", temporary, kPathChars, &folderEnd))
		return false;
	wchar_t folder[kPathChars];
	for (unsigned int i = 0; i < folderEnd; ++i)
		folder[i] = path[i];
	folder[folderEnd] = 0;
	CreateDirectoryW(folder, nullptr);  // fails when it exists, which is fine: the open below says if it's usable
	char text[128];
	const unsigned int size = T7DirectProfileFormat(id, name, text, sizeof(text));
	if (!size)
		return false;
	Handle file = CreateFileW(temporary, kGenericWrite, 0, nullptr, kCreateAlways, 0, nullptr);
	if (file == InvalidHandle())
		return false;
	unsigned int written = 0;
	const bool ok = WriteFile(file, text, size, &written, nullptr) && written == size;
	CloseHandle(file);
	if (!ok || !MoveFileExW(temporary, path, kMoveReplace | kMoveWriteThrough))
	{
		DeleteFileW(temporary);
		return false;
	}
	return true;
}

int CreateProfile()
{
	unsigned char bytes[8] = {};
	unsigned long long value = 0;
	for (int attempt = 0; attempt < 4 && !value; ++attempt)
	{
		if (BCryptGenRandom(nullptr, bytes, sizeof(bytes), 2 /* BCRYPT_USE_SYSTEM_PREFERRED_RNG */) < 0)
			return 0;
		value = 0;
		for (unsigned char b : bytes)
			value = value << 8 | b;
	}
	if (!value)
		return 0;
	char id[17];
	const char digits[] = "0123456789abcdef";
	for (int i = 0; i < 16; ++i)
		id[i] = digits[(value >> (60 - 4 * i)) & 15];
	id[16] = 0;
	if (!T7DirectPlayerConfigure(id, kDefaultName))
		return 0;
	OutputDebugStringA(WriteProfile(id, kDefaultName) ? "T7D:LOCAL_PROFILE_CREATED"
	                                                  : "T7D:LOCAL_PROFILE_NOT_SAVED");
	return 1;
}
}  // namespace

// The game folder's profile: read, or made on the first start. Returns whether there is a player.
extern "C" int T7DirectLoadFolderProfile()
{
	wchar_t path[kPathChars];
	unsigned int folderEnd = 0;
	if (!PlayersPath(L"profile.json", path, kPathChars, &folderEnd))
		return 0;
	Handle file = CreateFileW(path, kGenericRead, kShareRead, nullptr, kOpenExisting, 0, nullptr);
	if (file == InvalidHandle())
	{
		const unsigned int error = GetLastError();
		if (error == kErrorFileNotFound || error == kErrorPathNotFound)
			return CreateProfile();
		OutputDebugStringA("T7D:LOCAL_PROFILE_UNREADABLE");
		return 0;
	}
	char text[kMaxFile + 1];
	unsigned int size = 0;
	const bool read = ReadFile(file, text, sizeof(text), &size, nullptr);
	CloseHandle(file);
	char id[17], name[32];
	const int parsed = read && size <= kMaxFile ? T7DirectProfileParse(text, size, id, name) : 0;
	if (parsed == 2 && T7DirectPlayerConfigure(id, name))
	{
		OutputDebugStringA("T7D:LOCAL_PROFILE_LOADED");
		return 1;
	}
	if (parsed && T7DirectPlayerConfigure(id, kDefaultName))
	{
		OutputDebugStringA("T7D:LOCAL_PROFILE_NAME_INVALID");
		return 1;
	}
	OutputDebugStringA("T7D:LOCAL_PROFILE_INVALID");
	return 0;
}
