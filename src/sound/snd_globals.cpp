#include "sound/snd_globals.h"

#include "sound/snd_bank.h"

// 14265C9B0
const void *SND_FindRowAlias(unsigned int id)
{
	if (g_snd.init && id)
		return SND_BankAliasLookup(id);
	return nullptr;
}
