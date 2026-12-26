// universal/com_stringtable.h: fields read by the Store string table lookups.
#pragma once

struct StringTableCell
{
	const char *string;
	int hash;
};
static_assert(sizeof(StringTableCell) == 16, "StringTableCell");

struct StringTable
{
	const char *name;
	int columnCount;
	int rowCount;
	const StringTableCell *values; // row-major
	const short *cellIndex;       // cell numbers sorted by signed hash
};

int sub_14238D8E0(const StringTable *table, int hash);
int StringTable_LookupNearestRowNumForValue(const StringTable *table, int column, const char *value, int row);
int StringTable_LookupRowNumForValue(const StringTable *table, int column, const char *value);
int StringTable_LookupRowNumForValue(const StringTable *table, int column, const char *value,
	int column2, const char *value2, int column3, const char *value3);
const char *StringTable_GetColumnValueForRow(const StringTable *table, int row, int column);
int StringTable_Find(const StringTable *table, int *results, int maxResults,
	int column, const char *value, int column2, const char *value2);
const char *GetCoreAssetName(int id);
