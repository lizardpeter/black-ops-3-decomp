// universal/com_stringtable.cpp (Microsoft Store build)
#include <ctype.h>
#include "universal/com_stringtable.h"
#include "universal/q_shared.h"

static int CellHash(const char *value)
{
	if (!value)
		return 0;
	unsigned int hash = 5381;
	while (*value)
		hash = 33 * hash + tolower(*value++);
	return (int)hash;
}

static bool CellMatches(const StringTableCell &cell, int hash, const char *value)
{
	return cell.hash == hash && cell.string && !I_stricmp(value, cell.string);
}

// 14238D8E0  Lower bound in the sorted index, including the one-past-end position.
int sub_14238D8E0(const StringTable *table, int hash)
{
	int first = 0, last = table->columnCount * table->rowCount;
	while (first < last)
	{
		int middle = (first + last) / 2;
		if (table->values[table->cellIndex[middle]].hash < hash)
			first = middle + 1;
		else
			last = middle;
	}
	return first;
}

static int RowDistance(int row, int target)
{
	const unsigned int delta = (unsigned int)row - target;
	return (int)delta < 0 ? (int)-delta : (int)delta;
}

// 14238D950
int StringTable_LookupNearestRowNumForValue(const StringTable *table, int column, const char *value, int row)
{
	const int columns = table->columnCount;
	if (!columns || column >= columns)
		return -1;

	const int hash = CellHash(value);
	const int count = columns * table->rowCount;
	int nearest = -1;
	for (int i = sub_14238D8E0(table, hash); i < count; ++i)
	{
		const int cell = table->cellIndex[i];
		if (table->values[cell].hash != hash)
			return nearest;
		if (cell % columns == column && CellMatches(table->values[cell], hash, value))
		{
			const int candidate = cell / columns;
			if (nearest == -1 || RowDistance(candidate, row) < RowDistance(nearest, row))
				nearest = candidate;
		}
	}
	// In the Store build the last group of equal hashes falls through here even after a match.
	return -1;
}

// 14238DAA0
int StringTable_LookupRowNumForValue(const StringTable *table, int column, const char *value)
{
	const int columns = table->columnCount;
	if (!columns || column >= columns)
		return -1;

	const int hash = CellHash(value);
	const int count = columns * table->rowCount;
	for (int i = sub_14238D8E0(table, hash); i < count; ++i)
	{
		const int cell = table->cellIndex[i];
		if (table->values[cell].hash != hash)
			break;
		if (cell % columns == column && CellMatches(table->values[cell], hash, value))
			return cell / columns;
	}
	return -1;
}

// 14238DBC0  The first key selects candidates. The other two are optional, but
// the column checks are made even for an omitted key.
int StringTable_LookupRowNumForValue(const StringTable *table, int column, const char *value,
	int column2, const char *value2, int column3, const char *value3)
{
	const int columns = table->columnCount;
	if (!columns || column >= columns || column2 >= columns || column3 >= columns)
		return -1;

	const int hash = CellHash(value), hash2 = CellHash(value2), hash3 = CellHash(value3);
	const int count = columns * table->rowCount;
	for (int i = sub_14238D8E0(table, hash); i < count; ++i)
	{
		const int cell = table->cellIndex[i];
		if (table->values[cell].hash != hash)
			break;
		if (cell % columns != column || !CellMatches(table->values[cell], hash, value))
			continue;
		const int row = cell / columns;
		const StringTableCell *cells = table->values + row * columns;
		if ((!value2 || CellMatches(cells[column2], hash2, value2)) &&
			(!value3 || CellMatches(cells[column3], hash3, value3)))
			return row;
	}
	return -1;
}

// 14238DE20
const char *StringTable_GetColumnValueForRow(const StringTable *table, int row, int column)
{
	if (column < table->columnCount && row < table->rowCount && row >= 0 && column >= 0)
	{
		const char *value = table->values[row * table->columnCount + column].string;
		if (value)
			return value;
	}
	return "";
}

// 14238DE60  This search returns rows in table order, independent of the index.
int StringTable_Find(const StringTable *table, int *results, int maxResults,
	int column, const char *value, int column2, const char *value2)
{
	if (!table->columnCount || column >= table->columnCount || column2 >= table->columnCount)
		return 0;

	const int hash = CellHash(value), hash2 = CellHash(value2);
	int count = 0;
	for (int row = 0; row < table->rowCount; ++row)
	{
		const StringTableCell *cells = table->values + row * table->columnCount;
		if (CellMatches(cells[column], hash, value) && (!value2 || CellMatches(cells[column2], hash2, value2)))
		{
			if (count == maxResults)
				return count;
			results[count++] = row;
		}
	}
	return count;
}

extern const char *s_coreAssetNames[];
extern unsigned int com_sessionModeState;

// 14238E2E0  The first 50 names are common, then each session mode has ten more.
const char *GetCoreAssetName(int id)
{
	if (id >= 50)
	{
		const unsigned int mode = com_sessionModeState & 15;
		if (mode)
			id += mode == 2 ? 20 : 10;
	}
	return s_coreAssetNames[id];
}
