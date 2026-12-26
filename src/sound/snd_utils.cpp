#include "sound/snd_utils.h"

#include <ctype.h>

// 142661120
// A null or empty name is the only way to get the reserved id zero.
unsigned int SND_HashName(const char *name)
{
	if (!name || !*name)
		return 0;

	const char *end = name;
	while (*end)
		++end;
	unsigned int hash = 5381;
	for (unsigned int i = 0; i < (unsigned int)(end - name); ++i)
		hash = hash * 65599 + tolower(name[i]);
	return hash ? hash : 1;
}
