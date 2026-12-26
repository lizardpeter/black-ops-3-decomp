// The post effects selected by RB_PostFxFromTable. Its 37 entries at 142ECB860 each give a name, a predicate
// (+0x28) and, where needed, a setup function (+0x30). The function names come from the PS4 build's
// gfx_d3d/rb_postfx_filters.cpp. Some predicates return the setting byte as it stands, others test it for nonzero.

#include "gfx_d3d/rb_postfx_filters.h"

static const unsigned char *PostFx(const char *viewInfo)
{
	return *(const unsigned char *const *)(viewInfo + 0x400);
}

// 141D667B0
bool RB_UsingElectrifiedFX(const char *viewInfo)
{
	return PostFx(viewInfo)[0x16F0] != 0;
}

// 141D667D0
bool RB_UsingTransportedFX(const char *viewInfo)
{
	return PostFx(viewInfo)[0x171C] != 0;
}

// 141D668A0
unsigned char RB_UsingCatsEyeFX(const char *viewInfo)
{
	return PostFx(viewInfo)[0x1DA4];
}

// 141D668F0
bool RB_UsingEVScanlinesFX(const char *)
{
	return false;
}

// 141D66910
unsigned char RB_UsingRadialPulseFX(const char *viewInfo)
{
	return PostFx(viewInfo)[0x1DD8];
}

// 141D669C0  Dragon Strike
bool sub_141D669C0(const char *viewInfo)
{
	const unsigned char *settings = PostFx(viewInfo);
	for (int i = 0; i < 4; ++i)
		if (settings[0x6140 + i * 0x34])
			return true;
	return false;
}

// 141D66A00  CODCaster keyline
unsigned char sub_141D66A00(const char *viewInfo)
{
	return PostFx(viewInfo)[0x6210];
}

// 141D66A80  keyline frontend locked
unsigned char sub_141D66A80(const char *viewInfo)
{
	return PostFx(viewInfo)[0x60C8];
}

// 141D66A90  keyline frontend tokenlocked
unsigned char sub_141D66A90(const char *viewInfo)
{
	return PostFx(viewInfo)[0x60E8];
}

// 141D66B90
unsigned char RB_UsingSpeedBlurFX(const char *viewInfo)
{
	return PostFx(viewInfo)[0x1E24];
}

// 141D66BA0
unsigned char RB_UsingCleanseFX(const char *viewInfo)
{
	return PostFx(viewInfo)[0x1E34];
}

// 141D66BB0
unsigned char RB_UsingCleansePulseFX(const char *viewInfo)
{
	return PostFx(viewInfo)[0x1E38];
}

// 141D66D30
bool RB_UsingEACPathFX(const char *)
{
	return false;
}

// 141D66D40
unsigned char RB_UsingRandomFadeFX(const char *viewInfo)
{
	return PostFx(viewInfo)[0x2068];
}
