// client/cl_parse.h: parsing the server's messages (the helpers CL_ParseServerMessage needs).
#pragma once

#include "qcommon/msg.h"

// 1414153C0: the game state from a server message (command 1)
void CL_ParseGamestate(int localClientNum, msg_t *msg);
// 1414168F0: a snapshot from a server message (command 0x0C)
void CL_ParseSnapshot(int localClientNum, msg_t *msg);
// 141FD17E0: the trailing block of a server message (called when 0x10 or more bytes remain)
long long sub_141FD17E0(msg_t *msg);

// The local client's connection records (clientConnections, 0x1440A9288): a pointer to an array of
// 0x25378-byte records, one per local client. CL_ParseServerMessage writes the latest configstring into it
// at +0x454c + (index & 0x7f) * 0x400 when the index is above the previous maximum (+0x4544).
extern unsigned char *clientConnections;
extern unsigned char cl_serverMessageBuffer[0x10000]; // 15A39B930: decompressed message
extern int cl_serverMessageTime;                      // 14BF041AC: Sys_Milliseconds() at parse

// 141415E70: parse one server message for a local client.
void CL_ParseServerMessage(int localClientNum, msg_t *msg);

// One entry of the game state's 0x3FF-terminated item list (32 entries per local client, stride 0x84): a byte
// count of the 16-bit values that follow, the entry's 16-bit id, then up to 64 values in the 0x80-byte payload.
struct GamestateListEntry
{
	unsigned char pad0;          // 0x00
	unsigned char count;         // 0x01
	short id;                    // 0x02
	unsigned short values[64];   // 0x04..0x83
};
static_assert(sizeof(GamestateListEntry) == 0x84, "GamestateListEntry");
enum { GAMESTATE_LIST_ENTRIES_PER_CLIENT = 0x20, GAMESTATE_LIST_VALUE_MAX = 64, GAMESTATE_LIST_END = 0x3FF };

// The game state's parser (1414153C0) helpers, one per call.
int sub_1413E4FE0(int localClientNum);
int sub_1414E1610();
void sub_141406C50(int localClientNum);
void CL_ResetSkeletonCache(int localClientNum);
void CL_InitCGame(int localClientNum);
void sub_141414DC0(int localClientNum);
void sub_141561AB0(msg_t *msg, int localClientNum);
void sub_14155F6E0(int localClientNum);
void sub_1414151B0(int total, msg_t *msg, void (*callback)(int, void *));
void sub_1414150E0(int index, void *buf);
int sub_14220C7F0(msg_t *msg);
int sub_142223C00(msg_t *msg);
int sub_142224D40(msg_t *msg, int bits);
void sub_142224900(msg_t *msg);
void sub_14223E9F0(msg_t *msg, int a2, void *buf, void *dest, int index);
void sub_1423836C0(char *string);
void sub_142662590(int readcount, int localClientNum, msg_t *msg, int a4, int a5);
void sub_1427C9D20();
void BG_LoadDefaultWeaponAttachment();
void sub_1427CB570(const char *name, int mode, int a3, int a4);
void sub_1427CC390(int mode);
void sub_1409BE030(int localClientNum);
void BG_Cache_Init(int a1);
void sub_140138970(int a1);
void BG_Cache_RegisterSupportedConfigStringAtIndex(int localClientNum, int a2, int index);
bool BG_GetFactionColor(void *entry, float *out);

struct dvar_t;
extern const dvar_t *cl_gamestateGuardDvar;      // 1440E5A00
extern const dvar_t *cl_gamestateBspDvar;        // 1440E59F8
extern const dvar_t *cl_gamestateBitfieldDvar;   // 1440E59F0
extern const dvar_t *cl_gamestateLuaDvar;        // 148DEE388
extern int cl_gamestateMode;                           // 1494B2DC8
extern float cl_gamestateFloatVec[3];                  // 149BB4748
extern int cl_gamestateChecksums[5];                   // 149F11E14..149F11E24
extern int cl_stringPoolPos;                           // 149F11E08
extern int cl_gamestateConfigIndex;                    // 149F11E10
extern char cl_stringPool[];                           // 149F01E08
extern unsigned char cl_gamestateStrings[0x38B8];      // 149EFAC98
extern int cl_configStringIndexTable[];                // 149EFB354
extern int cl_stringPoolAtoiOffset;                    // 149EFACA4
extern int cl_stringPoolVecOffset;                     // 149EFACCC
extern int cl_gamestateParsedInt;                      // 149E736C0
extern int cl_gamestateBitfieldChecksum;               // 148E57394
extern int cl_gamestateConfigChecksum;                 // 1599B6E70
extern int cl_gamestateLuaChecksumExpected;            // 1585C9954
extern unsigned char *cl_gamestateEntryState;          // 148DE43D0
extern unsigned char *cl_factionColorPointers[];       // 142EDA6F0
extern float cl_factionColors[64];                     // 14EEE8CA0
extern unsigned char cl_factionColorsReady;            // 14EEE8D9C
extern int cl_gamestateListCount[8];                   // 14933D0B0
extern GamestateListEntry cl_gamestateListEntries[];   // 149375CF0
extern uint64_t cl_gamestateBufferKey;                 // 1494B2C98
extern unsigned char cl_defaultWeaponLoading;          // 14A86073F
extern int cl_defaultWeaponState;                      // 158FAB404
extern unsigned char s_luaInFrontend;                  // 143112ECB
extern unsigned char cl_defaultWeaponLoadBuffer[0x800]; // 14E8BCE60
