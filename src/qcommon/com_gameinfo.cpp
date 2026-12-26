// qcommon/com_gameinfo.cpp, Microsoft Store.
#include <string.h>
#include "qcommon/com_gameinfo.h"
#include "universal/com_table_hash.h"
#include "universal/q_shared.h"

static int ReadGameTypeNumber(const StructuredTable *table, const char *name, const char *field, int fallback)
{
	if (!table)
		return fallback;
	const StructuredTableCell *cell = FindCell(table, "name", {name}, ST_KEY_STRING, field);
	return cell && cell->type == 2 ? cell->number : fallback;
}

// 14220ADF0
void Com_GameInfo_EnumerateGameTypes(const StructuredTable *table, int index, const char *value, void *)
{
	gameTypeInfo &info = s_gameInfo.gameTypes[index];
	I_strcpy(info.gameType, sizeof(info.gameType), value);
	info.gameTypeIndex = ReadGameTypeNumber(table, value, "index", 0x7FFFFFFF);
	info.id = ReadGameTypeNumber(table, value, "id", -1);
}

// 14220B020
int Com_GameInfo_FindArrayIndexForGameType(const char *name)
{
	for (int i = 0; i < s_gameInfo.numGameTypes; ++i)
		if (!I_stricmp(name, s_gameInfo.gameTypes[i].gameType))
			return i;
	return -1;
}

static const StructuredTableCell *GameTypeField(const char *column, StructuredTableValue key,
                                                StructuredTableValueType kind, const char *field, int type)
{
	const StructuredTable *tables[] = {s_gameTypesTable, s_extraGameTypesTable};
	for (const StructuredTable *table : tables)
	{
		if (!table)
			continue;
		const StructuredTableCell *cell = FindCell(table, column, key, kind, field);
		if (cell && cell->type == type)
			return cell;
	}
	return nullptr;
}

// 14220B090
const char *Com_GameInfo_GetGameTypeString(const char *name, const char *field)
{
	const StructuredTableCell *cell = GameTypeField("name", {name}, ST_KEY_STRING, field, 1);
	return cell ? cell->string : "";
}

// 14220B120
int Com_GameInfo_GetIndexForGameType(const char *name)
{
	const StructuredTableCell *cell = GameTypeField("name", {name}, ST_KEY_STRING, "index", 2);
	return cell ? cell->number : 0x7FFFFFFF;
}

// 14220B1B0
const char *Com_GameInfo_GetGameTypeForIndex(int index)
{
	StructuredTableValue key;
	key.number = index;
	const StructuredTableCell *cell = GameTypeField("index", key, ST_KEY_NUMBER, "name", 1);
	return cell ? cell->string : "";
}

// 14220B250. Equal hashes keep enumeration order.
void EnumerateMapTables(MapTable *table, void *)
{
	for (unsigned int i = 0; i < table->count; ++i)
	{
		MapTableEntry &entry = table->entries[i];
		int group = ((table->indexPart2 + 100) % 100) * 100 + table->indexPart1 + table->indexPart0;
		entry.index = group * 100 + i;
		unsigned int hash = CellHash(entry.name);
		int at = 0;
		while (at < s_gameInfo.numMaps && s_gameInfo.maps[at].hash <= hash)
			++at;
		if (at < s_gameInfo.numMaps)
			memmove(&s_gameInfo.maps[at + 1], &s_gameInfo.maps[at], (s_gameInfo.numMaps - at) * sizeof(MapInfo));
		s_gameInfo.maps[at].hash = hash;
		s_gameInfo.maps[at].entry = &entry;
		++s_gameInfo.numMaps;
	}
}

// 14220B3A0. Search by unsigned hash alone.
int Com_GameInfo_GetArrayIndexForMap(const char *name)
{
	unsigned int hash = CellHash(name);
	int start = 0, end = s_gameInfo.numMaps;
	while (start < end)
	{
		int mid = (end + start) / 2;
		if (s_gameInfo.maps[mid].hash == hash)
			return mid;
		if (s_gameInfo.maps[mid].hash < hash)
			start = mid + 1;
		else
			end = mid;
	}
	return -1;
}

// 14220B440
bool Com_GameInfo_IsSafeHouse(const char *name)
{
	int i = Com_GameInfo_GetArrayIndexForMap(name);
	return i != -1 && s_gameInfo.maps[i].entry && s_gameInfo.maps[i].entry->isSafeHouse;
}
