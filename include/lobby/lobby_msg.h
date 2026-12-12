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
