// Store string, structured and map tables share this case-insensitive hash.
#pragma once
#include <ctype.h>

static inline int CellHash(const char *value)
{
	if (!value)
		return 0;
	unsigned int hash = 5381;
	while (*value)
		hash = 33 * hash + tolower(*value++);
	return (int)hash;
}
