// The local Demonware lobby (LSG), in process: the other half of the local Demonware service in the package's
// winhttp.dll (docs/demonware.md). There are no sockets: the enhanced bdPlatformStreamSocket (P0005) hands the lobby
// connection's bytes to T7LocalLobby* below, and reads the service's replies back, as a non-blocking TCP socket.
//
// Protocol 210, as MW3's local Demonware (lizardpeter/modern-warfare-3-decomp, enhanced/DW/local_demonware.cpp and
// lobby210.cpp; same library generation):
// - the client's 28-byte hello (200, 200, 210, 210, frame limit, nonce); the service's challenge (AB 81: protocol,
//   connection id, nonce); the client's auth frame (AB 82: a bit-packed body with the title, IV seed and the server
//   ticket, then an 8-byte proof). The ticket must be the one this process's auth reply issued, and the proof must
//   be the HMAC chain over the transcript with its session key ("CLIENTCHAL"); then both sides derive the record keys
//   ("BDDATA") and the service answers AB 83.
// - records: size, AB 85, counter, IV, AES-128-CBC of (size, type, message), 8 bytes of HMAC-SHA1; a zero size is a
//   keepalive, echoed. The service first sends the connection id (type 4), then answers each task (type 0x86) in
//   order with a task reply (type 1): transaction id, status and, on success, the task's results.
// Tasks are answered as they're identified; the rest get BD_SERVICE_NOT_AVAILABLE (108), as an unavailable Demonware
// service does, and are logged with their service and task numbers.
#include "demonware_local.h"

#define T7_EXPORT extern "C" __declspec(dllexport)
using namespace LocalDemonware;

typedef void *Handle;
extern "C" __declspec(dllimport) long BCryptOpenAlgorithmProvider(Handle *, const wchar_t *, const wchar_t *, u32);
extern "C" __declspec(dllimport) long BCryptCloseAlgorithmProvider(Handle, u32);
extern "C" __declspec(dllimport) long BCryptCreateHash(Handle, Handle *, u8 *, u32, u8 *, u32, u32);
extern "C" __declspec(dllimport) long BCryptHashData(Handle, const u8 *, u32, u32);
extern "C" __declspec(dllimport) long BCryptFinishHash(Handle, u8 *, u32, u32);
extern "C" __declspec(dllimport) long BCryptDestroyHash(Handle);
extern "C" __declspec(dllimport) long BCryptGenerateSymmetricKey(Handle, Handle *, u8 *, u32, u8 *, u32, u32);
extern "C" __declspec(dllimport) long BCryptSetProperty(Handle, const wchar_t *, u8 *, u32, u32);
extern "C" __declspec(dllimport) long BCryptEncrypt(Handle, const u8 *, u32, void *, u8 *, u32, u8 *, u32, u32 *, u32);
extern "C" __declspec(dllimport) long BCryptDecrypt(Handle, const u8 *, u32, void *, u8 *, u32, u8 *, u32, u32 *, u32);
extern "C" __declspec(dllimport) long BCryptDestroyKey(Handle);
extern "C" __declspec(dllimport) Handle CreateFileA(const char *, u32, u32, void *, u32, u32, Handle);
extern "C" __declspec(dllimport) int ReadFile(Handle, void *, u32, u32 *, void *);
extern "C" __declspec(dllimport) int WriteFile(Handle, const void *, u32, u32 *, void *);
extern "C" __declspec(dllimport) u32 GetFileSize(Handle, u32 *);
extern "C" __declspec(dllimport) int CloseHandle(Handle);
extern "C" __declspec(dllimport) u32 GetModuleFileNameA(Handle, char *, u32);
extern "C" __declspec(dllimport) int CreateDirectoryA(const char *, void *);
extern "C" __declspec(dllimport) int MoveFileExA(const char *, const char *, u32);
extern "C" __declspec(dllimport) int DeleteFileA(const char *);
extern "C" __declspec(dllimport) u32 GetLastError();

// ---- crypto (CNG, as the game's own Demonware) ----
namespace
{
bool Hash(bool hmac, const u8 *key, u32 keySize, const u8 *data, u32 size, u8 out[20])
{
	Handle alg = nullptr, hash = nullptr;
	if (BCryptOpenAlgorithmProvider(&alg, L"SHA1", nullptr, hmac ? 8 : 0) < 0) // BCRYPT_ALG_HANDLE_HMAC_FLAG
		return false;
	bool ok = BCryptCreateHash(alg, &hash, nullptr, 0, const_cast<u8 *>(key), keySize, 0) >= 0 &&
	          (!size || BCryptHashData(hash, data, size, 0) >= 0) && BCryptFinishHash(hash, out, 20, 0) >= 0;
	if (hash) BCryptDestroyHash(hash);
	BCryptCloseAlgorithmProvider(alg, 0);
	return ok;
}
} // namespace

bool LocalDemonware::Crypto::Sha1(const u8 *data, u32 size, u8 out[20]) { return Hash(false, nullptr, 0, data, size, out); }
bool LocalDemonware::Crypto::HmacSha1(const u8 *key, u32 keySize, const u8 *data, u32 size, u8 out[20])
{
	return Hash(true, key, keySize, data, size, out);
}
// Whole blocks, no padding: the records pad themselves.
bool LocalDemonware::Crypto::Aes128Cbc(bool encrypt, const u8 key[16], const u8 iv[16], const u8 *in, u32 size, u8 *out)
{
	if (size % 16) return false;
	Handle alg = nullptr, k = nullptr;
	if (BCryptOpenAlgorithmProvider(&alg, L"AES", nullptr, 0) < 0) return false;
	wchar_t mode[] = L"ChainingModeCBC";
	bool ok = BCryptSetProperty(alg, L"ChainingMode", (u8 *)mode, sizeof(mode), 0) >= 0 &&
	          BCryptGenerateSymmetricKey(alg, &k, nullptr, 0, const_cast<u8 *>(key), 16, 0) >= 0;
	u8 chain[16];
	Copy(chain, iv, 16);
	u32 done = 0;
	if (ok)
		ok = (encrypt ? BCryptEncrypt(k, in, size, nullptr, chain, 16, out, size, &done, 0)
		              : BCryptDecrypt(k, in, size, nullptr, chain, 16, out, size, &done, 0)) >= 0 && done == size;
	if (k) BCryptDestroyKey(k);
	BCryptCloseAlgorithmProvider(alg, 0);
	return ok;
}

namespace
{
using namespace LocalDemonware::Crypto;
constexpr u32 protocol = 210, helloSize = 28, challengeSize = 26, ticketSize = 0x80;
constexpr u32 authBody = (83 + ticketSize * 8 + 7) / 8; // 139
constexpr u32 authSize = 4 + 2 + authBody + 8;          // 153
constexpr u32 bufferSize = 0x24000, frameMax = 0x1FFFE; // BO3's lobby asks for frames up to 0x1FFFE bytes
constexpr u32 serviceNotAvailable = 108, noFile = 1000; // BD_SERVICE_NOT_AVAILABLE, BD_NO_FILE
constexpr u32 handleBase = 0x7D100000; // stream handles the lobby hands out; never a Winsock socket

u32 Get32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
void Put32(u8 *p, u32 v) { for (u32 i = 0; i < 4; ++i) p[i] = (u8)(v >> 8 * i); }
void Put64(u8 *p, u64 v) { for (u32 i = 0; i < 8; ++i) p[i] = (u8)(v >> 8 * i); }

// HMAC-SHA1 counter-mode expansion of the handshake secret ("CLIENTCHAL" for the proof, "BDDATA" for the keys).
bool Expand(const u8 secret[20], const char *label, u32 labelSize, u8 *out, u32 length)
{
	u8 block[20], message[20 + 11];
	u32 previous = 0;
	for (u32 counter = 1; length; ++counter) {
		for (u32 i = 0; i < labelSize; ++i) message[previous + i] = (u8)label[i];
		message[previous + labelSize] = (u8)counter;
		if (!HmacSha1(secret, 20, message, previous + labelSize + 1, block)) return false;
		u32 taken = length < 20 ? length : 20;
		Copy(out, block, taken);
		out += taken;
		length -= taken;
		Copy(message, block, 20);
		previous = 20;
	}
	return true;
}

enum State : u32 { Free, Opened, Hello, Auth, Records, Closed };
struct Connection {
	State state;
	u32 handle;
	u8 hello[helloSize], challenge[challengeSize];
	u64 id, transaction;
	u32 frameLimit, receiveCounter, sendCounter;
	u8 receiveMac[20], sendMac[20], receiveKey[16], sendKey[16];
	u8 in[bufferSize];
	u32 inSize;
	u8 out[bufferSize];
	u32 outStart, outEnd;
	u8 scratch[bufferSize], plain[bufferSize];
	u8 message[frameMax], reply[frameMax]; // the message being handled and its reply (large: kept off the stack)
};
Connection connections[2];
u32 nextHandle;
u64 nextConnectionId = 0x5437000000000001ull;

u32 gate;
void Lock() { while (__atomic_exchange_n(&gate, 1u, __ATOMIC_ACQUIRE)) {} }
void Unlock() { __atomic_store_n(&gate, 0u, __ATOMIC_RELEASE); }

Connection *Find(int handle)
{
	for (auto &c : connections) if (c.state != Free && (int)c.handle == handle) return &c;
	return nullptr;
}

bool Emit(Connection &c, const u8 *data, u32 size)
{
	if (c.outStart == c.outEnd) c.outStart = c.outEnd = 0;
	if (c.outEnd + size > bufferSize) return false;
	Copy(c.out + c.outEnd, data, size);
	c.outEnd += size;
	return true;
}

bool WriteRecord(Connection &c, u8 type, const u8 *payload, u32 size)
{
	u32 plainSize = (size + 5 + 15) / 16 * 16, wire = 2 + 4 + 16 + plainSize + 8;
	if (wire > c.frameLimit || wire + 4 > bufferSize) return false;
	u8 *plain = c.plain, *frame = c.scratch;
	for (u32 i = 0; i < plainSize; ++i) plain[i] = 0;
	Put32(plain, size);
	plain[4] = type;
	Copy(plain + 5, payload, size);
	Put32(frame, wire);
	frame[4] = 0xAB;
	frame[5] = 0x85;
	Put32(frame + 6, c.sendCounter);
	u8 mac[20];
	bool ok = Random(frame + 10, 16) && Aes128Cbc(true, c.sendKey, frame + 10, plain, plainSize, frame + 26) &&
	          HmacSha1(c.sendMac, 20, frame, wire + 4 - 8, mac);
	if (!ok) return false;
	Copy(frame + wire + 4 - 8, mac, 8);
	++c.sendCounter;
	return Emit(c, frame, wire + 4);
}

void Results(u8 *&p, u32 count)
{
	p[0] = 8; Put32(p + 1, count);
	p[5] = 8; Put32(p + 6, count);
	p += count ? 10 : 5;
}

// ---- storage: publisher files and the player's own files, in the game's folder ----
// Publisher files come from publisher\<name> next to BlackOps3.exe, when there is one (names of letters, digits,
// '_', '-' and '.' only); the player's files from players\demonware\<sha1 of the name, hex>, written by uploadFile.
constexpr u32 maxFile = 0x1E000;
Handle invalidHandle() { return (Handle)~0ull; }

// The typed task arguments: strings (16, NUL-terminated), u32 (8), u64 (10), bool/u8 (1/3), float (13) and blobs
// (19, then a typed u32 size, then the bytes). Collects the non-empty strings in order and the first blob.
struct Arguments {
	const char *strings[4];
	u32 stringCount;
	const u8 *blob;
	u32 blobSize;
	bool ok;
};
Arguments Parse(const u8 *p, u32 size)
{
	Arguments a{};
	a.ok = true;
	u32 i = 0;
	while (i < size && a.ok) {
		u8 type = p[i++];
		if (type == 16) {
			u32 n = 0;
			while (i + n < size && p[i + n]) ++n;
			if (i + n >= size) { a.ok = false; break; }
			if (n && a.stringCount < 4) a.strings[a.stringCount++] = (const char *)p + i;
			i += n + 1;
		} else if (type == 8 || type == 13) i += 4;
		else if (type == 10) i += 8;
		else if (type == 1 || type == 3) i += 1;
		else if (type == 19 && i + 5 <= size && p[i] == 8) {
			u32 n = Get32(p + i + 1);
			if (n > size - i - 5) { a.ok = false; break; }
			if (!a.blob) a.blob = p + i + 5, a.blobSize = n;
			i += 5 + n;
		} else if (type == 0) i = size; // trailing padding
		else a.ok = false;
	}
	return a;
}

bool PublisherName(const char *name)
{
	u32 n = 0;
	for (; name[n]; ++n) {
		char c = name[n];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
			return false;
	}
	return n && n < 128 && name[0] != '.' && name[n - 1] != '.';
}

// <game folder>\<relative>, or 0.
u32 GamePath(char *path, u32 capacity, const char *relative)
{
	u32 n = GetModuleFileNameA(nullptr, path, capacity);
	if (!n || n >= capacity) return 0;
	while (n && path[n - 1] != '\\' && path[n - 1] != '/') --n;
	for (u32 i = 0; relative[i]; ++i) {
		if (n + 1 >= capacity) return 0;
		path[n++] = relative[i];
	}
	path[n] = 0;
	return n;
}

// A file's bytes into out (at most capacity); 0, BD_NO_FILE or BD_SERVICE_NOT_AVAILABLE.
u32 ReadInto(const char *path, u8 *out, u32 capacity, u32 *length)
{
	Handle file = CreateFileA(path, 0x80000000u /* GENERIC_READ */, 1 | 4, nullptr, 3 /* OPEN_EXISTING */, 0, nullptr);
	if (file == invalidHandle()) {
		u32 error = GetLastError();
		return error == 2 || error == 3 ? noFile : serviceNotAvailable;
	}
	u32 high = 0, size = GetFileSize(file, &high), read = 0;
	bool ok = !high && size <= maxFile && size <= capacity &&
	          (!size || (ReadFile(file, out, size, &read, nullptr) && read == size));
	CloseHandle(file);
	if (!ok) return serviceNotAvailable;
	*length = size;
	return 0;
}

u32 ReadResult(const char *path, u8 *out, u32 capacity, u32 *size)
{
	u32 length = 0;
	if (capacity < 16) return serviceNotAvailable;
	u32 status = ReadInto(path, out + 16, capacity - 16, &length);
	if (status) return status;
	u8 *p = out;
	Results(p, 1);
	out[10] = 19;
	out[11] = 8;
	Put32(out + 12, length);
	*size = 16 + length;
	return 0;
}

bool PlayerFilePath(const char *name, char *path, u32 capacity, bool create)
{
	u8 hash[20];
	if (!Sha1((const u8 *)name, [&] { u32 n = 0; while (name[n]) ++n; return n; }(), hash)) return false;
	if (!GamePath(path, capacity, "players")) return false;
	if (create) CreateDirectoryA(path, nullptr);
	u32 n = GamePath(path, capacity, "players\\demonware");
	if (!n || n + 42 + 5 > capacity) return false;
	if (create) CreateDirectoryA(path, nullptr);
	path[n++] = '\\';
	static const char hex[] = "0123456789abcdef";
	for (u32 i = 0; i < 20; ++i) path[n++] = hex[hash[i] >> 4], path[n++] = hex[hash[i] & 15];
	path[n] = 0;
	return true;
}

// The playlists file when publisher\ has none: the game's publisher-file check (LiveStorage_VerifyPublisherFile,
// 141FBA790) wants a first line with Activision's RSA signature; the enhanced check (P0055) accepts instead exactly
// the content this service made in this process, whose first line carries a random token. The playlist itself is
// the smallest the parser (Playlist_ParsePlaylists, 14236C870) takes: "version 1", no gametypes or playlists, which
// is what it reads for an empty set; parsing it is what marks the playlists fetched. The content ends with a NUL so
// the parser stops there. Sent zlib-stored (not deflated), so it is no larger unpacked than packed and needs no
// trailer (141FB4A10).
constexpr char playlistText[] = "version 1\n";
u8 publisherContent[160];
u32 publisherContentSize;

u32 LocalPlaylists(u8 *out, u32 capacity, u32 *size)
{
	u8 token[24];
	if (!Random(token, sizeof(token))) return serviceNotAvailable;
	static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	u8 *c = publisherContent;
	const char *prefix = "T7LOCL";
	for (u32 i = 0; i < 6; ++i) *c++ = (u8)prefix[i];
	for (u32 i = 0; i < sizeof(token); i += 3) {
		u32 v = token[i] << 16 | token[i + 1] << 8 | token[i + 2];
		*c++ = b64[v >> 18 & 63]; *c++ = b64[v >> 12 & 63]; *c++ = b64[v >> 6 & 63]; *c++ = b64[v & 63];
	}
	*c++ = '\n';
	for (u32 i = 0; playlistText[i]; ++i) *c++ = (u8)playlistText[i];
	*c++ = 0;
	u32 n = (u32)(c - publisherContent);
	publisherContentSize = n;
	u32 stream = 2 + 5 + n + 4;
	if (capacity < 16 + stream) return serviceNotAvailable;
	u8 *p = out;
	Results(p, 1);
	p[0] = 19; p[1] = 8; Put32(p + 2, stream);
	u8 *z = p + 6;
	*z++ = 0x78; *z++ = 0x01; *z++ = 0x01; // zlib, one final stored block
	*z++ = (u8)n; *z++ = (u8)(n >> 8); *z++ = (u8)~n; *z++ = (u8)(~n >> 8);
	Copy(z, publisherContent, n);
	z += n;
	u32 a = 1, b = 0;
	for (u32 i = 0; i < n; ++i) a = (a + publisherContent[i]) % 65521, b = (b + a) % 65521;
	u32 adler = b << 16 | a;
	*z++ = (u8)(adler >> 24); *z++ = (u8)(adler >> 16); *z++ = (u8)(adler >> 8); *z++ = (u8)adler;
	*size = (u32)(z - out);
	return 0;
}

u32 Length(const char *s) { u32 n = 0; while (s[n]) ++n; return n; }

// The player's file, written whole (a temporary file moved over it); 0, 4 (bad arguments) or 108.
u32 WritePlayerFile(const char *name, const u8 *data, u32 size)
{
	char path[300];
	if (size > maxFile || !PlayerFilePath(name, path, sizeof(path) - 4, true)) return 4;
	char temporary[304];
	u32 n = 0;
	while (path[n]) temporary[n] = path[n], ++n;
	Copy(temporary + n, ".tmp", 5);
	Handle file = CreateFileA(temporary, 0x40000000u /* GENERIC_WRITE */, 0, nullptr, 2 /* CREATE_ALWAYS */, 0, nullptr);
	if (file == invalidHandle()) return serviceNotAvailable;
	u32 written = 0;
	bool ok = !size || (WriteFile(file, data, size, &written, nullptr) && written == size);
	CloseHandle(file);
	ok = ok && MoveFileExA(temporary, path, 1 | 8); // replace, write through
	if (!ok) { DeleteFileA(temporary); return serviceNotAvailable; }
	Log("lobby: stored ", name);
	return 0;
}

// Reads typed task arguments in order.
struct Reader {
	const u8 *p;
	u32 size, i;
	bool ok;
	bool Type(u8 t) { ok = ok && i < size && p[i] == t; i += ok; return ok; }
	u32 U32() { if (!Type(8) || i + 4 > size) return ok = false, 0; u32 v = Get32(p + i); i += 4; return v; }
	u64 U64()
	{
		if (!Type(10) || i + 8 > size) return ok = false, 0;
		u64 v = Get32(p + i) | (u64)Get32(p + i + 4) << 32;
		i += 8;
		return v;
	}
	const u8 *Blob(u32 *n)
	{
		if (!Type(19)) return nullptr;
		*n = U32();
		if (!ok || *n > size - i) return ok = false, nullptr;
		const u8 *b = p + i;
		i += *n;
		return b;
	}
	bool Bool() { if (!(i < size && (p[i] == 1 || p[i] == 3))) return ok = false; i += 2; return ok && i <= size && p[i - 1]; }
	const char *String()
	{
		if (!Type(16)) return nullptr;
		u32 n = 0;
		while (i + n < size && p[i + n]) ++n;
		if (i + n >= size) return ok = false, nullptr;
		const char *s = (const char *)p + i;
		i += n + 1;
		return s;
	}
};

u8 *PutString(u8 *p, const char *s)
{
	*p++ = 16;
	while (*s) *p++ = (u8)*s++;
	*p++ = 0;
	return p;
}

// bdStorage::getFiles (task 16): context; a u32 count and that many owners (bdUserAccountID: u64 id, account type
// string); a u32 count and that many file names (the PS4 beta's bdStorage::getFiles). One bdFileQueryResult per
// name (its deserialize): owner id and account type, file name, u32 error, blob. A file the player never uploaded
// gets BD_NO_FILE (1000) and no data, as a missing file does; the task itself succeeds.
u32 GetFiles(const u8 *input, u32 inputSize, u8 *out, u32 capacity, u32 *size)
{
	Reader r{input, inputSize, 0, true};
	r.String();
	u32 owners = r.U32();
	if (!r.ok || owners > 16) return 4;
	u64 ownerIds[16];
	const char *accountTypes[16];
	for (u32 i = 0; i < owners; ++i) ownerIds[i] = r.U64(), accountTypes[i] = r.String();
	for (u32 i = 0; r.ok && i < owners; ++i)
		if (Length(accountTypes[i]) > 32) return 4;
	u32 count = r.U32();
	if (!r.ok || !count || count > 16 || !owners) return 4;
	const char *names[16];
	for (u32 i = 0; i < count; ++i) names[i] = r.String();
	if (!r.ok) return 4;
	for (u32 i = 0; i < count; ++i)
		if (Length(names[i]) > 127) return 4;
	u8 *p = out;
	Results(p, count);
	for (u32 i = 0; i < count; ++i) {
		const u32 o = i < owners ? i : 0;
		u32 need = 9 + 2 + 66 + 2 + 130 + 5 + 6;
		if ((u32)(p - out) + need > capacity) return serviceNotAvailable;
		*p++ = 10; Put64(p, ownerIds[o]); p += 8;
		p = PutString(p, accountTypes[o] ? accountTypes[o] : "");
		p = PutString(p, names[i]);
		char path[300];
		u32 length = 0;
		u32 status = PlayerFilePath(names[i], path, sizeof(path), false)
		                 ? ReadInto(path, p + 11, capacity - (u32)(p + 11 - out), &length)
		                 : serviceNotAvailable;
		*p = 8; Put32(p + 1, status); p += 5;
		p[0] = 19; p[1] = 8; Put32(p + 2, length); p += 6 + length;
		Log(status ? "lobby: getFiles: no file " : "lobby: getFiles: ", names[i]);
	}
	*size = (u32)(p - out);
	return 0;
}

// bdStorage::uploadFiles (task 18): context; the owner (u64 id, account type); a u32 count and per file its name,
// contents (blob), a u32 and a bool (the PS4 beta's bdStorage::uploadFiles). Every file is written, or none is
// reported done; the task answers no results, as uploadFile's answer does.
u32 UploadFiles(const u8 *input, u32 inputSize, u8 *out, u32 *size)
{
	Reader r{input, inputSize, 0, true};
	r.String();
	r.U64();
	r.String();
	u32 count = r.U32();
	if (!r.ok || !count || count > 16) return 4;
	for (u32 i = 0; i < count; ++i) {
		const char *name = r.String();
		u32 length = 0;
		const u8 *data = r.Blob(&length);
		r.U32();
		r.Bool();
		if (!r.ok || !data) return 4;
		u32 status = WritePlayerFile(name, data, length);
		if (status) return status;
	}
	u8 *p = out;
	Results(p, 0);
	*size = (u32)(p - out);
	return 0;
}

u32 StorageTask(u8 task, const u8 *input, u32 inputSize, u8 *out, u32 capacity, u32 *size)
{
	if (task == 16) return GetFiles(input, inputSize, out, capacity, size);
	if (task == 18) return UploadFiles(input, inputSize, out, size);
	Arguments a = Parse(input, inputSize);
	if (!a.ok || !a.stringCount) return 4; // BD_HANDLE_TASK_FAILED
	const char *name = a.strings[a.stringCount - 1];
	char path[300];
	if (task == 21) { // bdStorage::getPublisherFile (context, file name)
		char relative[160] = "publisher\\";
		if (!PublisherName(name)) return noFile;
		u32 n = 10;
		for (u32 i = 0; name[i]; ++i) relative[n++] = name[i];
		relative[n] = 0;
		if (!GamePath(path, sizeof(path), relative)) return serviceNotAvailable;
		u32 status = ReadResult(path, out, capacity, size);
		bool playlists = true;
		const char *want = "playlists_tu32.gz";
		for (u32 i = 0; playlists && (name[i] || want[i]); ++i) playlists = name[i] == want[i];
		if (status == noFile && playlists) return LocalPlaylists(out, capacity, size);
		const u8 *file;
		u32 fileSize;
		if (status == noFile && FastFileOfTheDay(name, &file, &fileSize)) {
			if (capacity < 16 + fileSize) return serviceNotAvailable;
			u8 *p = out;
			Results(p, 1);
			out[10] = 19;
			out[11] = 8;
			Put32(out + 12, fileSize);
			Copy(out + 16, file, fileSize);
			*size = 16 + fileSize;
			return 0;
		}
		return status;
	}
	if (task == 12) // bdStorage::getFile (context, file name, owner)
		return PlayerFilePath(name, path, sizeof(path), false) ? ReadResult(path, out, capacity, size) : serviceNotAvailable;
	if (task == 10) { // bdStorage::uploadFile (context, file name, visibility, contents, ...)
		if (!a.blob) return 4;
		u32 status = WritePlayerFile(name, a.blob, a.blobSize);
		if (status) return status;
		u8 *p = out;
		Results(p, 0);
		*size = (u32)(p - out);
		return 0;
	}
	return serviceNotAvailable;
}

// The task's results after the reply header; returns its status (0 = success).
u32 Task(u8 service, u8 task, const u8 *input, u32 inputSize, u8 *out, u32 capacity, u32 *size)
{
	u8 *p = out;
	*size = 0;
	if (service == 0x0C && task == 6) { // bdTitleUtilities::getServerTime: one typed uint32, the Unix time
		Results(p, 1);
		p[0] = 8;
		Put32(p + 1, Now());
		p += 5;
	} else if (service == 0x26 && task == 6) {
		// bdAntiCheat::reportExtendedAuthInfo (game mode, version, checksum, addresses, MAC, the auth reply's extended
		// data): a report, no results. Nothing is kept.
		Results(p, 0);
	} else if ((service == 0x44 && task == 1) || (service == 0x32 && task == 3) || (service == 0x5F && task == 1) ||
	           (service == 0x43 && task == 6)) {
		// bdRichPresenceService::setInfo (a report); bdContentStreaming::listAllPublisherFiles,
		// bdPublisherVariables::retrievePublisherVariables, bdEventLog::initializeFiltering: none on this service.
		Results(p, 0);
	} else if ((service == 0x60 && task == 1) || (service == 0x04 && task == 3)) {
		// bdDDL::verifyDDLFiles (the MD5s of gamedata/storage/storage_validation.csv's definitions; its results are
		// bdDDLDefinitionChecksum, which has no deserializer: success alone says they're current) and
		// bdStats::readStatsByEntityID (no stats are kept for anyone yet: no rows).
		Results(p, 0);
	} else if ((service == 0x04 && task == 1) || (service == 0x0F && task == 2) || (service == 0x68 && task == 1) ||
	           (service == 0x50 && (task == 0x84 || task == 0xCC))) {
		// bdStats::writeStats (a report: nothing is kept); bdKeyArchive::read (no keys); bdMarketingComms task 1 (no
		// messages); bdMarketplace tasks 0x84 and 0xCC (142981DD0, 142981F30: context and counts, results bound up to
		// those counts; newer than the beta's bdMarketplace): nothing in the player's inventory or balances.
		Results(p, 0);
	} else if (service == 0x1B && task == 3) {
		// bdDML::getUserHierarchicalData: one bdDMLHierarchicalInfo (1429BC820 and its caller): country code, country,
		// region, city, latitude, longitude, ASN, time zone, then five uint32s. "Local", nowhere.
		static const u8 location[] = {16, 'Z', 'Z', 0, 16, 'L', 'o', 'c', 'a', 'l', 0, 16, 'L', 'o', 'c', 'a', 'l', 0,
		                              16, 'L', 'o', 'c', 'a', 'l', 0, 13, 0, 0, 0, 0, 13, 0, 0, 0, 0, 8, 0, 0, 0, 0,
		                              16, 'U', 'T', 'C', 0, 8, 0, 0, 0, 0, 8, 0, 0, 0, 0, 8, 0, 0, 0, 0,
		                              8, 0, 0, 0, 0, 8, 0, 0, 0, 0};
		Results(p, 1);
		Copy(p, location, sizeof(location));
		p += sizeof(location);
	} else if (service == 0x0A) {
		return StorageTask(task, input, inputSize, out, capacity, size);
	} else {
		return serviceNotAvailable;
	}
	*size = (u32)(p - out);
	return 0;
}

bool HandleMessage(Connection &c, u8 type, const u8 *payload, u32 size)
{
	if (type != 0x86 || size < 2) {
		LogNumber("lobby: message type ", type);
		return true;
	}
	bool probe = payload[0] == 0x12 && payload[1] == 1; // the bandwidth probe: raw ids, still a task slot
	if (!probe && (size < 3 || payload[1] != 3)) {
		LogNumber("lobby: unexpected task message for service ", payload[0]);
		return true;
	}
	u32 offset = probe ? 2 : 3;
	u8 service = payload[0], task = payload[offset - 1];
	u8 *reply = c.reply;
	u32 resultsSize = 0, maxMessage = (c.frameLimit - 30) / 16 * 16 - 5;
	if (maxMessage > sizeof(c.reply)) maxMessage = sizeof(c.reply);
	u32 status = Task(service, task, payload + offset, size - offset, reply + 16, maxMessage - 16, &resultsSize);
	u8 header[16];
	header[0] = 10;
	Put64(header + 1, ++c.transaction);
	header[9] = 8;
	Put32(header + 10, status);
	u32 headerSize = 14;
	if (!status) { header[14] = 3; header[15] = task; headerSize = 16; }
	u8 *start = reply + 16 - headerSize;
	Copy(start, header, headerSize);
	char what[64] = "lobby: service ";
	{
		static const char hex[] = "0123456789abcdef";
		u32 n = 15;
		what[n++] = hex[service >> 4]; what[n++] = hex[service & 15];
		const char *t = " task ";
		while (*t) what[n++] = *t++;
		if (task >= 100) what[n++] = (char)('0' + task / 100);
		if (task >= 10) what[n++] = (char)('0' + task / 10 % 10);
		what[n++] = (char)('0' + task % 10);
		const char *s2 = status ? ": not available" : ": answered";
		while (*s2) what[n++] = *s2++;
		what[n] = 0;
	}
	// The task's first string argument, if any (a file or variable name), for the log.
	char name[96] = "";
	for (u32 i = offset; i + 1 < size; ++i) {
		if (payload[i] != 16) continue; // a typed string
		u32 n = 0;
		while (n + 1 < sizeof(name) && i + 1 + n < size && payload[i + 1 + n] >= 32 && payload[i + 1 + n] < 127)
			name[n] = (char)payload[i + 1 + n], ++n;
		name[n] = 0;
		if (n && i + 1 + n < size && !payload[i + 1 + n]) break;
		name[0] = 0;
	}
	Log(what, name[0] ? " " : "", name);
	return WriteRecord(c, 1, start, headerSize + (status ? 0 : resultsSize));
}

// Consume what the client sent; false closes the connection.
bool Process(Connection &c)
{
	for (;;) {
		if (c.state == Hello) {
			if (c.inSize < helloSize) return true;
			Copy(c.hello, c.in, helloSize);
			if (Get32(c.hello) != 200 || Get32(c.hello + 4) != 200 || Get32(c.hello + 8) != protocol ||
			    Get32(c.hello + 12) != protocol) {
				Log("lobby: not a protocol 210 hello");
				return false;
			}
			c.frameLimit = Get32(c.hello + 16);
			if (c.frameLimit < 2 + authBody + 8 || c.frameLimit > frameMax) { Log("lobby: frame limit rejected"); return false; }
			Put32(c.challenge, challengeSize - 4);
			c.challenge[4] = 0xAB;
			c.challenge[5] = 0x81;
			Put32(c.challenge + 6, protocol);
			Put64(c.challenge + 10, c.id);
			if (!Random(c.challenge + 18, 8) || !Emit(c, c.challenge, challengeSize)) return false;
			c.state = Auth;
			c.inSize -= helloSize;
			Copy(c.in, c.in + helloSize, c.inSize);
			continue;
		}
		if (c.state == Auth) {
			if (c.inSize < authSize) return true;
			const u8 *auth = c.in;
			if (Get32(auth) != authSize - 4 || auth[4] != 0xAB || auth[5] != 0x82) { Log("lobby: not a client auth frame"); return false; }
			const u8 *body = auth + 6;
			auto bits = [&](u32 at, u32 count) {
				u64 v = 0;
				for (u32 i = 0; i < count; ++i) v |= (u64)(body[(at + i) / 8] >> ((at + i) % 8) & 1) << i;
				return v;
			};
			u8 ticket[ticketSize];
			for (u32 i = 0; i < ticketSize; ++i) ticket[i] = (u8)bits(83 + 8 * i, 8);
			if (bits(0, 9) != 0x107 || bits(9, 5) != 8 || bits(46, 5) != 8) { Log("lobby: client auth header rejected"); return false; }
			LogNumber("lobby: client auth for title ", bits(14, 32));
			u8 key[24];
			if (!IssuedServerTicket(ticket) || !SessionKey(key)) { Log("lobby: ticket not issued by this service"); return false; }
			u8 transcript[helloSize - 8 + challengeSize + authSize - 8], digest[20], secret[20], proof[16], keys[72];
			Copy(transcript, c.hello + 8, helloSize - 8);
			Copy(transcript + helloSize - 8, c.challenge, challengeSize);
			Copy(transcript + helloSize - 8 + challengeSize, auth, authSize - 8);
			bool ok = Sha1(transcript, sizeof(transcript), digest) && HmacSha1(digest, 20, key, 24, secret) &&
			          Expand(secret, "CLIENTCHAL", 10, proof, sizeof(proof)) && Equal(proof, auth + authSize - 8, 8) &&
			          Expand(secret, "BDDATA", 6, keys, sizeof(keys));
			if (!ok) { Log("lobby: client proof doesn't match the ticket's session key"); return false; }
			u8 done[14];
			Put32(done, 10);
			done[4] = 0xAB;
			done[5] = 0x83;
			Copy(done + 6, proof + 8, 8);
			Copy(c.receiveMac, keys, 20);
			Copy(c.sendMac, keys + 20, 20);
			Copy(c.receiveKey, keys + 40, 16);
			Copy(c.sendKey, keys + 56, 16);
			c.receiveCounter = c.sendCounter = 1;
			c.state = Records;
			c.inSize -= authSize;
			Copy(c.in, c.in + authSize, c.inSize);
			u8 id[9] = {10};
			Put64(id + 1, c.id);
			if (!Emit(c, done, sizeof(done)) || !WriteRecord(c, 4, id, sizeof(id))) return false;
			Log("lobby: connection authenticated");
			continue;
		}
		if (c.state != Records || c.inSize < 4) return true;
		u32 length = Get32(c.in);
		if (!length) { // an unencrypted keepalive, echoed; it uses no sequence number
			u8 zero[4] = {};
			if (!Emit(c, zero, 4)) return false;
			c.inSize -= 4;
			Copy(c.in, c.in + 4, c.inSize);
			continue;
		}
		if (length < 2 + 4 + 16 + 16 + 8 || length > c.frameLimit) { LogNumber("lobby: record length rejected ", length); return false; }
		if (c.inSize < length + 4) return true;
		const u8 *frame = c.in;
		u32 cipher = length - 2 - 4 - 16 - 8;
		u8 mac[20];
		bool ok = frame[4] == 0xAB && frame[5] == 0x85 && Get32(frame + 6) == c.receiveCounter && cipher % 16 == 0 &&
		          HmacSha1(c.receiveMac, 20, frame, length + 4 - 8, mac) && Equal(mac, frame + length + 4 - 8, 8) &&
		          Aes128Cbc(false, c.receiveKey, frame + 10, frame + 26, cipher, c.plain);
		u32 messageSize = ok ? Get32(c.plain) : 0;
		if (!ok || cipher < 5 || messageSize > cipher - 5 || messageSize > sizeof(c.message)) { LogNumber("lobby: invalid record, counter ", c.receiveCounter); return false; }
		++c.receiveCounter;
		u8 type = c.plain[4];
		Copy(c.message, c.plain + 5, messageSize);
		c.inSize -= length + 4;
		Copy(c.in, c.in + length + 4, c.inSize);
		if (!HandleMessage(c, type, c.message, messageSize)) return false;
	}
}
} // namespace

// ---- the stream socket the enhanced bdPlatformStreamSocket (P0005) uses ----
// Status codes are bdSocketStatusCode: 1 success, 0 closed, -2 would block, -10 invalid handle, -11 not connected.

T7_EXPORT int T7LocalLobbyOpen()
{
	Lock();
	int handle = -1;
	for (auto &c : connections) {
		if (c.state != Free) continue;
		c.state = Opened;
		c.handle = handleBase + (nextHandle++ & 0xFFFF);
		c.inSize = c.outStart = c.outEnd = 0;
		c.transaction = 0;
		handle = (int)c.handle;
		break;
	}
	Unlock();
	if (handle == -1) Log("lobby: no free connection");
	return handle;
}

// Only the lobby address the enhanced getHostByName hands out for the LSG hosts (127.0.0.1) connects.
T7_EXPORT int T7LocalLobbyConnect(int handle, unsigned int address, unsigned short port)
{
	Lock();
	Connection *c = Find(handle);
	int status = -10;
	if (c && c->state == Opened && address == 0x0100007F) {
		c->state = Hello;
		c->id = nextConnectionId++;
		status = 1;
	} else if (c) {
		status = -1;
	}
	Unlock();
	if (status == 1) LogNumber("lobby: connected, port ", port);
	return status;
}

T7_EXPORT int T7LocalLobbySend(int handle, const void *data, unsigned int size)
{
	Lock();
	Connection *c = Find(handle);
	int result = -10;
	if (c && (c->state == Hello || c->state == Auth || c->state == Records)) {
		if (c->inSize + size > bufferSize) {
			result = -2;
		} else {
			Copy(c->in + c->inSize, data, size);
			c->inSize += size;
			result = (int)size;
			if (!Process(*c)) { c->state = Closed; Log("lobby: connection closed by the service"); }
		}
	} else if (c) {
		result = -11;
	}
	Unlock();
	return result;
}

T7_EXPORT int T7LocalLobbyReceive(int handle, void *data, unsigned int size)
{
	Lock();
	Connection *c = Find(handle);
	int result = -10;
	if (c && c->outStart < c->outEnd) {
		u32 n = c->outEnd - c->outStart;
		if (n > size) n = size;
		Copy(data, c->out + c->outStart, n);
		c->outStart += n;
		result = (int)n;
	} else if (c) {
		result = c->state == Closed ? 0 : c->state == Opened ? -11 : -2;
	}
	Unlock();
	return result;
}

// 1: connected and writable; 0: not (yet) connected; -1: closed by the service (an exception, for select).
T7_EXPORT int T7LocalLobbyState(int handle)
{
	Lock();
	Connection *c = Find(handle);
	int state = !c ? -1 : c->state == Closed ? -1 : c->state == Opened ? 0 : 1;
	Unlock();
	return state;
}

T7_EXPORT int T7LocalLobbyClose(int handle)
{
	Lock();
	Connection *c = Find(handle);
	if (c) c->state = Free;
	Unlock();
	return c != nullptr;
}

// For the enhanced LiveStorage_VerifyPublisherFile (P0055): true only for exactly the publisher file content this
// service made in this process (the playlists above).
T7_EXPORT int T7LocalPublisherFileOwned(const char *data, unsigned int size)
{
	Lock();
	int ok = data && publisherContentSize && size == publisherContentSize && Equal(data, publisherContent, size);
	Unlock();
	return ok;
}
