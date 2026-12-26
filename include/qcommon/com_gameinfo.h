// qcommon/com_gameinfo.cpp. Store map records and the game type list.
#pragma once
#include "universal/com_maptable.h"
#include "universal/com_structured_table.h"

struct gameTypeInfo
{
	int gameTypeIndex;
	int id;
	char gameType[12];
};

struct MapInfo
{
	MapTableEntry *entry;
	unsigned int hash;
};

struct GameInfo
{
	int numGameTypes;
	int numBaseGameTypes;
	gameTypeInfo gameTypes[32];
	int numMaps;
	MapInfo maps[128];
};
static_assert(__builtin_offsetof(GameInfo, maps) == 0x290, "GameInfo::maps");
static_assert(sizeof(GameInfo) == 0xA90, "GameInfo");

extern GameInfo s_gameInfo;
extern const StructuredTable *s_gameTypesTable;
extern const StructuredTable *s_extraGameTypesTable;

void Com_GameInfo_EnumerateGameTypes(const StructuredTable *table, int index, const char *value, void *data);
int Com_GameInfo_FindArrayIndexForGameType(const char *name);
const char *Com_GameInfo_GetGameTypeString(const char *name, const char *field);
int Com_GameInfo_GetIndexForGameType(const char *name);
const char *Com_GameInfo_GetGameTypeForIndex(int index);
void EnumerateMapTables(MapTable *table, void *data);
int Com_GameInfo_GetArrayIndexForMap(const char *name);
bool Com_GameInfo_IsSafeHouse(const char *name);
