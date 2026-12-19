// The offline GDK runtime's local content packages and Store licenses (xgameruntime.dll).
//
// The Store build's modes come as Store content packages, each an add-on product of the game (docs/content.md):
// Multiplayer is product 9N7LLT9RG1V8 (the front end's IsMpInitialStillDownloading reads its flags), Zombies and
// Campaign 9P0MP154GX38 (IsZmInitialStillDownloading, IsCpStillDownloading). The game decides a mode is there when
// its product is owned (XStoreQueryEntitledProductsAsync lists it, or the license for its package is valid) and its
// package is installed: XPackageEnumeratePackages names it, XStoreAcquireLicenseForPackageAsync licenses it, and
// XPackageMountWithUiAsync mounts it (its mount path is where the game looks for the mode's files).
//
// Both products are owned: they are the full game's (a player with only the multiplayer one is a Multiplayer Starter
// Pack owner to the game, 142222BF0, capped at level 55). Whether a mode is there is whether its package is
// installed, and here a package is installed when its files are in the game folder (the multiplayer package when
// zone\mp_common.ff is there, the zombies/campaign one when zone\zm_common.ff or zone\cp_common.ff is); it mounts
// at the game folder itself. Nothing is downloaded, bought or checked with any service: the files the player put in
// the game folder are the content, as an installed package would be. Every other Store operation (prices, purchases,
// consumables, UI) reports E_NOTIMPL, as before.
//
// Slot orders: xodus-gaming/xgameruntime-docs (COM/XPackageImpl, COM/XStoreImpl). Structures: the GDK's
// XPackageDetails and XStoreProduct (the game reads XPackageDetails::packageIdentifier at 0 and storeId at 0x30,
// XStoreProduct::storeId at 0).
#include "gdk_local.h"

extern "C" __declspec(dllimport) unsigned long GetModuleFileNameW(void *, wchar_t *, unsigned long);
extern "C" __declspec(dllimport) unsigned long GetFileAttributesW(const wchar_t *);
extern "C" __declspec(dllimport) void OutputDebugStringA(const char *);

namespace
{
struct Content
{
	const char *storeId, *packageIdentifier, *displayName;
	const wchar_t *probes[2];
};
const Content catalog[] = {
	{"9N7LLT9RG1V8", "T7Local.Multiplayer", "Multiplayer", {L"zone\\mp_common.ff", nullptr}},
	{"9P0MP154GX38", "T7Local.ZombiesCampaign", "Zombies and Campaign", {L"zone\\zm_common.ff", L"zone\\cp_common.ff"}},
};
constexpr u32 contentCount = sizeof(catalog) / sizeof(*catalog);

// Probed once: the game folder (UTF-8, for mount paths) and which packages are there.
u32 probed;
char folder[1040];
bool present[contentCount];

bool Equal(const char *a, const char *b)
{
	if (!a || !b)
		return false;
	while (*a && *a == *b)
		++a, ++b;
	return *a == *b;
}

void Probe()
{
	if (__atomic_load_n(&probed, __ATOMIC_ACQUIRE) == 2)
		return;
	u32 expected = 0;
	if (!__atomic_compare_exchange_n(&probed, &expected, 1u, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
	{
		while (__atomic_load_n(&probed, __ATOMIC_ACQUIRE) != 2) {}
		return;
	}
	wchar_t path[520];
	unsigned long n = GetModuleFileNameW(nullptr, path, 520);
	if (n && n < 520)
	{
		while (n && path[n - 1] != L'\\' && path[n - 1] != L'/')
			--n;
		path[n] = 0;
		// the folder in UTF-8, without its trailing separator
		u32 o = 0;
		for (unsigned long i = 0; i + 1 < n && o + 4 < sizeof(folder); ++i)
		{
			u32 c = path[i];
			if (c >= 0xD800 && c < 0xDC00 && i + 2 < n && path[i + 1] >= 0xDC00 && path[i + 1] < 0xE000)
				c = 0x10000 + ((c - 0xD800) << 10) + (path[++i] - 0xDC00);
			if (c < 0x80)
				folder[o++] = (char)c;
			else if (c < 0x800)
				folder[o++] = (char)(0xC0 | c >> 6), folder[o++] = (char)(0x80 | (c & 0x3F));
			else if (c < 0x10000)
				folder[o++] = (char)(0xE0 | c >> 12), folder[o++] = (char)(0x80 | (c >> 6 & 0x3F)),
				folder[o++] = (char)(0x80 | (c & 0x3F));
			else
				folder[o++] = (char)(0xF0 | c >> 18), folder[o++] = (char)(0x80 | (c >> 12 & 0x3F)),
				folder[o++] = (char)(0x80 | (c >> 6 & 0x3F)), folder[o++] = (char)(0x80 | (c & 0x3F));
		}
		folder[o] = 0;
		for (u32 i = 0; i < contentCount; ++i)
			for (const wchar_t *probe : catalog[i].probes)
			{
				if (!probe || present[i])
					continue;
				wchar_t file[560];
				u32 k = 0;
				for (; k < n; ++k)
					file[k] = path[k];
				for (u32 j = 0; probe[j] && k + 1 < 560; ++j)
					file[k++] = probe[j];
				file[k] = 0;
				present[i] = GetFileAttributesW(file) != 0xFFFFFFFFu;
			}
	}
	for (u32 i = 0; i < contentCount; ++i)
		if (present[i])
		{
			OutputDebugStringA("T7GDK:LOCAL_CONTENT_PACKAGE");
			OutputDebugStringA(catalog[i].packageIdentifier);
		}
	__atomic_store_n(&probed, 2u, __ATOMIC_RELEASE);
}

int Installed(const char *packageIdentifier)
{
	Probe();
	for (u32 i = 0; i < contentCount; ++i)
		if (present[i] && Equal(packageIdentifier, catalog[i].packageIdentifier))
			return (int)i;
	return -1;
}

// Handles are tagged pointers into these tables, so a handle from elsewhere is refused.
struct Mount
{
	u32 magic, index;
};
struct License
{
	u32 magic, index;
};
struct Query
{
	u32 magic;
};
constexpr u32 mountMagic = 0x544D4E54, licenseMagic = 0x544C4943, queryMagic = 0x54505251, contextMagic = 0x54435458;
Mount mounts[contentCount] = {{mountMagic, 0}, {mountMagic, 1}};
License licenses[contentCount] = {{licenseMagic, 0}, {licenseMagic, 1}};
Query query = {queryMagic};
struct Context
{
	u32 magic;
};
Context context = {contextMagic};

// ---- XPackage ----

// XPackageDetails, as the GDK lays it out.
struct PackageDetails
{
	const char *packageIdentifier;
	u64 version;
	u32 kind;
	const char *displayName, *description, *publisher, *storeId;
	bool installing;
	u32 index, count;
	bool ageRestricted;
	const char *titleId;
};
static_assert(__builtin_offsetof(PackageDetails, storeId) == 0x30, "XPackageDetails");
typedef bool PackageCallback(void *context, const PackageDetails *details);

// XPackageEnumeratePackages(kind, scope, context, callback): the content packages in the game folder. The game itself
// is not a package (XPackageIsPackagedProcess is false), so XPackageKind::Game lists none.
HRESULT EnumeratePackages(GdkInterface *, u32 kind, u32 scope, void *callerContext, PackageCallback *callback)
{
	if (!callback || kind > 1 || scope > 1)
		return GDK_E_INVALIDARG;
	if (kind != 1)
		return GDK_S_OK;
	Probe();
	u32 count = 0;
	for (u32 i = 0; i < contentCount; ++i)
		count += present[i];
	u32 n = 0;
	for (u32 i = 0; i < contentCount; ++i)
	{
		if (!present[i])
			continue;
		const PackageDetails details = {catalog[i].packageIdentifier, 0, 1, catalog[i].displayName, "", "Activision",
		                                catalog[i].storeId, false, n++, count, false, ""};
		if (!callback(callerContext, &details))
			break;
	}
	return GDK_S_OK;
}

// XPackageMountWithUiAsync / Result: an installed package mounts at the game folder.
HRESULT MountAsync(GdkInterface *, const char *packageIdentifier, XAsyncBlock *block)
{
	int i = Installed(packageIdentifier);
	if (i < 0)
		return GDK_E_NOT_FOUND;
	return T7LocalBeginCompletion(block, kLocalMountIdentity, reinterpret_cast<u64>(&mounts[i]));
}

HRESULT MountResult(GdkInterface *, XAsyncBlock *block, Mount **out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = nullptr;
	u64 payload;
	HRESULT hr = T7LocalTakeCompletion(block, kLocalMountIdentity, &payload);
	if (hr >= 0)
		*out = reinterpret_cast<Mount *>(payload);
	return hr;
}

bool ValidMount(const Mount *m) { return m && m >= mounts && m < mounts + contentCount && m->magic == mountMagic; }

HRESULT MountPathSize(GdkInterface *, Mount *m, size_t *size)
{
	if (!size)
		return GDK_E_POINTER;
	if (!ValidMount(m))
		return GDK_E_INVALIDARG;
	*size = Gdk_StrLen(folder) + 1;
	return GDK_S_OK;
}

HRESULT MountPath(GdkInterface *, Mount *m, size_t size, char *path)
{
	if (!path)
		return GDK_E_POINTER;
	if (!ValidMount(m))
		return GDK_E_INVALIDARG;
	size_t n = Gdk_StrLen(folder) + 1;
	if (size < n)
		return GDK_E_NOT_SUFFICIENT_BUFFER;
	Gdk_Copy(path, folder, n);
	return GDK_S_OK;
}

void CloseMount(GdkInterface *, Mount *) {}

// ---- XStore ----

HRESULT CreateContext(GdkInterface *, void *user, Context **out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = &context;
	return GDK_S_OK;
}

void CloseContext(GdkInterface *, Context *) {}

bool ValidContext(const Context *c) { return c == &context; }

// XStoreQueryEntitledProductsAsync(context, kinds, maxItems, async): the full game's add-ons, installed or not. They
// are durables (XStoreProductKind 2).
HRESULT EntitledAsync(GdkInterface *, Context *c, u32 kinds, u32 maxItems, XAsyncBlock *block)
{
	if (!ValidContext(c))
		return GDK_E_INVALIDARG;
	return T7LocalBeginCompletion(block, kLocalProductsIdentity, (kinds & 2u) ? 1 : 0);
}

// The query handle; which products it lists is in its async result (1: the installed durables, 0: none).
u32 queryListsDurables;
HRESULT EntitledResult(GdkInterface *, XAsyncBlock *block, Query **out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = nullptr;
	u64 payload;
	HRESULT hr = T7LocalTakeCompletion(block, kLocalProductsIdentity, &payload);
	if (hr >= 0)
	{
		__atomic_store_n(&queryListsDurables, (u32)payload, __ATOMIC_RELEASE);
		*out = &query;
	}
	return hr;
}

// XStoreProduct, as the GDK lays it out up to what anything reads: the strings, the kind, then the rest zero.
struct Product
{
	const char *storeId, *title, *description, *language, *inAppOfferToken;
	char *linkUri;
	u32 productKind;
	u8 rest[0x100];
};
typedef bool ProductCallback(const Product *product, void *context);

HRESULT EnumerateProducts(GdkInterface *, Query *q, void *callerContext, ProductCallback *callback)
{
	if (q != &query || !callback)
		return GDK_E_INVALIDARG;
	if (!__atomic_load_n(&queryListsDurables, __ATOMIC_ACQUIRE))
		return GDK_S_OK;
	for (u32 i = 0; i < contentCount; ++i)
	{
		Product product{};
		product.storeId = catalog[i].storeId;
		product.title = catalog[i].displayName;
		product.description = product.language = product.inAppOfferToken = "";
		product.productKind = 2;
		if (!callback(&product, callerContext))
			break;
	}
	return GDK_S_OK;
}

bool HasMorePages(GdkInterface *, Query *) { return false; }
void CloseQuery(GdkInterface *, Query *) {}

// XStoreAcquireLicenseForPackageAsync / Result / IsLicenseValid: an installed package's license is valid.
HRESULT LicenseAsync(GdkInterface *, Context *c, const char *packageIdentifier, XAsyncBlock *block)
{
	if (!ValidContext(c))
		return GDK_E_INVALIDARG;
	int i = Installed(packageIdentifier);
	if (i < 0)
		return GDK_E_NOT_FOUND;
	return T7LocalBeginCompletion(block, kLocalLicenseIdentity, reinterpret_cast<u64>(&licenses[i]));
}

HRESULT LicenseResult(GdkInterface *, XAsyncBlock *block, License **out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = nullptr;
	u64 payload;
	HRESULT hr = T7LocalTakeCompletion(block, kLocalLicenseIdentity, &payload);
	if (hr >= 0)
		*out = reinterpret_cast<License *>(payload);
	return hr;
}

bool LicenseValid(GdkInterface *, License *l)
{
	return l && l >= licenses && l < licenses + contentCount && l->magic == licenseMagic;
}

void CloseLicense(GdkInterface *, License *) {}

HRESULT NotImplemented() { return GDK_E_NOTIMPL; }

HRESULT StoreQueryInterface(GdkInterface *self, const void *, void **out)
{
	if (!out)
		return GDK_E_POINTER;
	*out = self;
	return GDK_S_OK;
}
u32 AddRef(GdkInterface *) { return 2; }
u32 Release(GdkInterface *) { return 1; }

#define V(f) reinterpret_cast<void *>(f)
#define N V(NotImplemented)
// IUnknown, IXStoreImpl (3..69), IXStoreImpl2 (70), IXStoreImpl3 (71, 72), IXStoreImpl4 (73..76), IXStoreImpl5 (77..81).
void *const storeSlots[82] = {
	V(StoreQueryInterface), V(AddRef), V(Release),
	V(CreateContext), V(CloseContext), N, N, N, N, V(EntitledAsync), V(EntitledResult), N, N, N, N,
	V(EnumerateProducts), V(HasMorePages), N, N, V(CloseQuery),
	V(LicenseAsync), V(LicenseResult), V(LicenseValid), V(CloseLicense),
	N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N,
	N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N};
#undef N
#undef V
GdkInterface localStore = {storeSlots};

struct Guid
{
	u32 a;
	unsigned short b, c;
	u8 d[8];
};
constexpr Guid storeClass = {0x0dd112ac, 0x7c24, 0x448c, {0xb9, 0x2b, 0x39, 0x60, 0xfb, 0x5b, 0xd3, 0x0c}};
// The interfaces of XStoreImpl the game may ask for: IXStoreImpl (the class id), 2, 3, 4, 5.
constexpr Guid storeInterfaces[] = {
	{0x0dd112ac, 0x7c24, 0x448c, {0xb9, 0x2b, 0x39, 0x60, 0xfb, 0x5b, 0xd3, 0x0c}},
	{0x60b09f4e, 0x1b85, 0x45b1, {0x82, 0x6c, 0x16, 0x91, 0x18, 0xe2, 0x30, 0xe1}},
	{0x2d42fea5, 0xe71d, 0x4b76, {0x97, 0xcd, 0xc5, 0x0a, 0xfb, 0xb3, 0xae, 0x5d}},
	{0xde3dbdd4, 0x0b37, 0x4bdb, {0xa1, 0x0e, 0xac, 0xf3, 0xa3, 0x54, 0xd0, 0x6a}},
	{0x5c48dedf, 0x0b67, 0x4492, {0xa4, 0xb5, 0x68, 0x29, 0xb8, 0xe7, 0x96, 0xe1}},
};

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

// For gdk_package.cpp's XPackage vtable.
void *T7LocalPackageSlot(u32 slot)
{
	switch (slot)
	{
	case 24: return reinterpret_cast<void *>(MountPathSize);
	case 25: return reinterpret_cast<void *>(MountPath);
	case 26: return reinterpret_cast<void *>(CloseMount);
	case 28: case 35: case 39: return reinterpret_cast<void *>(EnumeratePackages);
	case 37: return reinterpret_cast<void *>(MountAsync);
	case 38: return reinterpret_cast<void *>(MountResult);
	default: return nullptr;
	}
}

// The XStore object for QueryApiImpl, or null.
GdkInterface *T7LocalStoreInterface(const void *classId, const void *interfaceId)
{
	if (!Same(storeClass, classId))
		return nullptr;
	for (const Guid &g : storeInterfaces)
		if (Same(g, interfaceId))
			return &localStore;
	return nullptr;
}
