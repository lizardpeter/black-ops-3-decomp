// T7 enhanced app-local winhttp.dll: the local Demonware HTTP service, and nothing else.
//
// The Store EXE statically imports 16 WinHTTP functions; Demonware's HTTP worker (bdHTTPWorkerWinHTTPImpl) is their
// only user. This DLL answers the worker the way asynchronous WinHTTP does (status callbacks from another thread, in
// order: send complete, response received, headers available, data available, read complete), but no request leaves
// the process: there are no sockets, no TLS and no system HTTP provider in this file. A connection is accepted only
// for the Demonware auth and login-queue hosts the EXE names; any other host fails as unreachable
// (ERROR_WINHTTP_CANNOT_CONNECT), as the previous fail-closed stub did for every host.
//
// Requests served (docs/demonware.md):
//   POST https://auth3.{dev,prod}.demonware.net/auth/   the log-on (bdAuthXboxOne): code 700 with plain tickets
//   *    https://{t7,ops3}-pc-qbl.*.demonware.net/...     the login queue
//   POST https://{dev,cert,prod}.umbrella.demonware.net/v1.0/tokens/lsg/   the Umbrella access token
// and, through the enhanced bdPlatformStreamSocket, the lobby (LSG) in process: demonware_lobby.cpp.
// Replies are made here, for the local player of xgameruntime.dll (T7DirectPlayerId / T7DirectPlayerName).
//
// Demonware checks an auth reply's X-Signature with Activision's RSA key. The enhanced bdRSAKey::verifySignatureSHA256
// asks T7LocalDemonwareVerifyReply instead, which accepts a reply only if this DLL produced exactly that body and
// signature token in this process; anything else is refused.
//
// App-local, for the enhanced package only; not a general winhttp.dll replacement.
#define T7_EXPORT extern "C" __declspec(dllexport)
using DWORD = unsigned long;
using WORD = unsigned short;
using HINTERNET = void *;
using LPCWSTR = const wchar_t *;
using BOOL = int;
using DWORD_PTR = unsigned long long;
using u8 = unsigned char;
using u32 = unsigned int;
using u64 = unsigned long long;
extern "C" __declspec(dllimport) void SetLastError(DWORD);
extern "C" __declspec(dllimport) int QueueUserWorkItem(unsigned long (*)(void *), void *, unsigned long);
extern "C" __declspec(dllimport) void OutputDebugStringA(const char *);
extern "C" __declspec(dllimport) void *GetModuleHandleW(const wchar_t *);
extern "C" __declspec(dllimport) void *GetProcAddress(void *, const char *);
extern "C" __declspec(dllimport) void GetSystemTimeAsFileTime(u64 *);
extern "C" __declspec(dllimport) long BCryptGenRandom(void *, u8 *, u32, u32);
extern "C" int __stdcall _DllMainCRTStartup(void *, unsigned int, void *) { return 1; }
#include "demonware_local.h"

extern "C" void *memset(void *d, int c, decltype(sizeof 0) n)
{ u8 *p = (u8 *)d; while (n--) *p++ = (u8)c; return d; }
extern "C" void *memcpy(void *d, const void *s, decltype(sizeof 0) n)
{ u8 *p = (u8 *)d; const u8 *q = (const u8 *)s; while (n--) *p++ = *q++; return d; }

namespace {
// WinHTTP constants used by the worker.
constexpr DWORD errorCannotConnect = 12029, errorInvalidHandle = 6, errorInsufficientBuffer = 122,
                errorHeaderNotFound = 12150, errorIncorrectHandleState = 12019, errorInvalidParameter = 87;
constexpr DWORD statusResponseReceived = 0x80, statusHeadersAvailable = 0x20000, statusDataAvailable = 0x40000,
                statusReadComplete = 0x80000, statusWriteComplete = 0x100000, statusSendRequestComplete = 0x400000;
constexpr DWORD queryContentLength = 5, queryStatusCode = 19, queryCustom = 0xFFFF, queryFlagNumber = 0x20000000;
constexpr u32 bodyCapacity = 0x1400, pathCapacity = 0x400, uploadCapacity = 0x2000, signatureSize = 256;

using StatusCallback = void (*)(HINTERNET, DWORD_PTR, DWORD, void *, DWORD);

enum Kind : u32 { None, Session, Connection, Request };
enum Service : u32 { NoService, Auth, LoginQueue, Umbrella };

struct Object {
	Kind kind;
	u32 generation;
	Object *parent;
	Service service;
	StatusCallback callback;  // sessions
	DWORD_PTR context;         // requests
	char verb[16];
	char path[pathCapacity];
	u8 upload[uploadCapacity];
	u32 uploadSize, uploadTotal;
	bool sent, received;
	u32 status;
	char body[bodyCapacity];
	u32 bodySize, readOffset;
	char signature[352];       // base64 of the 256-byte token, or empty
};
constexpr u32 objectCount = 32;
Object objects[objectCount];

u32 gate;
void Lock() { while (__atomic_exchange_n(&gate, 1u, __ATOMIC_ACQUIRE)) {} }
void Unlock() { __atomic_store_n(&gate, 0u, __ATOMIC_RELEASE); }

BOOL Fail(DWORD error) { SetLastError(error); return 0; }
HINTERNET FailHandle(DWORD error) { SetLastError(error); return nullptr; }

Object *Find(HINTERNET h, Kind kind)
{
	for (auto &o : objects) if ((HINTERNET)&o == h && o.kind == kind) return &o;
	return nullptr;
}
Object *New(Kind kind, Object *parent)
{
	for (auto &o : objects) {
		if (o.kind != None) continue;
		u32 generation = o.generation + 1;
		memset(&o, 0, sizeof(o));
		o.kind = kind;
		o.generation = generation;
		o.parent = parent;
		return &o;
	}
	return nullptr;
}
StatusCallback CallbackOf(Object *request)
{
	Object *connection = request->parent;
	return connection && connection->parent ? connection->parent->callback : nullptr;
}

// Notifications run in order on one work item at a time, never on the caller's thread (asynchronous WinHTTP).
struct Note { Object *object; u32 generation; DWORD status; DWORD value; void *info; DWORD length; };
constexpr u32 noteCount = 64;
Note notes[noteCount];
u32 noteHead, noteTail;
bool draining;

unsigned long Drain(void *)
{
	for (;;) {
		Lock();
		if (noteHead == noteTail) { draining = false; Unlock(); return 0; }
		Note note = notes[noteHead++ % noteCount];
		bool live = note.object->kind == Request && note.object->generation == note.generation;
		StatusCallback callback = live ? CallbackOf(note.object) : nullptr;
		DWORD_PTR context = live ? note.object->context : 0;
		Unlock();
		if (!callback) continue;
		DWORD value = note.value;
		void *info = note.info ? note.info : &value;
		callback((HINTERNET)note.object, context, note.status, info, note.length);
	}
}
// Caller holds the lock.
bool Post(Object *request, DWORD status, DWORD value, void *info, DWORD length)
{
	if (noteTail - noteHead >= noteCount) return false;
	notes[noteTail++ % noteCount] = {request, request->generation, status, value, info, length};
	if (!draining) {
		draining = true;
		if (!QueueUserWorkItem(Drain, nullptr, 0)) { draining = false; --noteTail; return false; }
	}
	return true;
}

// ---- text helpers (no CRT) ----
u32 Length(const char *s) { u32 n = 0; while (s[n]) ++n; return n; }
bool Same(const char *a, const char *b) { while (*a && *a == *b) ++a, ++b; return *a == *b; }
bool SameWide(LPCWSTR a, const char *b)
{
	for (; *a && *b; ++a, ++b) {
		wchar_t x = *a >= L'A' && *a <= L'Z' ? *a + 32 : *a;
		char y = *b >= 'A' && *b <= 'Z' ? *b + 32 : *b;
		if (x != (wchar_t)(u8)y) return false;
	}
	return !*a && !*b;
}
bool StartsWith(const char *s, const char *prefix) { while (*prefix && *s == *prefix) ++s, ++prefix; return !*prefix; }
// Narrow a wide string of plain ASCII; fails on anything else so nothing is silently changed.
bool Narrow(LPCWSTR in, char *out, u32 capacity)
{
	u32 n = 0;
	for (; in && in[n]; ++n) {
		if (n + 1 >= capacity || in[n] < 0x20 || in[n] > 0x7E) return false;
		out[n] = (char)in[n];
	}
	out[n] = 0;
	return true;
}

struct Text {
	char *data; u32 capacity, size; bool ok;
	void Put(const char *s) { while (*s) PutChar(*s++); }
	void PutChar(char c) { if (size + 1 < capacity) data[size++] = c, data[size] = 0; else ok = false; }
	void PutNumber(u64 v)
	{
		char digits[21]; u32 n = 0;
		do digits[n++] = (char)('0' + v % 10), v /= 10; while (v);
		while (n) PutChar(digits[--n]);
	}
	void PutHex(const u8 *bytes, u32 count)
	{
		static const char hex[] = "0123456789abcdef";
		for (u32 i = 0; i < count; ++i) PutChar(hex[bytes[i] >> 4]), PutChar(hex[bytes[i] & 15]);
	}
	void PutBase64(const u8 *bytes, u32 count)
	{
		static const char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
		for (u32 i = 0; i < count; i += 3) {
			u32 v = bytes[i] << 16 | (i + 1 < count ? bytes[i + 1] << 8 : 0) | (i + 2 < count ? bytes[i + 2] : 0);
			PutChar(table[v >> 18 & 63]);
			PutChar(table[v >> 12 & 63]);
			PutChar(i + 1 < count ? table[v >> 6 & 63] : '=');
			PutChar(i + 2 < count ? table[v & 63] : '=');
		}
	}
	// A JSON string value: the characters this file writes into one need no escape but '"' and '\\'.
	void PutJsonString(const char *s)
	{
		PutChar('"');
		for (; *s; ++s) { if (*s == '"' || *s == '\\') PutChar('\\'); PutChar(*s); }
		PutChar('"');
	}
};

// The unsigned number after "key": in a flat JSON body, bare or in a string, or false.
bool JsonNumber(const char *json, u32 size, const char *key, u64 *out)
{
	u32 keyLength = Length(key);
	for (u32 i = 0; i + keyLength + 2 < size; ++i) {
		if (json[i] != '"') continue;
		u32 k = 0;
		while (k < keyLength && json[i + 1 + k] == key[k]) ++k;
		if (k != keyLength || json[i + 1 + k] != '"') continue;
		u32 j = i + 2 + k;
		while (j < size && (json[j] == ' ' || json[j] == ':')) ++j;
		if (j < size && json[j] == '"') ++j; // Demonware writes numbers as strings too ("auth_task": "44")
		if (j >= size || json[j] < '0' || json[j] > '9') return false;
		u64 v = 0;
		for (; j < size && json[j] >= '0' && json[j] <= '9'; ++j) v = v * 10 + (u64)(json[j] - '0');
		*out = v;
		return true;
	}
	return false;
}

bool Random(u8 *out, u32 size) { return BCryptGenRandom(nullptr, out, size, 2) >= 0; } // BCRYPT_USE_SYSTEM_PREFERRED_RNG

void Log(const char *a, const char *b = "", const char *c = "")
{
	char line[512];
	Text t{line, sizeof(line), 0, true};
	line[0] = 0;
	t.Put("[dw local] "); t.Put(a); t.Put(b); t.Put(c); t.PutChar('\n');
	OutputDebugStringA(line);
}

// ---- the local player (xgameruntime.dll, the package's offline GDK runtime) ----
u64 PlayerId()
{
	void *runtime = GetModuleHandleW(L"xgameruntime.dll");
	auto id = runtime ? (u64 (*)(int))GetProcAddress(runtime, "T7DirectPlayerId") : nullptr;
	return id ? id(0) : 0;
}
const char *PlayerName()
{
	void *runtime = GetModuleHandleW(L"xgameruntime.dll");
	auto name = runtime ? (const char *(*)(int))GetProcAddress(runtime, "T7DirectPlayerName") : nullptr;
	const char *value = name ? name(0) : nullptr;
	return value ? value : "";
}
u32 Now()
{
	u64 filetime = 0;
	GetSystemTimeAsFileTime(&filetime);
	return (u32)(filetime / 10000000ull - 11644473600ull);
}

// The session key Demonware derives the lobby (LSG) keys from; made at the first log-on of the process. The server
// ticket the client hands to the lobby is remembered, so the lobby accepts only a ticket this service issued.
u8 sessionKey[24];
bool haveSessionKey;
u8 issuedServer[0x80];
bool haveIssuedServer;

// Replies this process produced with a signature token, for T7LocalDemonwareVerifyReply.
struct Signed { u8 token[signatureSize]; char body[bodyCapacity]; u32 size; };
Signed signedReplies[4];
u32 signedNext;

// bdAuthTicket, 0x80 bytes little-endian: magic, type, title, issued, expires, license, user, name[64], session
// key[24], 3 bytes, 4 bytes. A ticket starting with the magic is used as it is (no decryption).
void Ticket(u8 out[0x80], u32 title, u64 user, const char *name)
{
	memset(out, 0, 0x80);
	u32 magic = 0xEFBDADDE, issued = Now(), expires = issued + 24 * 3600;
	memcpy(out + 0x00, &magic, 4);
	out[0x04] = 0;
	memcpy(out + 0x05, &title, 4);
	memcpy(out + 0x09, &issued, 4);
	memcpy(out + 0x0D, &expires, 4);
	memcpy(out + 0x19, &user, 8);
	for (u32 i = 0; i < 63 && name[i]; ++i) out[0x21 + i] = (u8)name[i];
	memcpy(out + 0x61, sessionKey, sizeof(sessionKey));
}

void Reply(Object *r, u32 status, const char *body)
{
	r->status = status;
	r->bodySize = Length(body) < bodyCapacity ? Length(body) : 0;
	memcpy(r->body, body, r->bodySize);
	r->body[r->bodySize] = 0;
}

void ServeAuth(Object *r)
{
	u64 task = 0, seed = 0, title = 0;
	const char *upload = (const char *)r->upload;
	if (!Same(r->verb, "POST") || !StartsWith(r->path, "/auth/") ||
	    !JsonNumber(upload, r->uploadSize, "auth_task", &task)) {
		Log("auth: not an auth request: ", r->uploadSize ? "unexpected body" : "no body");
		Reply(r, 400, "{}");
		return;
	}
	JsonNumber(upload, r->uploadSize, "iv_seed", &seed);
	JsonNumber(upload, r->uploadSize, "title_id", &title);
	u64 user = PlayerId();
	if (!user) { Log("auth: no local player (+direct_player)"); Reply(r, 403, "{}"); return; }
	if (!haveSessionKey && !(haveSessionKey = Random(sessionKey, sizeof(sessionKey)))) { Reply(r, 500, "{}"); return; }
	u8 client[0x80], server[0x80], console[20], token[signatureSize];
	Ticket(client, (u32)title, user, PlayerName());
	Ticket(server, (u32)title, user, PlayerName());
	if (!Random(console, sizeof(console)) || !Random(token, sizeof(token))) { Reply(r, 500, "{}"); return; }

	// extra_data is itself JSON in a JSON string: the console id (40 hex digits), the sandbox and extended data.
	char extra[256];
	Text e{extra, sizeof(extra), 0, true};
	extra[0] = 0;
	e.Put("{\"dpi\":\""); e.PutHex(console, sizeof(console)); e.Put("\",\"sbx\":\"RETAIL\",\"extended_data\":\"{}\"}");
	char body[bodyCapacity];
	Text t{body, sizeof(body), 0, true};
	body[0] = 0;
	// The reply's task is the request's plus one: bdAuthXboxOne sends task 44 and expects 45 (14299FB60 is called
	// with 0x2D by its only caller).
	t.Put("{\"auth_task\":"); t.PutNumber(task + 1);
	t.Put(",\"code\":700,\"iv_seed\":"); t.PutNumber(seed ? seed : 1);
	t.Put(",\"client_ticket\":\""); t.PutBase64(client, sizeof(client));
	t.Put("\",\"server_ticket\":\""); t.PutBase64(server, sizeof(server));
	t.Put("\",\"extra_data\":"); t.PutJsonString(extra);
	t.Put("}");
	if (!t.ok || !e.ok) { Reply(r, 500, "{}"); return; }
	Reply(r, 200, body);
	memcpy(issuedServer, server, sizeof(server));
	haveIssuedServer = true;
	Text s{r->signature, sizeof(r->signature), 0, true};
	s.PutBase64(token, sizeof(token));
	Signed &record = signedReplies[signedNext++ % 4];
	memcpy(record.token, token, sizeof(token));
	memcpy(record.body, r->body, r->bodySize);
	record.size = r->bodySize;
	Log("auth: signed in the local player ", PlayerName());
}

void ServeLoginQueue(Object *r)
{
	// Mapped from the log of the first run with the auth reply in place (docs/demonware.md); refused until then.
	Log("login queue request (not served yet): ", r->verb, r->path);
	Reply(r, 503, "{}");
}

// Umbrella, Demonware's single identity: after the title screen the game trades its lobby ticket for an Umbrella
// access token (bdUmbrella::authenticate, 14299DD60: POST /v1.0/tokens/lsg/?client=..., body {"ticket",
// "initialVectorSeed", "titleID"}). The reply is a bdUmbrellaAccessInfo (deserializer 1429BC9F0): a JSON object with
// accessToken (a string), expires and umbrellaID (numbers). The token is a local random one that nothing outside
// this process ever sees; the Umbrella id is the local player's.
void ServeUmbrella(Object *r)
{
	if (!Same(r->verb, "POST") || !StartsWith(r->path, "/v1.0/tokens/lsg/")) {
		Log("umbrella: not served: ", r->verb, r->path);
		Reply(r, 404, "{}");
		return;
	}
	u64 user = PlayerId();
	u8 token[24];
	if (!user || !Random(token, sizeof(token))) { Reply(r, 503, "{}"); return; }
	char body[256];
	Text t{body, sizeof(body), 0, true};
	body[0] = 0;
	t.Put("{\"accessToken\":\"local-"); t.PutHex(token, sizeof(token));
	t.Put("\",\"expires\":"); t.PutNumber((u64)Now() + 24 * 3600);
	t.Put(",\"umbrellaID\":"); t.PutNumber(user);
	t.Put("}");
	Reply(r, t.ok ? 200 : 500, t.ok ? body : "{}");
	Log("umbrella: access token for the local player ", PlayerName());
}

void Serve(Object *r)
{
	Service service = r->parent ? r->parent->service : NoService;
	Log(r->verb, " ", r->path);
	if (service == Auth) ServeAuth(r);
	else if (service == LoginQueue) ServeLoginQueue(r);
	else if (service == Umbrella) ServeUmbrella(r);
	else Reply(r, 404, "{}");
}

Service ServiceOf(LPCWSTR host)
{
	if (SameWide(host, "auth3.dev.demonware.net") || SameWide(host, "auth3.prod.demonware.net")) return Auth;
	if (SameWide(host, "t7-pc-qbl.dev.demonware.net") || SameWide(host, "ops3-pc-qbl.prod.demonware.net"))
		return LoginQueue;
	if (SameWide(host, "dev.umbrella.demonware.net") || SameWide(host, "cert.umbrella.demonware.net") ||
	    SameWide(host, "prod.umbrella.demonware.net"))
		return Umbrella;
	return NoService;
}

u32 WideLength(LPCWSTR s) { u32 n = 0; while (s[n]) ++n; return n; }
// Copy a header value as a wide string the way WinHttpQueryHeaders does (size in bytes, with the terminator).
BOOL PutWide(const char *value, void *buffer, DWORD *size)
{
	u32 need = (Length(value) + 1) * 2;
	if (!buffer || *size < need) { *size = need; return Fail(errorInsufficientBuffer); }
	wchar_t *out = (wchar_t *)buffer;
	for (u32 i = 0; value[i]; ++i) out[i] = (wchar_t)(u8)value[i];
	out[Length(value)] = 0;
	*size = need - 2;
	return 1;
}
} // namespace

namespace LocalDemonware
{
void Log(const char *a, const char *b, const char *c) { ::Log(a, b, c); }
void LogNumber(const char *what, u64 value)
{
	char digits[24];
	Text t{digits, sizeof(digits), 0, true};
	digits[0] = 0;
	t.PutNumber(value);
	::Log(what, digits);
}
bool Equal(const void *a, const void *b, u32 n)
{
	const u8 *x = (const u8 *)a, *y = (const u8 *)b;
	u8 diff = 0;
	for (u32 i = 0; i < n; ++i) diff |= (u8)(x[i] ^ y[i]);
	return !diff;
}
bool Random(u8 *out, u32 size) { return ::Random(out, size); }
u32 Now() { return ::Now(); }
bool SessionKey(u8 out[24])
{
	Lock();
	bool ok = haveSessionKey;
	if (ok) memcpy(out, sessionKey, sizeof(sessionKey));
	Unlock();
	return ok;
}
bool IssuedServerTicket(const u8 ticket[0x80])
{
	Lock();
	bool ok = haveIssuedServer && Equal(ticket, issuedServer, sizeof(issuedServer));
	Unlock();
	return ok;
}
void Copy(void *d, const void *s, u32 n) { memcpy(d, s, n); }
} // namespace LocalDemonware

// The marker the enhanced Demonware HTTP worker looks for before it opens a session (enhanced
// bdHTTPWorkerWinHTTP.cpp): this winhttp.dll is the local service, so a session can reach nothing outside.
T7_EXPORT unsigned int T7LocalDemonwareService() { return 1; }

// For the enhanced bdRSAKey::verifySignatureSHA256: true only for a body and signature token this DLL produced.
T7_EXPORT int T7LocalDemonwareVerifyReply(const unsigned char *signature, unsigned int signatureBytes,
                                          const char *body, unsigned int bodyBytes)
{
	if (!signature || !body || signatureBytes != signatureSize) return 0;
	Lock();
	int ok = 0;
	for (auto &record : signedReplies) {
		if (!record.size || record.size != bodyBytes) continue;
		u8 diff = 0;
		for (u32 i = 0; i < signatureSize; ++i) diff |= (u8)(record.token[i] ^ signature[i]);
		for (u32 i = 0; i < bodyBytes; ++i) diff |= (u8)(record.body[i] ^ body[i]);
		if (!diff) { ok = 1; break; }
	}
	Unlock();
	return ok;
}


T7_EXPORT HINTERNET WinHttpOpen(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, DWORD)
{
	Lock();
	Object *session = New(Session, nullptr);
	Unlock();
	return session ? (HINTERNET)session : FailHandle(errorCannotConnect);
}
T7_EXPORT HINTERNET WinHttpConnect(HINTERNET h, LPCWSTR host, WORD, DWORD)
{
	Service service = host ? ServiceOf(host) : NoService;
	char name[128];
	if (service == NoService) {
		Log("refused connection to ", host && Narrow(host, name, sizeof(name)) ? name : "?");
		return FailHandle(errorCannotConnect);
	}
	Lock();
	Object *session = Find(h, Session);
	Object *connection = session ? New(Connection, session) : nullptr;
	if (connection) connection->service = service;
	Unlock();
	return connection ? (HINTERNET)connection : FailHandle(session ? errorCannotConnect : errorInvalidHandle);
}
T7_EXPORT HINTERNET WinHttpOpenRequest(HINTERNET h, LPCWSTR verb, LPCWSTR path, LPCWSTR, LPCWSTR, const LPCWSTR *,
                                      DWORD)
{
	Lock();
	Object *connection = Find(h, Connection);
	Object *request = connection ? New(Request, connection) : nullptr;
	if (request && (!Narrow(verb ? verb : L"GET", request->verb, sizeof(request->verb)) ||
	                !Narrow(path ? path : L"/", request->path, sizeof(request->path)))) {
		request->kind = None;
		request = nullptr;
	}
	Unlock();
	return request ? (HINTERNET)request : FailHandle(connection ? errorInvalidParameter : errorInvalidHandle);
}
T7_EXPORT BOOL WinHttpCloseHandle(HINTERNET h)
{
	Lock();
	Object *o = nullptr;
	for (auto &candidate : objects) if ((HINTERNET)&candidate == h && candidate.kind != None) o = &candidate;
	if (o) {
		for (auto &child : objects) if (child.parent == o) child.parent = nullptr; // closing a parent orphans
		o->kind = None;
	}
	Unlock();
	return o ? 1 : Fail(errorInvalidHandle);
}
// URL_COMPONENTS (x64): size 0, scheme 8/16/20 (nScheme), host 24/32, port 36, user 40/48, password 56/64,
// path 72/80, extra 88/96. Pointers into the URL for every component whose length is non-zero.
T7_EXPORT BOOL WinHttpCrackUrl(LPCWSTR url, DWORD length, DWORD, void *components)
{
	if (!url || !components || *(DWORD *)components != 0x68) return Fail(errorInvalidParameter);
	u32 n = length ? length : WideLength(url);
	u8 *c = (u8 *)components;
	auto set = [&](u32 pointer, u32 lengthAt, const wchar_t *at, u32 count) {
		if (*(DWORD *)(c + lengthAt)) { *(const wchar_t **)(c + pointer) = at; *(DWORD *)(c + lengthAt) = count; }
	};
	u32 i = 0;
	while (i < n && url[i] != L':') ++i;
	if (i + 3 > n || url[i + 1] != L'/' || url[i + 2] != L'/') return Fail(12006); // ERROR_WINHTTP_UNRECOGNIZED_SCHEME
	bool https = i == 5 && (url[0] | 32) == L'h' && (url[1] | 32) == L't' && (url[2] | 32) == L't' &&
	             (url[3] | 32) == L'p' && (url[4] | 32) == L's';
	bool http = i == 4 && (url[0] | 32) == L'h' && (url[1] | 32) == L't' && (url[2] | 32) == L't' &&
	            (url[3] | 32) == L'p';
	if (!https && !http) return Fail(12006);
	set(8, 16, url, i);
	*(DWORD *)(c + 20) = https ? 2 : 1;
	u32 host = i + 3, end = host;
	while (end < n && url[end] != L'/' && url[end] != L':' && url[end] != L'?') ++end;
	set(24, 32, url + host, end - host);
	u32 port = https ? 443 : 80;
	if (end < n && url[end] == L':') {
		port = 0;
		for (++end; end < n && url[end] >= L'0' && url[end] <= L'9'; ++end) port = port * 10 + (url[end] - L'0');
		if (!port || port > 65535) return Fail(12005); // ERROR_WINHTTP_INVALID_URL
	}
	*(WORD *)(c + 36) = (WORD)port;
	set(40, 48, url + end, 0);
	set(56, 64, url + end, 0);
	u32 query = end;
	while (query < n && url[query] != L'?') ++query;
	set(72, 80, url + end, query - end);
	set(88, 96, url + query, n - query);
	return 1;
}
T7_EXPORT BOOL WinHttpAddRequestHeaders(HINTERNET h, LPCWSTR, DWORD, DWORD)
{
	Lock();
	Object *request = Find(h, Request);
	Unlock();
	return request ? 1 : Fail(errorInvalidHandle);
}
T7_EXPORT BOOL WinHttpSendRequest(HINTERNET h, LPCWSTR, DWORD, void *optional, DWORD optionalBytes, DWORD total,
                                 DWORD_PTR context)
{
	Lock();
	Object *r = Find(h, Request);
	BOOL ok = 0;
	DWORD error = errorInvalidHandle;
	if (r && !r->sent && optionalBytes <= uploadCapacity && total <= uploadCapacity && optionalBytes <= total + optionalBytes) {
		if (optional) memcpy(r->upload, optional, optionalBytes);
		r->uploadSize = optional ? optionalBytes : 0;
		r->uploadTotal = total > r->uploadSize ? total : r->uploadSize;
		r->context = context;
		r->sent = true;
		ok = Post(r, statusSendRequestComplete, 0, nullptr, 0);
		error = errorCannotConnect;
	} else if (r) {
		error = r->sent ? errorIncorrectHandleState : errorInvalidParameter;
	}
	Unlock();
	return ok ? 1 : Fail(error);
}
T7_EXPORT BOOL WinHttpWriteData(HINTERNET h, const void *data, DWORD size, DWORD *written)
{
	if (written) *written = 0;
	Lock();
	Object *r = Find(h, Request);
	BOOL ok = 0;
	if (r && r->sent && !r->received && data && r->uploadSize + size <= uploadCapacity) {
		memcpy(r->upload + r->uploadSize, data, size);
		r->uploadSize += size;
		ok = Post(r, statusWriteComplete, size, nullptr, 4);
	}
	Unlock();
	return ok ? 1 : Fail(r ? errorIncorrectHandleState : errorInvalidHandle);
}
T7_EXPORT BOOL WinHttpReceiveResponse(HINTERNET h, void *)
{
	Lock();
	Object *r = Find(h, Request);
	BOOL ok = 0;
	if (r && r->sent && !r->received) {
		r->received = true;
		Serve(r);
		ok = Post(r, statusResponseReceived, 0, nullptr, 4) && Post(r, statusHeadersAvailable, 0, nullptr, 0);
	}
	Unlock();
	return ok ? 1 : Fail(r ? errorIncorrectHandleState : errorInvalidHandle);
}
T7_EXPORT BOOL WinHttpQueryDataAvailable(HINTERNET h, DWORD *bytes)
{
	Lock();
	Object *r = Find(h, Request);
	BOOL ok = 0;
	if (r && r->received) {
		DWORD left = r->bodySize - r->readOffset;
		if (bytes) *bytes = left;
		ok = Post(r, statusDataAvailable, left, nullptr, 4);
	}
	Unlock();
	return ok ? 1 : Fail(r ? errorIncorrectHandleState : errorInvalidHandle);
}
T7_EXPORT BOOL WinHttpReadData(HINTERNET h, void *buffer, DWORD size, DWORD *read)
{
	if (read) *read = 0;
	Lock();
	Object *r = Find(h, Request);
	BOOL ok = 0;
	if (r && r->received && buffer) {
		DWORD left = r->bodySize - r->readOffset, count = size < left ? size : left;
		memcpy(buffer, r->body + r->readOffset, count);
		r->readOffset += count;
		ok = Post(r, statusReadComplete, 0, buffer, count);
	}
	Unlock();
	return ok ? 1 : Fail(r ? errorIncorrectHandleState : errorInvalidHandle);
}
T7_EXPORT BOOL WinHttpQueryHeaders(HINTERNET h, DWORD level, LPCWSTR name, void *buffer, DWORD *size, DWORD *index)
{
	Lock();
	Object *r = Find(h, Request);
	BOOL ok = 0;
	DWORD error = errorInvalidHandle;
	if (r && r->received && size) {
		error = errorHeaderNotFound;
		DWORD query = level & 0xFFFF;
		if ((level & queryFlagNumber) && (query == queryStatusCode || query == queryContentLength)) {
			if (!buffer || *size < 4) { *size = 4; error = errorInsufficientBuffer; }
			else { *(DWORD *)buffer = query == queryStatusCode ? r->status : r->bodySize; *size = 4; ok = 1; }
		} else if (query == queryCustom && name && (!index || !*index)) {
			if (SameWide(name, "X-Signature") && r->signature[0]) {
				Unlock();
				return PutWide(r->signature, buffer, size);
			}
			if (SameWide(name, "Content-Type")) { Unlock(); return PutWide("application/json", buffer, size); }
		}
	} else if (r) {
		error = size ? errorIncorrectHandleState : errorInvalidParameter;
	}
	Unlock();
	return ok ? 1 : Fail(error);
}
T7_EXPORT BOOL WinHttpQueryOption(HINTERNET, DWORD, void *, DWORD *size)
{ if (size) *size = 0; return Fail(12018); } // ERROR_WINHTTP_INCORRECT_HANDLE_TYPE
T7_EXPORT BOOL WinHttpSetOption(HINTERNET h, DWORD, void *, DWORD)
{
	Lock();
	bool known = false;
	for (auto &o : objects) if ((HINTERNET)&o == h && o.kind != None) known = true;
	Unlock();
	return known ? 1 : Fail(errorInvalidHandle);
}
T7_EXPORT BOOL WinHttpSetTimeouts(HINTERNET h, int, int, int, int)
{
	Lock();
	bool known = false;
	for (auto &o : objects) if ((HINTERNET)&o == h && o.kind != None) known = true;
	Unlock();
	return known ? 1 : Fail(errorInvalidHandle);
}
T7_EXPORT void *WinHttpSetStatusCallback(HINTERNET h, void *callback, DWORD, DWORD_PTR)
{
	Lock();
	Object *session = Find(h, Session);
	void *previous = (void *)~0ULL; // WINHTTP_INVALID_STATUS_CALLBACK
	if (session) { previous = (void *)session->callback; session->callback = (StatusCallback)callback; }
	Unlock();
	if (!session) SetLastError(errorInvalidHandle);
	return previous;
}
