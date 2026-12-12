// lobby/lobby_msg.h: lobby messages and their reader/writer (LobbyMsgRW), as the Store build lays them out.
//
// One Package function per message both writes it (PACKAGE_TYPE_WRITE) and reads it (PACKAGE_TYPE_READ): each field
// goes through a LobbyMsgRW_Package* call that, when writing, appends a type byte and the value (with the key text
// first when encodeFlags has bit 1), and when reading checks the type byte (and key) and stores the value. A list
// is an array start (0x0C), then an element marker (0x0D) before each element and an end marker (0x0E).
// Names, prototypes and layouts: the PS4 symbol builds (analysis/PS4_Beta_*), checked against the Store code.
#pragma once

#include <stdint.h>

typedef uint64_t XUID;
typedef uint64_t LobbyID;

enum PackageType
{
	PACKAGE_TYPE_NONE = 0,
	PACKAGE_TYPE_WRITE = 1,
	PACKAGE_TYPE_READ = 2,
};

// The type bytes on the wire (LobbyMsgElementType on the PS4)
enum LobbyMsgElementType
{
	MESSAGE_ELEMENT_INT32 = 0,
	MESSAGE_ELEMENT_UINT32 = 1,
	MESSAGE_ELEMENT_INT16 = 2,
	MESSAGE_ELEMENT_UINT8 = 5,
	MESSAGE_ELEMENT_UINT64 = 7,
	MESSAGE_ELEMENT_FLOAT = 8,
	MESSAGE_ELEMENT_XUID = 9,
	MESSAGE_ELEMENT_STRING = 10,
	MESSAGE_ELEMENT_ARRAY_BEGIN = 12,
	MESSAGE_ELEMENT_ARRAY_ELEMENT = 13,
	MESSAGE_ELEMENT_ARRAY_END = 14,
	MESSAGE_ELEMENT_DEBUG_START = 15,
	MESSAGE_ELEMENT_DEBUG_END = 16,
};

// msg_t as the Store build has it (the PS4's, without the analysis block)
struct msg_t
{
	int overflowed;           // 0x00
	int readOnly;             // 0x04
	unsigned char *data;      // 0x08
	unsigned char *splitData; // 0x10
	int maxsize;              // 0x18
	int cursize;              // 0x1C
	int splitSize;            // 0x20
	int readcount;            // 0x24
	int bit;                  // 0x28
	int lastEntityRef;        // 0x2C
	int flush;                // 0x30
	int targetLocalNetID;     // 0x34
};

struct LobbyMsg
{
	msg_t msg;                // 0x00
	int msgType;              // 0x38
	char encodeFlags;         // 0x3C: bit 1 sends each field's key; the array/element helpers keep state in it
	int packageType;          // 0x40: PackageType
};
static_assert(sizeof(LobbyMsg) == 0x48, "LobbyMsg");

// 141FF9180 ... 141FF9D60: one per field type. Each returns !lobbyMsg->msg.overflowed (false with no package type).
bool LobbyMsgRW_PackageBool(LobbyMsg *lobbyMsg, const char *key, bool *val);
bool LobbyMsgRW_PackageInt(LobbyMsg *lobbyMsg, const char *key, int *val);
bool LobbyMsgRW_PackageUInt(LobbyMsg *lobbyMsg, const char *key, unsigned int *val);
bool LobbyMsgRW_PackageShort(LobbyMsg *lobbyMsg, const char *key, short *val);
bool LobbyMsgRW_PackageUInt64(LobbyMsg *lobbyMsg, const char *key, uint64_t *val);
bool LobbyMsgRW_PackageFloat(LobbyMsg *lobbyMsg, const char *key, float *val);
bool LobbyMsgRW_PackageXuid(LobbyMsg *lobbyMsg, const char *key, XUID *val);
bool LobbyMsgRW_PackageString(LobbyMsg *lobbyMsg, const char *key, char *val, int maxLength);
// 141FF9A60: a fixed-length byte blob. Writing appends type 0x0B, the length and the bytes; reading checks the type
// and the length (MSG_ReadData fills the whole length even past the end of the packet, with 0xFF).
bool LobbyMsgRW_PackageGlob(LobbyMsg *lobbyMsg, const char *key, void *val, int length);
bool LobbyMsgRW_PackageArrayStart(LobbyMsg *lobbyMsg, const char *key);
// Writing: a 0x0D before an element when addElement, else the 0x0E end; returns whether an element follows.
// Reading: true for a 0x0D, false for a 0x0E (anything else: overflowed, and true).
bool LobbyMsgRW_PackageElement(LobbyMsg *lobbyMsg, bool addElement);
bool LobbyMsgRW_WriteUChar(LobbyMsg *lobbyMsg, const char *key, unsigned char val);
bool LobbyMsgRW_ReadUChar(LobbyMsg *lobbyMsg, const char *key, unsigned char *val);

// LobbyMsgRW_PackageUChar, inlined in the Store build: its write and read halves stayed out of line
static inline bool LobbyMsgRW_PackageUChar(LobbyMsg *lobbyMsg, const char *key, unsigned char *val)
{
	if (lobbyMsg->packageType == PACKAGE_TYPE_NONE)
		return false;
	if (lobbyMsg->packageType == PACKAGE_TYPE_WRITE)
		return LobbyMsgRW_WriteUChar(lobbyMsg, key, *val);
	return LobbyMsgRW_ReadUChar(lobbyMsg, key, val);
}

enum
{
	JOINPARTY_MAX_MEMBERS = 18, // members[]: a party joins with at most 18 (MAX_CLIENTS of a lobby)
};

struct JoinPartyMember
{
	XUID xuid;                // 0x00
	LobbyID lobbyID;          // 0x08
	float skillRating;        // 0x10
	float skillVariance;      // 0x14
	unsigned int pprobation;  // 0x18
	unsigned int aprobation;  // 0x1C
};
static_assert(sizeof(JoinPartyMember) == 0x20, "JoinPartyMember");

// A party's request to join (MSG_JOIN_PARTY, "JoinParty"), sent to the host it wants to join
struct Msg_JoinParty
{
	int targetLobby;                                  // 0x000: LobbyType
	int sourceLobby;                                  // 0x004
	int joinType;                                     // 0x008
	XUID probedXuid;                                  // 0x010
	int memberCount;                                  // 0x018: read from the packet
	JoinPartyMember members[JOINPARTY_MAX_MEMBERS];   // 0x020
	int splitscreen;                                  // 0x260
	int playlistID;                                   // 0x264
	int playlistVersion;                              // 0x268
	int ffotdVersion;                                 // 0x26C
	short networkMode;                                // 0x270: LobbyNetworkMode
	unsigned int netFieldChecksum;                    // 0x274
	int protocolVersion;                              // 0x278
	int changelist;                                   // 0x27C
	int pingBand;                                     // 0x280
	unsigned int dlcBits;                             // 0x284
	uint64_t joinNonce;                               // 0x288
	bool isStarterPack;                               // 0x290
	char password[32];                                // 0x291
	unsigned char chunk[3];                           // 0x2B1

	bool Package(LobbyMsg *lobbyMsg);
};
static_assert(__builtin_offsetof(Msg_JoinParty, members) == 0x20, "members");
static_assert(__builtin_offsetof(Msg_JoinParty, splitscreen) == 0x260, "splitscreen");
static_assert(__builtin_offsetof(Msg_JoinParty, networkMode) == 0x270, "networkMode");
static_assert(__builtin_offsetof(Msg_JoinParty, joinNonce) == 0x288, "joinNonce");
static_assert(__builtin_offsetof(Msg_JoinParty, chunk) == 0x2B1, "chunk");

enum
{
	MIGRATE_MAX_NOMINEES = 18,
};

// MsgHostMigrateInfo: who the host would hand the lobby to
struct MsgHostMigrateInfo
{
	unsigned char indexBits;          // 0x08 in the heartbeat
	int lasthostTimeMS;               // 0x0C
	XUID migrateNominees[MIGRATE_MAX_NOMINEES]; // 0x10
};

// The host's heartbeat to its clients (MSG_LOBBY_HOST_HEARTBEAT, "HostHeartbeat"). Its handler (141FD0970) reads it
// into a cleared copy on its own stack.
struct Msg_LobbyHostHeartbeat
{
	int heartbeatNum;                 // 0x00
	int lobbyType;                    // 0x04
	MsgHostMigrateInfo migrateInfo;   // 0x08

	bool Package(LobbyMsg *lobbyMsg);
};
static_assert(sizeof(Msg_LobbyHostHeartbeat) == 0xA0, "Msg_LobbyHostHeartbeat");
static_assert(__builtin_offsetof(Msg_LobbyHostHeartbeat, migrateInfo.migrateNominees) == 0x10, "nominees");

// One lobby in an info response (InfoResponseLobby), 0xA0 bytes. Its fields are read at raw offsets (some unaligned,
// e.g. addrbuff at 0x49), so it is kept opaque and the parser indexes a byte pointer: isValid 0x00, hostXuid 0x08,
// hostName[32] 0x10, secId[8] 0x30, secKey[16] 0x38, addrbuff[0x25] 0x49, networkMode 0x70, mainMode 0x74,
// ugcName[32] 0x78, ugcVersion 0x98.
struct InfoResponseLobby
{
	unsigned char bytes[0xA0];
	bool Package(LobbyMsg *lobbyMsg);
};
static_assert(sizeof(InfoResponseLobby) == 0xA0, "InfoResponseLobby");

enum { LAN_MAX_CLIENTS = 18 };

struct LANClientInfo
{
	XUID xuid;                    // 0x00
	char gamertag[32];            // 0x08
};
static_assert(sizeof(LANClientInfo) == 0x28, "LANClientInfo");

// A LAN/server-list info response (Msg_InfoResponseLobbyServer). Its handler (LobbyServerList_Insert, 141FDF980)
// reads it into a global list entry. The Store offsets: platform 0x00, lobby[2] 0x08 and 0xA8, xuid 0x148,
// gamertag 0x150, sessionMode 0x170, mapName 0x174, gameType 0x194, ingame 0x1B4, maxClients 0x1B8,
// clientCount 0x1BC, client[18] 0x1C0 (stride 0x28).
struct Msg_InfoResponseLobbyServer
{
	unsigned char clientPlatform; // 0x000
	unsigned char pad0[7];        // to 0x008
	InfoResponseLobby lobby[2];   // 0x008, 0x0A8
	XUID xuid;                    // 0x148
	char gamertag[32];            // 0x150
	int sessionMode;              // 0x170
	char mapName[32];             // 0x174
	char gameType[32];            // 0x194
	bool isInGame;                // 0x1B4
	unsigned int maxClients;      // 0x1B8
	int clientCount;              // 0x1BC: read from the packet
	LANClientInfo client[LAN_MAX_CLIENTS]; // 0x1C0
	bool Package(LobbyMsg *lobbyMsg);
};
static_assert(__builtin_offsetof(Msg_InfoResponseLobbyServer, lobby) == 0x08, "lobby");
static_assert(__builtin_offsetof(Msg_InfoResponseLobbyServer, xuid) == 0x148, "server xuid");
static_assert(__builtin_offsetof(Msg_InfoResponseLobbyServer, clientCount) == 0x1BC, "clientCount");
static_assert(__builtin_offsetof(Msg_InfoResponseLobbyServer, client) == 0x1C0, "client array");

// MsgMutableClientInfo::Package (141FCCFF0): the per-client mutable block. Left opaque and NOT reconstructed here;
// Msg_LobbyState::Package calls the original exe's copy through the hybrid link (its own lists — ddlbuff — are
// already bounded in the original).
struct MsgMutableClientInfo
{
	unsigned char bytes[0x410]; // the block the sub-parser fills, at client element + 0x40
	bool Package(LobbyMsg *lobbyMsg);
};

enum { LOBBYSTATE_MAX_CLIENTS = 18, LOBBYSTATE_MAX_NOMINEES = 18 };

// Msg_LobbyState, 0x53C8 bytes. Fields are read at raw Store offsets, so it is kept opaque and the parser indexes a
// byte pointer. Key offsets: clientCount 0x60, client[18] at 0x68 (stride 0x490), migrateBits 0x5288,
// lastHostTimeMS 0x528C, nominees[18] at 0x5290, sessionId 0x5320, sessionInfo 0x5360, ugcName 0x53A0,
// ugcVersion 0x53C0. One client element (MsgClientLobbyInfo, 0x490) begins at its xuid: clientNum +0x08,
// gamertag +0x09, isGuest +0x29, lobbyId +0x30, qport +0x38, band +0x3C, mutableClientInfo +0x40, score +0x450,
// connectBit +0x454, address +0x459, netsrc +0x480, joinOrder +0x484, dlcBits +0x488.
struct Msg_LobbyState
{
	unsigned char bytes[0x53C8];
	bool Package(LobbyMsg *lobbyMsg);
};
static_assert(sizeof(Msg_LobbyState) == 0x53C8, "Msg_LobbyState");

enum { LOBBYGAME_MAX_VOTES = 216, LOBBYGAME_SETTINGS_MAX = 0x5C00, LOBBYGAME_MAX_PREGAME = 18 };

// Msg_LobbyStateGame: the lobby state plus the game data, 0xCEDC bytes. Its core (0x0000..0x53C8) is Msg_LobbyState,
// parsed by Msg_LobbyState::Package. Game fields are at raw Store offsets; the settings buffer (gametypesettings,
// 0x5C00) is the last field, at 0x72DC. Vote records are 0x20 bytes at 0x5458 (votes[216], ending at 0x6F58);
// pregame client records are 0x24 bytes at 0x6F6C (18 of them). Kept opaque; the parser indexes a byte pointer.
struct Msg_LobbyStateGame
{
	unsigned char bytes[0xCEDC];
	bool Package(LobbyMsg *lobbyMsg);
};
static_assert(sizeof(Msg_LobbyStateGame) == 0xCEDC, "Msg_LobbyStateGame");

// ---- Instant-message lobby messages (lobby/msg/lobby_msg.cpp, lobby/join/lobby_join_source.cpp) ----

enum { MESSAGE_TYPE_INFO_REQUEST = 0, MESSAGE_TYPE_INFO_RESPONSE = 1 };
enum { JOIN_RESULT_PROBE_NO_LOBBY = 5, JOIN_RESULT_PROBE_INVALID_LOBBY = 6 };

// Msg_InfoResponse, 0x150 bytes: the answer to an info probe: nonce, uiscreen, nattype (Store only; copied into
// the probe result at 0x48), then a two-element "lobbies" array.
struct Msg_InfoResponse
{
	unsigned int nonce;           // 0x00
	int uiScreen;                 // 0x04
	unsigned char natType;        // 0x08 ("nattype")
	unsigned char pad_09[7];
	InfoResponseLobby lobby[2];   // 0x10, 0xB0
	bool Package(LobbyMsg *lobbyMsg);
};
static_assert(__builtin_offsetof(Msg_InfoResponse, lobby) == 0x10, "lobby");
static_assert(sizeof(Msg_InfoResponse) == 0x150, "Msg_InfoResponse");

// The InfoResponseLobby fields the probe copies (raw offsets; see InfoResponseLobby above).
enum
{
	IRL_IS_VALID = 0x00, IRL_HOST_XUID = 0x08, IRL_HOST_NAME = 0x10, IRL_SEC_ID = 0x30, IRL_SEC_KEY = 0x38,
	IRL_ADDR_BUFF = 0x49, IRL_LOBBY_PARAMS = 0x70,
	SERIALIZED_ADR_BUFF_SIZE = 0x25,
};

// InfoProbe (s_infoProbe, 0x14BFD5D10): one outstanding probe of another player's lobby, started from Lua
// (Lua_CoD_LuaCall_LobbyInfoProbe, 142024A80) and answered by an instant message. Layout as on the PS4; the result's
// fields are at raw offsets from InfoProbe (some unaligned), so it is kept as bytes from 0x18.
struct InfoProbe
{
	bool active;                  // 0x00
	unsigned int nonce;           // 0x04: a counter, one more for each probe
	XUID probedXuid;              // 0x08: who was asked
	int actionId;                 // 0x10
	int startTime;                // 0x14
	unsigned char result[0x8A];   // 0x18: InfoProbeResult
};
static_assert(__builtin_offsetof(InfoProbe, result) == 0x18, "result");
enum
{
	IPR_IS_VALID = 0x00, IPR_PROBED_XUID = 0x08, IPR_HOST_XUID = 0x10, IPR_HOST_NAME = 0x18, IPR_DEST_LOBBY = 0x38,
	IPR_DEST_LOBBY_PARAMS = 0x3C, IPR_DEST_UI_SCREEN = 0x44, IPR_NAT_TYPE = 0x48, IPR_SEC_ID = 0x4C,
	IPR_SEC_KEY = 0x54, IPR_ADDR_BUFF = 0x65,
};

extern InfoProbe s_infoProbe;
extern int msgInit;                                       // 0x1590B0990

void MSG_Init();                                          // 142225880, called with no arguments here
bool LobbyMsgRW_PrepReadMsg(LobbyMsg *lobbyMsg);          // 141FF8FA0
void LobbyDebug_MsgRecv(int controller, const char *from, int msgType, const char *via);
void sub_141FD3AA0(InfoResponseLobby *lobby);             // InfoResponseLobby's constructor
void sub_141FE0A80(int controller, XUID to, unsigned int nonce);  // PS4 LobbyHostMsg_HandleInfoRequestIM
void LobbyJoin_JoinFailure(int actionId, int result);
void LobbyJoinSource_IMInfoResponse(int actionId, InfoProbe *probe, InfoResponseLobby *lobbies);  // 141FE65C0
const char *va(const char *format, ...);
bool LobbyMsg_HandleIM(int controller, XUID senderXuid, unsigned char *buff, int len);
