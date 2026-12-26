// Store map table fields used in universal/com_maptable.cpp and qcommon/com_gameinfo.cpp.
#pragma once

struct MapTableEntry
{
	const char *name;
	char unknown08[0x70];
	bool isSafeHouse;
	char unknown79[0x77];
	unsigned int index;
};
static_assert(sizeof(MapTableEntry) == 0xF8, "MapTableEntry");

struct MapTable
{
	const char *name;
	unsigned int count;
	MapTableEntry *entries;
	int indexPart0;
	int indexPart1;
	int indexPart2;
};

MapTableEntry *Com_GetMapTableEntryFromMapTable(MapTable *table, const char *name);
