// universal/com_structured_table.cpp, Store version.
#include "universal/com_structured_table.h"
#include "universal/com_table_hash.h"
#include "universal/q_shared.h"

// 14238E9B0. Returns a position in the sorted index. Only the first
// column in an equal-hash group is compared with the requested name.
int FindColumnIndexFromName(const StructuredTable *table, const char *name)
{
	if (!table || !table->columnCount)
		return -1;
	int hash = CellHash(name);
	int first = 0, last = table->columnCount;
	while (first < last)
	{
		int mid = (first + last) / 2;
		if (table->columns[table->columnIndex[mid]].hash < hash)
			first = mid + 1;
		else
			last = mid;
	}
	if (first < table->columnCount && !I_stricmp(table->columns[table->columnIndex[first]].name, name))
		return first;
	return -1;
}

// 14238EAA0. The cell index covers all columns together.
int FindRowIndexByValue(const StructuredTable *table, int column, StructuredTableValue key, StructuredTableValueType type)
{
	if (!table || column == -1)
		return -1;
	int hash;
	if (type == ST_KEY_STRING)
		hash = CellHash(key.string);
	else if (type == ST_KEY_NUMBER)
		hash = key.number;
	else
		return -1;

	int first = 0, last = table->cellCount;
	while (first < last)
	{
		int mid = (first + last) / 2;
		if (table->cells[table->cellIndex[mid]].hash < hash)
			first = mid + 1;
		else
			last = mid;
	}
	for (int i = first; i < table->cellCount; ++i)
	{
		int offset = table->cellIndex[i];
		const StructuredTableCell &cell = table->cells[offset];
		if (cell.hash != hash)
			break;
		if (offset % table->columnCount != column)
			continue;
		if (type == ST_KEY_STRING ? cell.string && !I_stricmp(key.string, cell.string) : key.number == cell.number)
			return offset / table->columnCount;
	}
	return -1;
}

// 14238EC30
const StructuredTableCell *FindCell(const StructuredTable *table, const char *keyColumn, StructuredTableValue key,
                                    StructuredTableValueType type, const char *valueColumn)
{
	if (!table->columnIndex || !table->cellIndex)
		return nullptr;
	int from = FindColumnIndexFromName(table, keyColumn);
	int to = FindColumnIndexFromName(table, valueColumn);
	if (from == -1 || to == -1)
		return nullptr;
	int row = FindRowIndexByValue(table, table->columnIndex[from], key, type);
	int column = table->columnIndex[to];
	if (column < 0 || column >= table->columnCount || row < 0 || row >= table->rowCount)
		return nullptr;
	const StructuredTableCell *cell = &table->cells[row * table->columnCount + column];
	return cell && cell->type ? cell : nullptr;
}
