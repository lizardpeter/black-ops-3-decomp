#include "sound/snd_globals.h"

#include "sound/snd_bank.h"
#include "universal/q_shared.h"

// 14265C9B0
const void *SND_FindRowAlias(unsigned int id)
{
	if (g_snd.init && id)
		return SND_BankAliasLookup(id);
	return nullptr;
}

template <typename Row>
static Row *FindRow(Row *rows, unsigned int count, unsigned int id)
{
	for (unsigned int i = 0; i < count; ++i)
		if (rows[i].id == id)
			return &rows[i];
	return nullptr;
}

// 14265C9D0
void *SND_FindRowGroup(unsigned int id)
{
	SndDriverGlobals *globals = g_snd.global_constants;
	return globals ? FindRow(globals->groups, globals->groupCount, id) : nullptr;
}

// 14265CA20
void *SND_FindRowCurve(unsigned int id)
{
	SndDriverGlobals *globals = g_snd.global_constants;
	return globals ? FindRow(globals->curves, globals->curveCount, id) : nullptr;
}

// 14265CA60
void *SND_FindRowPan(unsigned int id)
{
	SndDriverGlobals *globals = g_snd.global_constants;
	return globals ? FindRow(globals->pans, globals->panCount, id) : nullptr;
}

// 14265CAA0
void *SND_FindRowDuckGroup(unsigned int id)
{
	return nullptr;
}

// 14265CDD0
void *SND_FindRowMaster(unsigned int id)
{
	SndDriverGlobals *globals = g_snd.global_constants;
	return globals ? FindRow(globals->masters, globals->masterCount, id) : nullptr;
}

// The runtime getters retry with the default id. The row lookups above never do.
template <typename Row>
static Row *FindWithDefault(Row *rows, unsigned int count, unsigned int id)
{
	Row *row = FindRow(rows, count, id);
	if (!row && id != g_snd.defaultHash)
		row = FindRow(rows, count, g_snd.defaultHash);
	return row;
}

// 14265C780
SndMaster *SND_GetMaster(unsigned int id)
{
	SndDriverGlobals *globals = g_snd.global_constants;
	return globals ? FindWithDefault(globals->masters, globals->masterCount, id) : nullptr;
}

// 14265C7E0
SndFutz *SND_GetFutz(unsigned int id)
{
	SndDriverGlobals *globals = g_snd.global_constants;
	return globals ? FindWithDefault(globals->futzes, globals->futzCount, id) : nullptr;
}

// 14265C840
SndCurve *SND_GetCurveById(unsigned int id)
{
	SndDriverGlobals *globals = g_snd.global_constants;
	SndCurve *curve = FindWithDefault(globals->curves, globals->curveCount, id);
	return curve ? curve : globals->curves;
}

// 14265C8A0
// SND_GetPanByName specialized for "default" at its only caller, SND_InitAfterGlobals.
SndPan *sub_14265C8A0()
{
	SndDriverGlobals *globals = g_snd.global_constants;
	for (unsigned int i = 0; i < globals->panCount; ++i)
		if (!I_strnicmp(globals->pans[i].name, "default", sizeof(globals->pans[i].name)))
			return &globals->pans[i];
	return globals->pans;
}

// 14265CAB0
void *SND_FindRowDuck(unsigned int id)
{
	return FindBankRow(id, &SndBank::ducks, &SndBank::duckCount, false);
}

// The attenuation and low-pass filter patches both use the duck row.
// 14265CC30
void *sub_14265CC30(unsigned int id)
{
	return SND_FindRowDuck(id);
}

// 14265CC40
void *sub_14265CC40(unsigned int id)
{
	return SND_FindRowDuck(id);
}

// 14265CC50
void *SND_FindRowReverb(unsigned int id)
{
	return FindBankRow(id, &SndBank::reverbs, &SndBank::reverbCount, false);
}
