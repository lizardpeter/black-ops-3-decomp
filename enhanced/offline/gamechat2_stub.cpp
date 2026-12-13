// Offline GameChat2 for the pinned BO3 Store EXE: a chat manager with no voice and no network.
//
// The Store exe calls GameChat2's flat C exports (the 16 it imports) and treats every failure as fatal: each call is
// followed by GameChatFailFastWithInform and an int3 (ChatManagerInitialize at 141EE81E1, AddLocalUser at
// 141EE829B, the frame and state-change loops at 141EE99DF/141EE9539, ...). So the game can't run with a manager that
// refuses to start; it needs one that works and simply never has audio or packets:
//   - users are kept (local and remote, with the id string the game gives), so the game's own user bookkeeping
//     (GetChatUsers, IsLocal, XboxUserId, RemoveUser) behaves;
//   - no audio is captured or played and nothing is sent: StartProcessingDataFrames always reports zero frames;
//   - no state changes are reported (no text chat, no transcription, no speech);
//   - incoming chat packets are dropped unread (a peer's voice data never reaches any parser);
//   - every relationship is "none": nobody can hear or be heard.
// No Xbox users, sockets, devices or other DLLs are used.
//
// Signatures as the exe calls them (call sites 141EE81E1-141EEA5D3 and 141FF7A07):
//   HRESULT ChatManagerInitialize(uint32 maxUsers, float volume, uint32 relationship, uint32 sharedDeviceMode,
//                                 uint32 speechToTextMode, uint32 textToSpeechMode)
//   HRESULT ChatManagerAddLocalUser(const wchar_t *xuid, chat_user **out)
//   HRESULT ChatManagerAddRemoteUser(const wchar_t *xuid, uint64 endpoint, chat_user **out)
//   HRESULT ChatManagerRemoveUser(chat_user *)
//   HRESULT ChatManagerGetChatUsers(uint32 *count, chat_user ***users)
//   HRESULT ChatManagerStart/FinishProcessingDataFrames, ...StateChanges(uint32 *count, void ***array) / (void **)
//   HRESULT ChatManagerProcessIncomingPacket(uint64 endpoint, uint32 size, const void *data)
//   HRESULT ChatUserGetIsLocal(chat_user *, bool *), ChatUserGetXboxUserId(chat_user *, const wchar_t **)
//   HRESULT ChatUserSetAudioRenderVolume(chat_user *, chat_user *, float)
//   HRESULT ChatUserGetEffectiveCommunicationRelationship(chat_user *, chat_user *, uint8 *flags, uint64 *reasons)
using U8 = unsigned char;
using U32 = unsigned int;
using U64 = unsigned long long;
using HRESULT = int;
#define T7_EXPORT extern "C" __declspec(dllexport)
static constexpr HRESULT S_OK = 0;
static constexpr HRESULT E_INVALIDARG = (HRESULT)0x80070057;
static constexpr HRESULT E_NOT_VALID_STATE = (HRESULT)0x8007139F;
static constexpr HRESULT E_OUTOFMEMORY = (HRESULT)0x8007000E;

extern "C" int __stdcall _DllMainCRTStartup(void *, unsigned int, void *) { return 1; }

namespace {
constexpr U32 MaxUsers = 64;      // the game asks for 18 (ChatManagerInitialize's first argument)
constexpr U32 MaxIdChars = 64;    // an Xbox user id is a decimal string of at most 20 digits

struct ChatUser
{
	bool used;
	bool local;
	U64 endpoint;
	wchar_t xuid[MaxIdChars];
};

bool g_initialized;
U32 g_maxUsers;
ChatUser g_users[MaxUsers];
ChatUser *g_list[MaxUsers];  // what GetChatUsers hands out; valid until the next call that changes users

bool Valid(const ChatUser *user)
{
	if (!user)
		return false;
	for (U32 i = 0; i < MaxUsers; ++i)
		if (&g_users[i] == user)
			return user->used;
	return false;
}

HRESULT AddUser(const wchar_t *xuid, bool local, U64 endpoint, ChatUser **out)
{
	if (!out)
		return E_INVALIDARG;
	*out = nullptr;
	if (!g_initialized)
		return E_NOT_VALID_STATE;
	if (!xuid)
		return E_INVALIDARG;
	U32 count = 0;
	ChatUser *slot = nullptr;
	for (U32 i = 0; i < MaxUsers; ++i)
	{
		if (g_users[i].used)
			++count;
		else if (!slot)
			slot = &g_users[i];
	}
	if (!slot || count >= g_maxUsers)
		return E_OUTOFMEMORY;
	U32 n = 0;
	while (n + 1 < MaxIdChars && xuid[n])
	{
		slot->xuid[n] = xuid[n];
		++n;
	}
	slot->xuid[n] = 0;
	slot->local = local;
	slot->endpoint = endpoint;
	slot->used = true;
	*out = slot;
	return S_OK;
}
}  // namespace

T7_EXPORT HRESULT ChatManagerInitialize(U32 maxUsers, float, U32, U32, U32, U32)
{
	if (g_initialized)
		return E_NOT_VALID_STATE;
	if (!maxUsers)
		return E_INVALIDARG;
	g_maxUsers = maxUsers < MaxUsers ? maxUsers : MaxUsers;
	for (U32 i = 0; i < MaxUsers; ++i)
		g_users[i].used = false;
	g_initialized = true;
	return S_OK;
}

T7_EXPORT HRESULT ChatManagerCleanup()
{
	for (U32 i = 0; i < MaxUsers; ++i)
		g_users[i].used = false;
	g_initialized = false;
	return S_OK;
}

T7_EXPORT HRESULT ChatManagerAddLocalUser(const wchar_t *xuid, ChatUser **out) { return AddUser(xuid, true, 0, out); }

T7_EXPORT HRESULT ChatManagerAddRemoteUser(const wchar_t *xuid, U64 endpoint, ChatUser **out)
{
	return AddUser(xuid, false, endpoint, out);
}

T7_EXPORT HRESULT ChatManagerRemoveUser(ChatUser *user)
{
	if (!Valid(user))
		return E_INVALIDARG;
	user->used = false;
	return S_OK;
}

T7_EXPORT HRESULT ChatManagerGetChatUsers(U32 *count, ChatUser ***users)
{
	if (!count || !users)
		return E_INVALIDARG;
	U32 n = 0;
	for (U32 i = 0; i < MaxUsers; ++i)
		if (g_users[i].used)
			g_list[n++] = &g_users[i];
	*count = n;
	*users = g_list;
	return S_OK;
}

// No audio and no network: never any data frames to send.
T7_EXPORT HRESULT ChatManagerStartProcessingDataFrames(U32 *count, void ***frames)
{
	if (!count || !frames)
		return E_INVALIDARG;
	*count = 0;
	*frames = nullptr;
	return S_OK;
}

T7_EXPORT HRESULT ChatManagerFinishProcessingDataFrames(void **) { return S_OK; }

// No text chat, transcription or speech: never any state changes.
T7_EXPORT HRESULT ChatManagerStartProcessingStateChanges(U32 *count, void ***changes)
{
	if (!count || !changes)
		return E_INVALIDARG;
	*count = 0;
	*changes = nullptr;
	return S_OK;
}

T7_EXPORT HRESULT ChatManagerFinishProcessingStateChanges(void **) { return S_OK; }

// A peer's chat packet is dropped unread.
T7_EXPORT HRESULT ChatManagerProcessIncomingPacket(U64, U32, const void *) { return S_OK; }

T7_EXPORT HRESULT ChatUserGetIsLocal(ChatUser *user, bool *local)
{
	if (!local)
		return E_INVALIDARG;
	*local = false;
	if (!Valid(user))
		return E_INVALIDARG;
	*local = user->local;
	return S_OK;
}

T7_EXPORT HRESULT ChatUserGetXboxUserId(ChatUser *user, const wchar_t **xuid)
{
	if (!xuid)
		return E_INVALIDARG;
	*xuid = nullptr;
	if (!Valid(user))
		return E_INVALIDARG;
	*xuid = user->xuid;
	return S_OK;
}

T7_EXPORT HRESULT ChatUserSetAudioRenderVolume(ChatUser *, ChatUser *, float) { return S_OK; }

// Nobody can speak to or hear anybody: no relationship flags, no reasons.
T7_EXPORT HRESULT ChatUserGetEffectiveCommunicationRelationship(ChatUser *, ChatUser *, U8 *flags, U64 *reasons)
{
	if (!flags || !reasons)
		return E_INVALIDARG;
	*flags = 0;
	*reasons = 0;
	return S_OK;
}

// The game calls this only after a failed GameChat2 call, then executes int3; nothing here fails.
T7_EXPORT void GameChatFailFastWithInform(HRESULT, const char *) {}
