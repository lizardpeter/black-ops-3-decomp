#include "sound/snd_utils.h"

#include <ctype.h>
#include <math.h>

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

// 1426610E0
float SND_dBToLinear(float db)
{
	const float gain = powf(10.0f, db * 0.05f);
	return gain < 1.52879e-5f ? 0.0f : gain;
}
