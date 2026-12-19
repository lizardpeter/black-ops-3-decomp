// The offline GDK runtime's local interfaces (xgameruntime.dll): one local player, signed in, and the task queue
// and async plumbing its operations complete through. Ported from lizardpeter/modern-warfare-3-decomp
// (enhanced/gdk/gdk_local_user.cpp, gdk_local_queue.cpp): MW3 and BO3 use the same GDK interface versions
// (01ACD177/079415E3 XUser, CEF4FAC0 its gamertag, 073B7DCB XAsync/XTaskQueue), so the slots are the same.
#pragma once

typedef long HRESULT;
typedef unsigned long long u64;
typedef unsigned int u32;
typedef unsigned char u8;
typedef __SIZE_TYPE__ size_t;

#define GDK_S_OK ((HRESULT)0)
#define GDK_S_FALSE ((HRESULT)1)
#define GDK_E_FAIL ((HRESULT)0x80004005)
#define GDK_E_NOTIMPL ((HRESULT)0x80004001)
#define GDK_E_NOINTERFACE ((HRESULT)0x80004002)
#define GDK_E_POINTER ((HRESULT)0x80004003)
#define GDK_E_INVALIDARG ((HRESULT)0x80070057)
#define GDK_E_OUTOFMEMORY ((HRESULT)0x8007000E)
#define GDK_E_NOT_SUFFICIENT_BUFFER ((HRESULT)0x8007007A)
#define GDK_E_NOT_FOUND ((HRESULT)0x80070490)

typedef struct XTaskQueueObject *XTaskQueueHandle;
typedef struct XTaskQueuePortObject *XTaskQueuePortHandle;
struct XAsyncBlock;
typedef void XAsyncCompletionRoutine(XAsyncBlock *asyncBlock);
struct XAsyncBlock
{
	XTaskQueueHandle queue;
	void *context;
	XAsyncCompletionRoutine *callback;
	u8 internal[sizeof(void *) * 4];
};
struct XTaskQueueRegistrationToken
{
	u64 token;
};
typedef void XTaskQueueCallback(void *context, bool canceled);
typedef void XTaskQueueTerminatedCallback(void *context);

// A GDK interface object: COM-shaped, `this` first.
struct GdkInterface
{
	void *const *vtable;
};

HRESULT LocalQueueCreate(GdkInterface *, u32, u32, XTaskQueueHandle *);
HRESULT LocalQueueComposite(GdkInterface *, XTaskQueuePortHandle, XTaskQueuePortHandle, XTaskQueueHandle *);
HRESULT LocalQueuePort(GdkInterface *, XTaskQueueHandle, u32, XTaskQueuePortHandle *);
HRESULT LocalQueueDuplicate(GdkInterface *, XTaskQueueHandle, XTaskQueueHandle *);
bool LocalQueueDispatch(GdkInterface *, XTaskQueueHandle, u32, u32);
void LocalQueueClose(GdkInterface *, XTaskQueueHandle);
HRESULT LocalQueueSubmit(GdkInterface *, XTaskQueueHandle, u32, void *, XTaskQueueCallback *);
HRESULT LocalQueueDelay(GdkInterface *, XTaskQueueHandle, u32, u32, void *, XTaskQueueCallback *);
HRESULT LocalQueueTerminate(GdkInterface *, XTaskQueueHandle, bool, void *, XTaskQueueTerminatedCallback *);
bool LocalQueueCurrent(GdkInterface *, XTaskQueueHandle *);
void LocalQueueSetCurrent(GdkInterface *, XTaskQueueHandle);

// The interfaces QueryApiImpl hands out (gdk_local_user.cpp), or null for any other.
GdkInterface *T7LocalGdkInterface(const void *classId, const void *interfaceId);
// The local Store object (gdk_store.cpp), or null.
GdkInterface *T7LocalStoreInterface(const void *classId, const void *interfaceId);

void Gdk_Copy(void *dst, const void *src, size_t n);
void Gdk_Zero(void *dst, size_t n);
size_t Gdk_StrLen(const char *s);

// Local asynchronous operations: complete at once, with one 64-bit result for the matching *Result call
// (gdk_local_user.cpp). XAsyncGetStatus and XAsyncGetResultSize answer for them like for the others.
extern const char kLocalMountIdentity[];
extern const char kLocalProductsIdentity[];
extern const char kLocalLicenseIdentity[];
HRESULT T7LocalBeginCompletion(XAsyncBlock *block, const char *kind, u64 payload);
HRESULT T7LocalTakeCompletion(XAsyncBlock *block, const char *kind, u64 *payload);
