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

// 141D668C0
bool RB_UsingEVFX(const char *viewInfo)
{
	const unsigned char *settings = PostFx(viewInfo);
	return !settings[0x6230] && settings[0x1E3C];
}

// 141D66A10
// The ordinary frontend outline gives way to the two locked variants.
bool RB_UsingKeylineFrontEndFx(const char *viewInfo)
{
	const unsigned char *settings = PostFx(viewInfo);
	return !settings[0x60E8] && !settings[0x60C8] && settings[0x60A8]
		&& *(const int *)(settings + 0x60AC) == 0 && !viewInfo[0xB24C8];
}

// 141D66A50
bool RB_UsingKeylineFrontEndExtracamFx(const char *viewInfo)
{
	const unsigned char *settings = PostFx(viewInfo);
	return settings[0x60A8] && *(const int *)(settings + 0x60AC) == 1 && viewInfo[0xB24C8];
}

// The PS4 build's R_IsTmodeEnabled is inlined here, with an extra veto at +0x2084 on PC.
static bool TmodeEnabled(const unsigned char *settings)
{
	return settings[0x207C] && !settings[0x6230] && !settings[0x2084];
}

// 141D66B30
unsigned char RB_UsingMotionPulseFX(const char *viewInfo)
{
	const unsigned char *settings = PostFx(viewInfo);
	return TmodeEnabled(settings) ? 0 : settings[0x1DDC];
}

// 141D66BD0
bool RB_UsingTacScanFX(const char *viewInfo)
{
	return !RB_UsingEVFX(viewInfo) && TmodeEnabled(PostFx(viewInfo));
}

// 141D66C10
bool RB_UsingHotZoneFX(const char *viewInfo)
{
	return RB_UsingTacScanFX(viewInfo) && *(const int *)(PostFx(viewInfo) + 0x1E60) >= 6;
}

// 141D66C60
unsigned char RB_UsingWeakPointFX(const char *viewInfo)
{
	return RB_UsingEVFX(viewInfo) ? 0 : PostFx(viewInfo)[0x2070];
}

// 141D66CE0
bool RB_UsingHitZoneFX(const char *viewInfo)
{
	if (RB_UsingEVFX(viewInfo))
		return false;
	const unsigned char *settings = PostFx(viewInfo);
	for (int i = 0; i < 8; ++i)
		if (*(const float *)(settings + 0x1FF4 + 0x10 * i) > 0.0f)
			return true;
	return false;
}

// 141D66D50
// The early filters run in RB_PostFxChain and the others in RB_PostFxFromTable. A filter needs at least one
// enabled pass with a material. Some filters also need the view's flag at +0xD5F44.
bool RB_UsingGenericFilter(const char *viewInfo, bool early)
{
	const unsigned char *settings = PostFx(viewInfo);
	if (settings[0x6231])
		return false;
	for (int i = 0; i < 8; ++i)
	{
		const unsigned char *filter = settings + 0x180 + 0x2A8 * i;
		if (!filter[0] || filter[2] != early || (filter[1] && !viewInfo[0xD5F44]))
			continue;
		for (int j = 0; j < 4; ++j)
		{
			const unsigned char *pass = filter + 8 + 0xA8 * j;
			if (pass[0] && *(const void *const *)(pass + 8))
				return true;
		}
	}
	return false;
}

struct PostFxEntry
{
	const char *name;
	int priority;
	char fields[0x44];
};
static_assert(sizeof(PostFxEntry) == 0x50, "PostFxEntry");
extern const PostFxEntry unk_142ECB860[37];

// 141D66DD0
// qsort compares the indices that RB_PostFxFromTable collected, returning the full difference on ties and gaps.
int PFX_SortByPriority(const void *a, const void *b)
{
	return unk_142ECB860[*(const int *)a].priority - unk_142ECB860[*(const int *)b].priority;
}
