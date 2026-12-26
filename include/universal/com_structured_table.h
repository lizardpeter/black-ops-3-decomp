// universal/com_structured_table.cpp. The search key is passed by value.
// A stored cell keeps both representations, followed by its signed sorting key.
#pragma once

union StructuredTableValue
{
	const char *string;
	int number;
};

enum StructuredTableValueType
{
	ST_KEY_STRING = 0,
	ST_KEY_NUMBER = 1,
};

struct StructuredTableCell
{
	int type;
	const char *string;
	int number;
	int hash;
};
static_assert(sizeof(StructuredTableCell) == 24, "StructuredTableCell");

struct StructuredTableColumn
{
	const char *name;
	int hash;
};

struct StructuredTable
{
	const char *name;
	int cellCount;
	int columnCount;
	int rowCount;
	const StructuredTableCell *cells;
	const int *cellIndex;
	const StructuredTableColumn *columns;
	const int *columnIndex;
};
static_assert(sizeof(StructuredTable) == 56, "StructuredTable");

int FindColumnIndexFromName(const StructuredTable *table, const char *name);
int FindRowIndexByValue(const StructuredTable *table, int column, StructuredTableValue key, StructuredTableValueType type);
const StructuredTableCell *FindCell(const StructuredTable *table, const char *keyColumn, StructuredTableValue key,
                                    StructuredTableValueType type, const char *valueColumn);
