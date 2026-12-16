// enhanced/offline/gdk_local_user.cpp: the offline GDK runtime's one local player (docs/enhanced-build.md).
//
// The game needs a signed-in user to have an identity at all: its sign-in completion (141EEBCB0) takes the user from
// XUserAddResult and its id from XUserGetId (into 1548F7458), and without one every local session runs as
// "anonymous" with a zero id. The front end's own server then can't match the client's netchan acknowledgements to
// the channel it opened for it, so its first reliable message is never acknowledged and no snapshot follows (the
// client times out with EXE_ERR_SERVER_TIMEOUT).
//
// The player is the local profile (enhanced/direct: the game folder's players\profile.json, made on the first start,
// or the command line's +direct_player): signed in, every privilege, its id and name. Not an Xbox account: no token
// is issued for any service and nothing here talks to the network. Without a profile there is no user.
//
// From lizardpeter/modern-warfare-3-decomp (enhanced/gdk/gdk_local_user.cpp), which has the same interface versions;
// the DemonWare token and HTTP security parts are left out (BO3 has no local DemonWare).
#include "gdk_local.h"
#include "../direct/profile.h"

namespace
{
HRESULT QueryInterface(GdkInterface *, const void *, void **out)
{
	if (out)
		*out = nullptr;
	return GDK_E_NOINTERFACE;
}
u32 AddRef(GdkInterface *) { return 1; }
u32 Release(GdkInterface *) { return 1; }

constexpr u64 kLocalId = 1;
struct Profile
{
	u32 references;
};
Profile profile{};
using Handle = Profile *;

// What an XAsyncBlock holds while a local operation's result waits to be taken (its 32 internal bytes).
constexpr u64 kMarker = 0x5437474B4C4F4341ull;  // "T7GKLOCA"
// A completed local operation whose result was taken: XAsyncGetStatus still answers its result, as the GDK's does,
// and the block can start another operation.
constexpr u64 kTakenMarker = 0x5437474B54414B4Eull;  // "T7GKTAKN"
const char kAddIdentity[] = "T7LocalProfileAdd";
const char kTokenIdentity[] = "T7LocalDemonwareToken";
const char kSecurityIdentity[] = "T7LocalDemonwareSecurity";

// The token the game attaches to its Demonware auth request. It goes only to the local Demonware service in the
// enhanced DLL (docs/demonware.md), which issues its own tickets and doesn't read it: a placeholder, not a credential
// for any real service.
constexpr char kTokenText[] = "T7-LOCAL-DEMONWARE-NOT-A-CREDENTIAL";
constexpr char kSignatureText[] = "T7-LOCAL-DEMONWARE-NOT-A-SIGNATURE";
struct TokenData
{
	size_t tokenSize, signatureSize;
	const char *token, *signature;
};
static_assert(sizeof(TokenData) == 32, "XUserGetTokenAndSignatureData");
constexpr size_t kTokenBytes = sizeof(TokenData) + sizeof(kTokenText) + sizeof(kSignatureText);
struct Completion
{
	u64 tag;
	const void *identity;
	HRESULT result;
	u32 size;
	u64 payload;
};
static_assert(sizeof(Completion) == 32, "local completion");
static_assert(sizeof(XAsyncBlock::internal) == 32, "XAsyncBlock");

bool Read(XAsyncBlock *block, Completion &c)
{
	if (!block)
		return false;
	Gdk_Copy(&c, block->internal, sizeof(c));
	return (c.tag == kMarker || c.tag == kTakenMarker) && (c.identity == kAddIdentity || c.identity == kTokenIdentity ||
	                             c.identity == kSecurityIdentity || c.identity == kLocalMountIdentity ||
	                             c.identity == kLocalProductsIdentity || c.identity == kLocalLicenseIdentity);
}

void Completed(void *context, bool)
{
	// The operation finished before its notification was queued; the queue ending doesn't undo it.
	auto *block = static_cast<XAsyncBlock *>(context);
	if (block->callback)
		block->callback(block);
}

HRESULT BeginCompletion(XAsyncBlock *block, const void *kind, u32 size, u64 payload)
{
	if (!block)
		return GDK_E_POINTER;
	Completion old{};
	if (Read(block, old) && old.tag == kMarker)
		return GDK_E_INVALIDARG;
	Completion c{kMarker, kind, GDK_S_OK, size, payload};
	XTaskQueueHandle queue = nullptr;
	if (block->queue)
	{
		HRESULT hr = LocalQueueDuplicate(nullptr, block->queue, &queue);
		if (hr < 0)
			return hr;
	}
	else if (block->callback && !LocalQueueCurrent(nullptr, &queue))
		return GDK_E_NOTIMPL;
	Gdk_Copy(block->internal, &c, sizeof(c));
	HRESULT hr = GDK_S_OK;
	if (block->callback)
	{
		hr = LocalQueueSubmit(nullptr, queue, 1 /* completion port */, block, Completed);
		if (hr < 0)
			Gdk_Zero(block->internal, sizeof(block->internal));
	}
	if (queue)
		LocalQueueClose(nullptr, queue);
	return hr;
}

bool HaveProfile() { return T7DirectPlayerId(0) != 0; }

bool Retain(bool existing)
{
	u32 n = __atomic_load_n(&profile.references, __ATOMIC_ACQUIRE);
	do
	{
		if ((existing && !n) || n == 0xffffffffu)
			return false;
	} while (!__atomic_compare_exchange_n(&profile.references, &n, n + 1, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
	return true;
}

bool Valid(Handle h) { return h == &profile && __atomic_load_n(&profile.references, __ATOMIC_ACQUIRE); }

// XUserAddAsync: the local profile, at once (any options: there is one user and no sign-in UI).
HRESULT AddAsync(GdkInterface *, u32 options, XAsyncBlock *block)
{
	if (!block)
		return GDK_E_POINTER;
	if ((options & ~7u) || ((options & 1u) && (options & 6u)))
		return GDK_E_INVALIDARG;
	if (!HaveProfile())
		return GDK_E_NOINTERFACE;
	return BeginCompletion(block, kAddIdentity, sizeof(Handle), reinterpret_cast<u64>(&profile));
}

HRESULT AddResult(GdkInterface *, XAsyncBlock *block, Handle *out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = nullptr;
	Completion c{};
	if (!Read(block, c) || c.identity != kAddIdentity)
		return GDK_E_INVALIDARG;
	if (c.size != sizeof(Handle) || !Retain(false))
		return GDK_E_FAIL;
	*out = &profile;
	Gdk_Zero(block->internal, sizeof(block->internal));
	return GDK_S_OK;
}

// XAsyncGetStatus / XAsyncGetResultSize for the local operations.
HRESULT Status(GdkInterface *, XAsyncBlock *block, bool)
{
	Completion c{};
	return Read(block, c) ? c.result : GDK_E_INVALIDARG;
}

HRESULT Size(GdkInterface *, XAsyncBlock *block, size_t *out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = 0;
	Completion c{};
	if (!Read(block, c))
		return GDK_E_INVALIDARG;
	*out = c.size;
	return c.result;
}

void Cancel(GdkInterface *, XAsyncBlock *) {}  // completed at submission: nothing to cancel

HRESULT Duplicate(GdkInterface *, Handle h, Handle *out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = nullptr;
	if (h != &profile || !Retain(true))
		return GDK_E_INVALIDARG;
	*out = h;
	return GDK_S_OK;
}

void Close(GdkInterface *, Handle h)
{
	if (h != &profile)
		return;
	u32 n = __atomic_load_n(&profile.references, __ATOMIC_ACQUIRE);
	while (n && !__atomic_compare_exchange_n(&profile.references, &n, n - 1, false, __ATOMIC_ACQ_REL,
	                                         __ATOMIC_ACQUIRE))
	{
	}
}

int Compare(GdkInterface *, Handle a, Handle b)
{
	auto x = reinterpret_cast<u64>(a), y = reinterpret_cast<u64>(b);
	return x == y ? 0 : x < y ? -1 : 1;
}

HRESULT MaxUsers(GdkInterface *, u32 *out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = 1;
	return GDK_S_OK;
}

HRESULT LocalId(GdkInterface *, Handle h, u64 *out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = 0;
	if (!Valid(h))
		return GDK_E_INVALIDARG;
	*out = kLocalId;
	return GDK_S_OK;
}

HRESULT FindLocal(GdkInterface *, u64 id, Handle *out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = nullptr;
	if (id != kLocalId || !Retain(true))
		return GDK_E_NOT_FOUND;
	*out = &profile;
	return GDK_S_OK;
}

// XUserGetId: the profile's id, the key the game's sessions and netchan know the player by.
HRESULT GetId(GdkInterface *, Handle h, u64 *out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = 0;
	if (!Valid(h))
		return GDK_E_INVALIDARG;
	*out = T7DirectPlayerId(0);
	return GDK_S_OK;
}

HRESULT FindAccount(GdkInterface *, u64 id, Handle *out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = nullptr;
	if (!id || id != T7DirectPlayerId(0) || !Retain(true))
		return GDK_E_NOT_FOUND;
	*out = &profile;
	return GDK_S_OK;
}

HRESULT IsGuest(GdkInterface *, Handle h, bool *out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = false;
	return Valid(h) ? GDK_S_OK : GDK_E_INVALIDARG;
}

HRESULT State(GdkInterface *, Handle h, u32 *out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = 0;  // XUserState::SignedIn, for as long as the handle lives
	return Valid(h) ? GDK_S_OK : GDK_E_INVALIDARG;
}

HRESULT Age(GdkInterface *, Handle h, u32 *out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = 0;  // Unknown
	return Valid(h) ? GDK_S_OK : GDK_E_INVALIDARG;
}

// Privileges are restrictions an Xbox account's settings impose; the local profile has none.
HRESULT CheckPrivilege(GdkInterface *, Handle h, u32, u32, bool *allowed, u32 *reason)
{
	if (!allowed)
		return GDK_E_POINTER;
	*allowed = false;
	if (reason)
		*reason = 0;
	if (!Valid(h))
		return GDK_E_INVALIDARG;
	*allowed = true;
	return GDK_S_OK;
}

// XUserGetGamertag: the profile's name for every kind but 2 (the modern suffix, which a local name doesn't have).
HRESULT Gamertag(GdkInterface *, Handle h, u32 kind, size_t capacity, char *out, size_t *used)
{
	if (used)
		*used = 0;
	if (!Valid(h) || kind > 3)
		return GDK_E_INVALIDARG;
	const char *name = kind == 2 ? "" : T7DirectPlayerName(0);
	const size_t count = Gdk_StrLen(name) + 1;
	if (used)
		*used = count;
	if (capacity < count)
		return GDK_E_NOT_SUFFICIENT_BUFFER;
	if (!out)
		return GDK_E_POINTER;
	Gdk_Copy(out, name, count);
	return GDK_S_OK;
}

bool StartsWith(const char *s, const char *prefix)
{
	while (*prefix)
		if (*s++ != *prefix++)
			return false;
	return true;
}

// XUserGetTokenAndSignatureAsync: only the Demonware auth request gets a token (a POST to the auth host, retail or
// development; the library picks by the console's sandbox). Any other URL has none, as for a user Xbox services
// don't know.
HRESULT TokenAsync(GdkInterface *, Handle h, u32, const char *method, const char *url, size_t, const void *, size_t,
                   const void *, XAsyncBlock *block)
{
	if (!block)
		return GDK_E_POINTER;
	if (!Valid(h) || !method || !url || !StartsWith(method, "POST") || method[4])
		return GDK_E_NOINTERFACE;
	if (!StartsWith(url, "https://auth3.prod.demonware.net") && !StartsWith(url, "https://auth3.dev.demonware.net"))
		return GDK_E_NOINTERFACE;
	const char *rest = url + (url[14] == 'p' ? sizeof("https://auth3.prod.demonware.net") - 1
	                                          : sizeof("https://auth3.dev.demonware.net") - 1);
	if (*rest && *rest != '/')
		return GDK_E_NOINTERFACE;
	return BeginCompletion(block, kTokenIdentity, static_cast<u32>(kTokenBytes), 0);
}

HRESULT TokenSize(GdkInterface *, XAsyncBlock *block, size_t *out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = 0;
	Completion c{};
	if (!Read(block, c) || c.identity != kTokenIdentity)
		return GDK_E_INVALIDARG;
	*out = c.size;
	return c.result;
}

HRESULT TokenResult(GdkInterface *, XAsyncBlock *block, size_t capacity, void *buffer, void **out, size_t *used)
{
	if (out)
		*out = nullptr;
	if (used)
		*used = 0;
	if (!out)
		return GDK_E_POINTER;
	Completion c{};
	if (!Read(block, c) || c.identity != kTokenIdentity)
		return GDK_E_INVALIDARG;
	if (capacity < kTokenBytes)
		return GDK_E_NOT_SUFFICIENT_BUFFER;
	if (!buffer)
		return GDK_E_POINTER;
	char *bytes = static_cast<char *>(buffer);
	char *t = bytes + sizeof(TokenData), *sig = t + sizeof(kTokenText);
	TokenData data{sizeof(kTokenText), sizeof(kSignatureText), t, sig};
	Gdk_Copy(bytes, &data, sizeof(data));
	Gdk_Copy(t, kTokenText, sizeof(kTokenText));
	Gdk_Copy(sig, kSignatureText, sizeof(kSignatureText));
	*out = buffer;
	if (used)
		*used = kTokenBytes;
	Gdk_Zero(block->internal, sizeof(block->internal));
	return GDK_S_OK;
}

// XNetworkingQuerySecurityInformationForUrlUtf16Async and its results, for Demonware's HTTP worker, which asks before
// each request (bdHTTPWorkerWinHTTPImpl::QuerySecurityInformation). Only for the hosts the local Demonware service in
// the package's winhttp.dll answers (enhanced/offline/winhttp_stub.cpp): TLS 1.2 and no certificate pins, since no
// certificate is ever presented in process. Any other URL is refused as before.
struct SecurityInformation
{
	u32 enabledHttpSecurityProtocolFlags, thumbprintCount;
	void *thumbprints;
};
static_assert(sizeof(SecurityInformation) == 16, "XNetworkingSecurityInformation");
bool WideStartsWith(const wchar_t *s, const char *prefix)
{
	while (*prefix && *s == static_cast<wchar_t>(static_cast<u8>(*prefix)))
		++s, ++prefix;
	return !*prefix && (!*s || *s == L'/' || *s == L':');
}
bool LocalServiceUrl(const wchar_t *url)
{
	static const char *const hosts[] = {"https://auth3.prod.demonware.net", "https://auth3.dev.demonware.net",
	                                    "https://ops3-pc-qbl.prod.demonware.net", "https://t7-pc-qbl.dev.demonware.net",
	                                    "https://dev.umbrella.demonware.net", "https://cert.umbrella.demonware.net",
	                                    "https://prod.umbrella.demonware.net"};
	for (const char *host : hosts)
		if (url && WideStartsWith(url, host))
			return true;
	return false;
}
HRESULT SecurityAsync(GdkInterface *, const wchar_t *url, XAsyncBlock *block)
{
	if (!block)
		return GDK_E_POINTER;
	if (!LocalServiceUrl(url))
		return GDK_E_NOINTERFACE;
	return BeginCompletion(block, kSecurityIdentity, sizeof(SecurityInformation), 0);
}
HRESULT SecuritySize(GdkInterface *, XAsyncBlock *block, size_t *out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = 0;
	Completion c{};
	if (!Read(block, c) || c.identity != kSecurityIdentity)
		return GDK_E_INVALIDARG;
	*out = c.size;
	return c.result;
}
HRESULT SecurityResult(GdkInterface *, XAsyncBlock *block, size_t capacity, size_t *used, void *buffer, void **out)
{
	if (out)
		*out = nullptr;
	if (used)
		*used = 0;
	if (!out)
		return GDK_E_POINTER;
	Completion c{};
	if (!Read(block, c) || c.identity != kSecurityIdentity)
		return GDK_E_INVALIDARG;
	if (capacity < sizeof(SecurityInformation))
		return GDK_E_NOT_SUFFICIENT_BUFFER;
	if (!buffer)
		return GDK_E_POINTER;
	SecurityInformation info{0x800 /* TLS 1.2 */, 0, nullptr};
	Gdk_Copy(buffer, &info, sizeof(info));
	*out = buffer;
	if (used)
		*used = sizeof(info);
	Gdk_Zero(block->internal, sizeof(block->internal));
	return GDK_S_OK;
}

// The local profile never changes (no sign-out, gamertag or privilege change): a registration is accepted and never
// called.
u64 changeTokens;
HRESULT RegisterChange(GdkInterface *, XTaskQueueHandle, void *, void *callback, XTaskQueueRegistrationToken *out)
{
	if (!out || !callback)
	{
		if (out)
			out->token = 0;
		return GDK_E_INVALIDARG;
	}
	out->token = __atomic_add_fetch(&changeTokens, 1u, __ATOMIC_ACQ_REL);
	return GDK_S_OK;
}
void UnregisterChange(GdkInterface *, u64) {}
bool IsStoreUser(GdkInterface *, Handle) { return false; }

// Sign-in UI, pictures and the rest: none.
HRESULT Unavailable() { return GDK_E_NOINTERFACE; }
void Noop() {}

#define V(f) reinterpret_cast<void *>(f)
#define U V(Unavailable)
void *const userSlots[] = {
	V(QueryInterface), V(AddRef), V(Release),
	V(Duplicate), V(Close), V(Compare), V(MaxUsers), V(AddAsync), V(AddResult),
	V(LocalId), V(FindLocal), V(GetId), V(FindAccount), V(IsGuest), V(State), U,
	U, U, U, V(Age), V(CheckPrivilege), U, U, V(TokenAsync), V(TokenSize), V(TokenResult),
	U, U, U, U, U, U, U, V(RegisterChange), V(UnregisterChange), U, U, U, U, U, U, U, V(IsStoreUser)};
static_assert(sizeof(userSlots) / sizeof(*userSlots) == 0x150 / 8 + 1, "XUser slots");
void *const tagSlots[] = {V(QueryInterface), V(AddRef), V(Release), V(Gamertag)};
void *const asyncSlots[] = {
	V(QueryInterface), V(AddRef), V(Release),
	V(Status), V(Size), V(Cancel), U, U, U, U, V(Noop), U,
	V(LocalQueueCreate), V(LocalQueueComposite), V(LocalQueuePort), V(LocalQueueDuplicate), V(LocalQueueDispatch),
	V(LocalQueueClose), V(LocalQueueSubmit), V(LocalQueueDelay), U, U, V(LocalQueueTerminate), U, U,
	V(LocalQueueCurrent), V(LocalQueueSetCurrent), U, U, V(Noop)};
static_assert(sizeof(asyncSlots) / sizeof(*asyncSlots) == 0xe8 / 8 + 1, "XAsync slots");
// XNetworking: the security-information query only (slots 0x58, 0x60, 0x68); the highest slot the EXE uses is 0x88.
void *const networkingSlots[] = {
	V(QueryInterface), V(AddRef), V(Release), U, U, U, U, U, U, U, U,
	V(SecurityAsync), V(SecuritySize), V(SecurityResult), U, U, U, U};
static_assert(sizeof(networkingSlots) / sizeof(*networkingSlots) == 0x88 / 8 + 1, "XNetworking slots");
#undef U
#undef V

GdkInterface localUser = {userSlots};
GdkInterface localGamertag = {tagSlots};
GdkInterface localAsync = {asyncSlots};
GdkInterface localNetworking = {networkingSlots};

struct Guid
{
	u32 a;
	unsigned short b, c;
	u8 d[8];
};
constexpr Guid userIid = {0x01acd177, 0x91f9, 0x4763, {0xa3, 0x8e, 0xcc, 0xbb, 0x55, 0xce, 0x32, 0xe0}};
constexpr Guid userClass = {0x079415e3, 0x6727, 0x437f, {0x8e, 0x9d, 0x8f, 0x8f, 0x9b, 0x24, 0x39, 0xf7}};
constexpr Guid tagClass = {0xcef4fac0, 0x7676, 0x4a94, {0xa1, 0x19, 0x4c, 0x43, 0xf9, 0xeb, 0x5b, 0x74}};
constexpr Guid networkingFirst = {0x37e56907, 0x2f10, 0x41e8, {0xb7, 0x2f, 0x36, 0xed, 0xb1, 0x85, 0x33, 0x1a}};
constexpr Guid networkingSecond = {0xbf2346b2, 0x39af, 0x4658, {0xb5, 0xea, 0x44, 0x71, 0x3c, 0x7e, 0x83, 0xb3}};
constexpr Guid asyncIid = {0x073b7dcb, 0x1fcf, 0x4030, {0x94, 0xbe, 0xe3, 0xc9, 0xeb, 0x62, 0x34, 0x28}};

bool Same(const Guid &want, const void *have)
{
	if (!have)
		return false;
	const u8 *a = reinterpret_cast<const u8 *>(&want), *b = static_cast<const u8 *>(have);
	for (u32 i = 0; i < sizeof(Guid); ++i)
		if (a[i] != b[i])
			return false;
	return true;
}
}  // namespace

// QueryApiImpl's first GUID is the interface, the second the class (the same order MW3's runtime reads them in).
GdkInterface *T7LocalGdkInterface(const void *first, const void *second)
{
	if (Same(userIid, first) && Same(userClass, second))
		return HaveProfile() ? &localUser : nullptr;
	if (Same(userIid, first) && Same(tagClass, second))
		return HaveProfile() ? &localGamertag : nullptr;
	if (Same(asyncIid, first) && Same(asyncIid, second))
		return &localAsync;
	if (Same(networkingFirst, first) && Same(networkingSecond, second))
		return &localNetworking;
	return nullptr;
}

void Gdk_Copy(void *dst, const void *src, size_t n)
{
	volatile u8 *d = static_cast<u8 *>(dst);
	const u8 *s = static_cast<const u8 *>(src);
	while (n--)
		*d++ = *s++;
}

void Gdk_Zero(void *dst, size_t n)
{
	volatile u8 *d = static_cast<u8 *>(dst);
	while (n--)
		*d++ = 0;
}

size_t Gdk_StrLen(const char *s)
{
	size_t n = 0;
	while (s && s[n])
		++n;
	return n;
}

// The completion plumbing for the other local operations (gdk_store.cpp: package mounts, Store queries, licenses).
const char kLocalMountIdentity[] = "T7LocalPackageMount";
const char kLocalProductsIdentity[] = "T7LocalStoreProducts";
const char kLocalLicenseIdentity[] = "T7LocalStoreLicense";

HRESULT T7LocalBeginCompletion(XAsyncBlock *block, const char *kind, u64 payload)
{
	return BeginCompletion(block, kind, sizeof(u64), payload);
}

HRESULT T7LocalTakeCompletion(XAsyncBlock *block, const char *kind, u64 *payload)
{
	if (!payload)
		return GDK_E_POINTER;
	*payload = 0;
	Completion c{};
	if (!Read(block, c) || c.tag != kMarker || c.identity != kind)
		return GDK_E_INVALIDARG;
	*payload = c.payload;
	c.tag = kTakenMarker;
	c.payload = 0;
	Gdk_Copy(block->internal, &c, sizeof(c));
	return GDK_S_OK;
}
