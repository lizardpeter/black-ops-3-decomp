// universal/com_maptable.cpp
#include "universal/com_maptable.h"
#include "universal/q_shared.h"

// 142386C40. Unlike the global map index, this lookup is case-sensitive.
MapTableEntry *Com_GetMapTableEntryFromMapTable(MapTable *table, const char *name)
{
	if (table)
		for (unsigned int i = 0; i < table->count; ++i)
			if (!I_strncmp(name, table->entries[i].name, 0x7FFFFFFF))
				return &table->entries[i];
	return nullptr;
}
