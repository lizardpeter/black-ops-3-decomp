// The post effects selected by RB_PostFxFromTable. Its 37 entries at 142ECB860 each give a name, a predicate
// (+0x28) and, where needed, a setup function (+0x30). The function names come from the PS4 build's
// gfx_d3d/rb_postfx_filters.cpp. Some predicates return the setting byte as it stands, others test it for nonzero.

#include <math.h>
#include <stdlib.h>

#include "gfx_d3d/rb_postfx_filters.h"
#include "gfx_d3d/rb_backend_bodies.h"
#include "gfx_d3d/rb_compute.h"
#include "gfx_d3d/rb_antialias_bodies.h"
#include "gfx_d3d/rb_draw3d_bodies.h"
#include "universal/sys_critsect.h"
#include "universal/com_math.h"
#include "universal/dvar.h"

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
	unsigned int flags;
	int when;
	int settingsSize;
	int settingsOffset;
	const char **material;
	unsigned char (*usingFx)(const char *viewInfo);
	bool (*setup)(char *state, const char *viewInfo);
	char fields[0x18];
};
static_assert(sizeof(PostFxEntry) == 0x50, "PostFxEntry");
extern const PostFxEntry unk_142ECB860[37];

// 141D66DD0
// qsort compares the indices that RB_PostFxFromTable collected, returning the full difference on ties and gaps.
int PFX_SortByPriority(const void *a, const void *b)
{
	return unk_142ECB860[*(const int *)a].priority - unk_142ECB860[*(const int *)b].priority;
}

// The renderer's dvars for the filters. The PC build registers them by hash.
extern const dvar_t *unk_1486BF380;
extern const dvar_t *r_waterSheetingFX_allowed;
extern const dvar_t *r_radioactiveFX_enable;
extern const dvar_t *r_heatPulseFX_enable;
extern const dvar_t *r_ev_testenable;
extern const dvar_t *r_uiHudFX_enable;
extern const dvar_t *r_blurAndTintEnable;
extern const dvar_t *r_waterSheetingFX_enable;
extern const dvar_t *r_chaserFX_enable;
extern const dvar_t *r_aberrationFX_enable;
extern const dvar_t *r_postFxWobble;
extern const dvar_t *r_graphicContentBlur;
extern const dvar_t *r_eacPathFX_enable;
extern const dvar_t *r_makeDark_enable;

extern const char *unk_1486EFCE0;  // screen darkening material
extern const char *unk_1486EFB30;  // default material

// 141D667F0
bool RB_UsingWaterSheetingFX(const char *viewInfo)
{
	if (!Dvar_GetBool(r_waterSheetingFX_allowed))
		return false;
	return PostFx(viewInfo)[0x160] || (Dvar_GetBool(r_waterSheetingFX_enable) && *(const float *)(PostFx(viewInfo) + 0x140) > 0.0f);
}

// 141D66850
// The game also skips the effect when its material shares its texture table with the default material.
unsigned char RB_UsingScreenDarkeningFX(const char *viewInfo)
{
	if (!unk_1486EFCE0 || *(const void *const *)(unk_1486EFCE0 + MATERIAL_TEXTURES) == *(const void *const *)(unk_1486EFB30 + MATERIAL_TEXTURES))
		return 0;
	return PostFx(viewInfo)[0x6234];
}

// 141D66890
bool RB_UsingScreenDarkeningFX2(const char *)
{
	return Dvar_GetBool(r_makeDark_enable);
}

// 141D668B0
bool RB_UsingAberrationFX(const char *)
{
	return Dvar_GetBool(r_aberrationFX_enable);
}

// 141D668E0
bool RB_UsingEdgeFX(const char *)
{
	return Dvar_GetBool(r_ev_testenable);
}

// 141D66900
bool RB_UsingHeatPulseFX(const char *)
{
	return Dvar_GetBool(r_heatPulseFX_enable);
}

// Both keyline passes yield to the view's other effects. The settings pointer is read again after Dvar_GetBool.
static bool KeylineAllowed(const char *viewInfo)
{
	const unsigned char *settings = PostFx(viewInfo);
	return !settings[0x6230] && !viewInfo[0xB2625] && !settings[0x1E3C] && !TmodeEnabled(settings)
		&& !Dvar_GetBool(r_eacPathFX_enable) && !PostFx(viewInfo)[0x2070];
}

// 141D66920
bool RB_UsingKeylineFx(const char *viewInfo)
{
	if (PostFx(viewInfo)[0x6210] || !KeylineAllowed(viewInfo))
		return false;
	const unsigned char *settings = PostFx(viewInfo);
	if (!settings[0x1D64])
		return settings[0x1D84] != 0;
	return *(const int *)(settings + 0x1D68) < 2 || !settings[0x6232];
}

// 141D66AA0  keyline depth
unsigned char sub_141D66AA0(const char *viewInfo)
{
	return KeylineAllowed(viewInfo) ? PostFx(viewInfo)[0x6108] : 0;
}

// 141D66B20
bool RB_UsingWobbleFx(const char *)
{
	return Dvar_GetBool(r_postFxWobble);
}

// 141D66B60
bool RB_UsingChaserFX(const char *)
{
	return Dvar_GetBool(r_chaserFX_enable);
}

// 141D66B70
bool RB_UsingRadioactiveFX(const char *viewInfo)
{
	return PostFx(viewInfo)[0x6128] || Dvar_GetBool(r_radioactiveFX_enable);
}

// 141D66BC0
bool RB_UsingUiHudFX(const char *)
{
	return Dvar_GetBool(r_uiHudFX_enable);
}

// 141D66C90
bool RB_UsingFsblurFX(const char *)
{
	return Dvar_GetBool(r_graphicContentBlur);
}

// 141D66CA0
bool RB_UsingBlurAndTint(const char *viewInfo)
{
	return PostFx(viewInfo)[0x6138] || Dvar_GetBool(r_blurAndTintEnable);
}

// 141D66CC0  Circle Mask
bool sub_141D66CC0(const char *)
{
	return Dvar_GetFloat(unk_1486BF380) > 0.0f;
}

// ---- setup callbacks ------------------------------------------------------------------------------------------
// The filters reuse the same block of shader constants. Every assignment advances the slot's version, even if
// the value is unchanged. The caller draws the effect when its setup returns true.

using compute::SetConstant;

extern const dvar_t *r_blurAndTintLevel;  // blur and tint amount

// 141D68440
bool RB_SetupAberrationFX(char *, const char *)
{
	return true;
}

// 141D68450
bool RB_SetupUiHudFX(char *state, const char *)
{
	SetConstant(state, 0x33, 0.5f, 1.0f, 0.0f, 0.0f);
	SetConstant(state, 0x34, 0.0f, 1.0f, 1.0f, 0.0f);
	return true;
}

// 141D68610
bool RB_SetupKeylineFrontEndFx(char *state, const char *)
{
	SetConstant(state, 0x33, 0.0f, 0.0f, 0.0f, 0.0f);
	return true;
}

// 141D68630
bool RB_SetupKeylineFrontEndExtracamFx(char *state, const char *)
{
	SetConstant(state, 0x33, 1.0f, 0.0f, 0.0f, 0.0f);
	return true;
}

// 141D68650  keyline frontend locked
bool sub_141D68650(char *state, const char *)
{
	return RB_SetupKeylineFrontEndFx(state, nullptr);
}

// 141D68670  keyline frontend tokenlocked
bool sub_141D68670(char *state, const char *)
{
	return RB_SetupKeylineFrontEndFx(state, nullptr);
}

// 141D68C60
bool RB_SetupFsblurFX(char *state, const char *)
{
	SetConstant(state, 0x33, 1.0f, 0.0f, 0.0f, 0.0f);
	return true;
}

// 141D68C80
bool RB_SetupBlurAndTint(char *state, const char *viewInfo)
{
	float amount = Dvar_GetBool(r_blurAndTintEnable) ? Dvar_GetFloat(r_blurAndTintLevel) : *(const float *)(PostFx(viewInfo) + 0x613C);
	SetConstant(state, 0x33, amount, 0.0f, 0.0f, 0.0f);
	return true;
}

// 141D68CF0  Circle Mask
bool sub_141D68CF0(char *state, const char *)
{
	SetConstant(state, 0x33, Dvar_GetFloat(unk_1486BF380), 0.0f, 0.0f, 0.0f);
	return true;
}

// 141D693A0
bool RB_SetupRandomFadeFX(char *state, const char *viewInfo)
{
	SetConstant(state, 0x33, *(const float *)(PostFx(viewInfo) + 0x206C), 0.0f, 0.0f, 0.0f);
	return true;
}

// 141D69570
bool RB_SetupSpeedBlurFX(char *state, const char *viewInfo)
{
	const float *blur = (const float *)(PostFx(viewInfo) + 0x1E10);
	SetConstant(state, 0x33, blur[0], blur[1], blur[2], blur[3]);
	SetConstant(state, 0x34, blur[4], 0.0f, 0.0f, 0.0f);
	return true;
}

// 141D695F0
bool RB_SetupCleanseFX(char *state, const char *viewInfo)
{
	const float *cleanse = (const float *)(PostFx(viewInfo) + 0x1E28);
	SetConstant(state, 0x33, cleanse[1], cleanse[2], cleanse[0], 0.0f);
	return true;
}

// 141D69640
bool RB_SetupCleansePulseFX(char *, const char *)
{
	return true;
}

// 141D6A690
bool RB_SetupScreenDarkeningFX(char *state, const char *viewInfo)
{
	SetConstant(state, 0x33, *(const float *)(PostFx(viewInfo) + 0x6238), 0.0f, 0.0f, 1.0f);
	return true;
}

// 141D6A6C0
bool RB_SetupScreenDarkeningFX2(char *state, const char *)
{
	SetConstant(state, 0x33, 1.0f, 0.0f, 0.0f, 1.0f);
	return true;
}

extern const dvar_t *r_radioactiveIntensity;
extern const dvar_t *r_ev_screen_scale;
extern const dvar_t *r_ev_edgewidth;
extern const dvar_t *r_ev_geometryrange;
extern const dvar_t *r_ev_distance;
extern const dvar_t *r_ev_targetrange;
extern const dvar_t *r_ev_random_edge;
extern const dvar_t *r_ev_screen_threshold;
extern const dvar_t *r_radioactiveBlur;
extern const dvar_t *r_ev_random_ground;
extern const dvar_t *r_ev_width;
extern const dvar_t *r_tacScan_Scale;
extern const dvar_t *r_ev_rate;
extern const dvar_t *r_ev_edgethickness;
extern const dvar_t *r_ev_targetwidth;
extern const dvar_t *r_radioactiveSpeed;

static void SetVector(char *state, int index, const float *v)
{
	SetConstant(state, index, v[0], v[1], v[2], v[3]);
}

static void SetInverseView(char *state, int first, const char *viewInfo)
{
	alignas(16) float inverse[16];
	MatrixInverse44((const float *)viewInfo, inverse);
	for (int row = 0; row < 4; ++row)
		SetVector(state, first + row, inverse + row * 4);
}

static void SetFilterScale(char *state, const char *viewInfo, const dvar_t *amount)
{
	const float x = *(const float *)(viewInfo + 0x280);
	const float y = *(const float *)(viewInfo + 0x284);
	SetConstant(state, 0x42, Dvar_GetFloat(amount), 0.0f, x + x, y + y);
}

// EV and Edge read the same two groups of dvars, in the same order. EV supplies defaults for a zero y.
static void SetEdgeConstants(char *state, bool ev)
{
	float x = Dvar_GetFloat(r_ev_rate);
	float y = Dvar_GetFloat(r_ev_geometryrange);
	float z = Dvar_GetFloat(r_ev_distance);
	float w = Dvar_GetFloat(r_ev_width);
	SetConstant(state, 0x33, x, ev && y == 0.0f ? 10000.0f : y, z, w);

	x = Dvar_GetFloat(r_ev_edgewidth);
	y = Dvar_GetFloat(r_ev_targetrange);
	z = Dvar_GetFloat(r_ev_targetwidth);
	w = Dvar_GetFloat(r_ev_edgethickness);
	SetConstant(state, 0x34, x, ev && y == 0.0f ? 1200.0f : y, z, w);
}

static void SetScanlineScale(char *state, const char *viewInfo)
{
	const float x = *(const float *)(viewInfo + 0x280);
	const float y = *(const float *)(viewInfo + 0x284);
	SetConstant(state, 0x42, 0.0f, 0.0f, x + x, y + y);
}

// 141D67A70
bool RB_SetupEVFX(char *state, const char *viewInfo)
{
	SetEdgeConstants(state, true);
	const float x = Dvar_GetFloat(r_ev_screen_scale);
	const float y = Dvar_GetFloat(r_ev_screen_threshold);
	const float z = Dvar_GetFloat(r_ev_random_ground);
	const float w = Dvar_GetFloat(r_ev_random_edge);
	SetConstant(state, 0x35, x, y, z, w);
	SetScanlineScale(state, viewInfo);
	SetInverseView(state, 0x36, viewInfo);
	return true;
}

// 141D67CC0
bool RB_SetupEdgeFX(char *state, const char *viewInfo)
{
	SetEdgeConstants(state, false);
	SetScanlineScale(state, viewInfo);
	return true;
}

// 141D67E00
bool RB_SetupEVScanlinesFX(char *state, const char *viewInfo)
{
	SetConstant(state, 0x33, 50.0f, 10000.0f, 0.5f, 1.0f);
	SetConstant(state, 0x34, 800.0f, 1200.0f, 0.0f, 0.0f);
	SetScanlineScale(state, viewInfo);
	return true;
}

static void SetKeyline(char *state, int first, const float *values)
{
	SetVector(state, first, values);
	SetConstant(state, first + 1, values[4], values[5], 0.0f, 0.0f);
}

// 141D684A0  shared by the ordinary and depth keylines
bool RB_SetupKeylineFx(char *state, const char *viewInfo)
{
	const unsigned char *settings = PostFx(viewInfo);
	SetKeyline(state, 0x33, (const float *)(settings + 0x1D6C));
	SetKeyline(state, 0x35, (const float *)(settings + 0x1D8C));
	SetFilterScale(state, viewInfo, r_tacScan_Scale);
	return true;
}

// 141D68690
bool RB_SetupWobbleFx(char *state, const char *viewInfo)
{
	SetConstant(state, 0x33, 1.0f, 0.0f, 0.0f, 0.0f);
	SetFilterScale(state, viewInfo, r_tacScan_Scale);
	return true;
}

// 141D68730
// The inverse overwrites the first two constants. Their versions have already advanced once.
bool RB_SetupTacScanFX(char *state, const char *viewInfo)
{
	SetConstant(state, 0x33, 0.0f, 0.0f, 2.0f, 10.0f);
	SetConstant(state, 0x34, 1000000.0f, 0.01f, 0.0f, 0.0f);
	SetFilterScale(state, viewInfo, r_tacScan_Scale);
	SetInverseView(state, 0x33, viewInfo);
	return true;
}

// 141D692A0  CODCaster keyline
bool sub_141D692A0(char *state, const char *viewInfo)
{
	SetKeyline(state, 0x33, (const float *)(PostFx(viewInfo) + 0x6218));
	SetFilterScale(state, viewInfo, r_tacScan_Scale);
	return true;
}

// 141D693D0
bool RB_SetupMotionPulseFX(char *state, const char *viewInfo)
{
	const float *pulse = (const float *)(PostFx(viewInfo) + 0x1DE0);
	SetVector(state, 0x33, pulse);
	SetConstant(state, 0x34, pulse[4], pulse[5], pulse[6], 0.0f);
	SetVector(state, 0x35, pulse + 8);
	return true;
}

// 141D694B0
bool RB_SetupRadioactiveFX(char *state, const char *viewInfo)
{
	if (Dvar_GetBool(r_radioactiveFX_enable))
	{
		const float x = Dvar_GetFloat(r_radioactiveBlur);
		const float y = Dvar_GetFloat(r_radioactiveSpeed);
		const float z = Dvar_GetFloat(r_radioactiveIntensity);
		SetConstant(state, 0x33, x, y, z, 0.0f);
	}
	else
	{
		const float *values = (const float *)(PostFx(viewInfo) + 0x612C);
		SetConstant(state, 0x33, values[0], values[1], values[2], 0.0f);
	}
	return true;
}

// 141D69650
bool RB_SetupRadialPulseFX(char *state, const char *viewInfo)
{
	const float *pulse = (const float *)(PostFx(viewInfo) + 0x1DB0);
	SetVector(state, 0x33, pulse);
	SetVector(state, 0x34, pulse + 4);
	SetConstant(state, 0x35, pulse[8], pulse[9], 0.0f, 0.0f);
	return true;
}

extern const dvar_t *r_tacScan_Eps;
extern const dvar_t *r_eacPath_Step;
extern const dvar_t *r_hotZone_angle2;
extern const dvar_t *r_eacPath_Radius;
extern const dvar_t *r_hotZone_radius1;
extern const dvar_t *r_hotZone_radius2;
extern const dvar_t *r_hotZone_heightlim;
extern const dvar_t *r_hotZone_zgradiant;
extern const dvar_t *r_hotZone_angle1;

static void SetZoneView(char *state, const char *viewInfo)
{
	const float x = *(const float *)(viewInfo + 0x280);
	const float y = *(const float *)(viewInfo + 0x284);
	const float epsilon = Dvar_GetFloat(r_tacScan_Eps);
	const float scale = Dvar_GetFloat(r_tacScan_Scale);
	SetConstant(state, 0x42, scale, epsilon, x + x, y + y);
	SetInverseView(state, 0x33, viewInfo);
}

// 141D68880
bool RB_SetupHotZoneFX(char *state, const char *viewInfo)
{
	const float *zones = (const float *)(PostFx(viewInfo) + 0x1E64);
	for (int i = 0; i < 24; ++i)
		SetVector(state, 0x43 + i, zones + 4 * i);

	const float w = Dvar_GetFloat(r_hotZone_angle2);
	const float z = Dvar_GetFloat(r_hotZone_angle1);
	const float y = Dvar_GetFloat(r_hotZone_radius2);
	const float x = Dvar_GetFloat(r_hotZone_radius1);
	SetConstant(state, 0x40, x, y, z, w);
	const float heightLimit = Dvar_GetFloat(r_hotZone_heightlim);
	const float zGradient = Dvar_GetFloat(r_hotZone_zgradiant);
	SetConstant(state, 0x41, zGradient, heightLimit, 0.0f, 0.0f);
	SetZoneView(state, viewInfo);
	return true;
}

// 141D68AA0
// These five points are literals in the executable, regardless of the level being drawn.
bool RB_SetupWeakPointFX(char *state, const char *viewInfo)
{
	const float x = *(const float *)(viewInfo + 0x280);
	const float y = *(const float *)(viewInfo + 0x284);
	SetConstant(state, 0x42, *(const float *)(PostFx(viewInfo) + 0x2074), 0.0f, x + x, y + y);
	SetInverseView(state, 0x33, viewInfo);
	SetConstant(state, 0x43, 2504.0f, -23902.0f, -53.0f, 1.0f);
	SetConstant(state, 0x44, 2860.0f, -24222.0f, -36.0f, 1.0f);
	SetConstant(state, 0x45, 4308.0f, -23475.0f, 23.0f, 1.0f);
	SetConstant(state, 0x46, 3561.0f, -24847.0f, -16.0f, 1.0f);
	SetConstant(state, 0x47, 3599.0f, -23226.0f, 32.0f, 1.0f);
	return true;
}

// 141D68D30
bool RB_SetupHitZoneFX(char *state, const char *viewInfo)
{
	const float *zones = (const float *)(PostFx(viewInfo) + 0x1FE8);
	for (int i = 0; i < 8; ++i)
		SetVector(state, 0x43 + i, zones + 4 * i);
	SetZoneView(state, viewInfo);
	return true;
}

// 141D68EB0
// Walk the ring backwards, sampling the step size again for every point. The first index is used as stored.
bool RB_SetupEACPathFX(char *state, const char *viewInfo)
{
	int index = *(const int *)(PostFx(viewInfo) + 0x20A0);
	for (int i = 0; i < 16; ++i)
	{
		const float *path = (const float *)(PostFx(viewInfo) + 0x20A4);
		SetVector(state, 0x43 + i, path + 4LL * index);
		index = ((unsigned int)index - (unsigned int)Dvar_GetInt(r_eacPath_Step)) & 0x3FF;
	}
	SetFilterScale(state, viewInfo, r_eacPath_Radius);
	SetInverseView(state, 0x33, viewInfo);
	return true;
}

// 141D69040  Dragon Strike
// The first vector is copied even for a disabled strike. Its two other vectors are then cleared.
bool sub_141D69040(char *state, const char *viewInfo)
{
	const unsigned char *settings = PostFx(viewInfo);
	for (int i = 0; i < 4; ++i)
	{
		const unsigned char *strike = settings + 0x6140 + i * 0x34;
		const float *values = (const float *)(strike + 4);
		const int first = 0x43 + i * 3;
		SetVector(state, first, values);
		if (strike[0])
		{
			SetConstant(state, first + 1, values[4], values[5], values[6], 1.0f);
			SetConstant(state, first + 2, values[8], values[9], values[10], 0.0f);
		}
		else
		{
			SetConstant(state, first + 1, 0.0f, 0.0f, 0.0f, 0.0f);
			SetConstant(state, first + 2, 0.0f, 0.0f, 0.0f, 0.0f);
		}
	}
	SetFilterScale(state, viewInfo, r_eacPath_Radius);
	SetInverseView(state, 0x33, viewInfo);
	return true;
}

// These three effects have the same timing fields and distortion controls (PS4: GfxCompositeFx).
struct GfxCompositeFx
{
	float distortionScale[2];
	float blurRadius;
	float distortionMagnitude;
	char unk10[12];
	unsigned int startMSec;
	unsigned int currentTime;
	int duration;
	unsigned char enabled;
};
static_assert(sizeof(GfxCompositeFx) == 0x2C, "GfxCompositeFx");

static float CompositeFade(const GfxCompositeFx *fx)
{
	// Keep the integer wrap and the two roundings. Computing elapsed / duration instead can change the first frame.
	const int remaining = (int)(fx->startMSec - fx->currentTime + fx->duration);
	return 1.0f - (float)remaining / (float)fx->duration;
}

static bool SetupDistortion(char *state, const GfxCompositeFx *fx)
{
	float fade = 1.0f;
	if (fx->duration)
	{
		fade = CompositeFade(fx);
		if (fade <= 0.0f)
			return false;
		if (fade > 1.0f)
			fade = 1.0f;
	}
	const float y = fx->distortionScale[1];
	backend::SetConstantIfNew(state, 0x33, fx->distortionScale[0], y, y > 0.0f ? 1.0f / y : 0.0f, fx->distortionMagnitude);
	backend::SetConstantIfNew(state, 0x34, fade, 0.0f, 0.0f, 0.0f);
	return true;
}

// 141D67E90
bool RB_SetupElectrifiedFX(char *state, const char *viewInfo)
{
	return SetupDistortion(state, (const GfxCompositeFx *)(PostFx(viewInfo) + 0x16C8));
}

// 141D68020
bool RB_SetupTransportedFX(char *state, const char *viewInfo)
{
	return SetupDistortion(state, (const GfxCompositeFx *)(PostFx(viewInfo) + 0x16F4));
}

// 141D6A510
// Water uses the same fraction without clamping. Its phase is periodic in the scene's floatTime.
bool RB_SetupWaterSheetingFX(char *state, const char *viewInfo)
{
	const float time = *(const float *)(state + 0x22C8);
	const float angle = (time - floorf(time)) * 6.2831855f;
	const float sine = sinf(angle);
	const float cosine = cosf(angle);
	const GfxCompositeFx *fx = (const GfxCompositeFx *)(PostFx(viewInfo) + 0x138);
	const float scale = fx->distortionScale[1] > 0.0f ? fx->distortionScale[1] : 0.0f;
	const float fade = fx->duration ? CompositeFade(fx) : 0.0f;
	const float x = sine * fx->distortionScale[0];
	const float y = 1.0f - scale * time;
	SetConstant(state, 0x33, 1.0f, 0.475f, cosine * 0.5f, sine * 0.5f);
	SetConstant(state, 0x34, x, y, x * 0.475f, y * 0.475f);
	SetConstant(state, 0x35, 1.0f - (fade + fade), fx->distortionMagnitude, 0.0f, 0.0f);
	return true;
}

extern const dvar_t *r_catsEyeReset;
extern const dvar_t *r_catsEyeBlur;
extern const dvar_t *r_catsEyeDecolor;
extern const dvar_t *r_catsEyeNoise;
extern const dvar_t *r_catsEyeTexture;
extern const dvar_t *r_catsEyeAberation;
extern const dvar_t *r_catsEyeDistortion;
extern const dvar_t *r_catsEyeBlurTint;
extern const dvar_t *r_FilmIsoNoiseEnable;
extern const dvar_t *r_FilmIsoMax;
extern const dvar_t *r_FilmIsoMin;
extern const dvar_t *r_FilmIsoNoise;
void Dvar_SetVec2(const dvar_t *dvar, float x, float y);

// 141D681B0
// Reset changes the dvars before the shader constants are taken from them. The two vector dvars may be
// absent or hold a separate value for each session mode.
bool RB_SetupCatsEyeFX(char *state, const char *)
{
	if (Dvar_GetBool(r_catsEyeReset))
	{
		Dvar_SetBool(r_catsEyeReset, false, DVAR_SOURCE_INTERNAL);
		Dvar_SetFloat(r_catsEyeBlur, 0.45f, DVAR_SOURCE_INTERNAL);
		Dvar_SetFloat(r_catsEyeNoise, 0.0f, DVAR_SOURCE_INTERNAL);
		Dvar_SetFloat(r_catsEyeTexture, 0.45f, DVAR_SOURCE_INTERNAL);
		Dvar_SetFloat(r_catsEyeAberation, 0.0f, DVAR_SOURCE_INTERNAL);
		Dvar_SetVec2(r_catsEyeDistortion, 0.0f, 1.0f);
		Dvar_SetBool(r_FilmIsoNoiseEnable, true, DVAR_SOURCE_INTERNAL);
		Dvar_SetFloat(r_FilmIsoMax, 25600.0f, DVAR_SOURCE_INTERNAL);
		Dvar_SetFloat(r_FilmIsoMin, 1600.0f, DVAR_SOURCE_INTERNAL);
		Dvar_SetFloat(r_FilmIsoNoise, 2.0f, DVAR_SOURCE_INTERNAL);
	}

	const dvar_t *distortion = OfSessionMode(r_catsEyeDistortion);
	const float x = distortion ? distortion->current.vector[0] : 0.0f;
	const float y = distortion ? distortion->current.vector[1] : 0.0f;
	const float blur = Dvar_GetFloat(r_catsEyeBlur);
	const float decolor = Dvar_GetFloat(r_catsEyeDecolor);
	const float noise = Dvar_GetFloat(r_catsEyeNoise);
	SetConstant(state, 0x33, blur, decolor, x, noise);
	const float aberration = Dvar_GetFloat(r_catsEyeAberation);
	const float texture = Dvar_GetFloat(r_catsEyeTexture);
	SetConstant(state, 0x34, aberration, texture, y, noise);
	const dvar_t *tint = OfSessionMode(r_catsEyeBlurTint);
	if (tint)
	{
		const float *rgb = tint->current.vector;
		SetConstant(state, 0x35, rgb[0], rgb[1], rgb[2], 1.0f);
	}
	else
	{
		SetConstant(state, 0x35, 0.0f, 0.0f, 0.0f, 1.0f);
	}
	return true;
}

extern const dvar_t *r_postFxIndex;
extern const dvar_t *r_postFxUseTweaks;
extern unsigned char unk_14FEB3B48[37];

// The view's two working targets can be exchanged by a filter. The first group borrows the scene target,
// the second continues from the last result and the extra camera uses a separate copy of the scene.
static unsigned short &PostFxTarget(const char *viewInfo, int offset)
{
	return *(unsigned short *)(const_cast<char *>(viewInfo) + offset);
}

// 141D69720
void RB_PostFxFromTable(char *state, const char *viewInfo, int when)
{
	ScopedCriticalSection lock;
	ScopedCriticalSection_Construct(&lock, CRITSECT_D3D_CONTEXT, SCOPED_CRITSECT_NORMAL);
	unsigned short &source = PostFxTarget(viewInfo, antialias::VI_LINEAR_SRC);
	unsigned short &dest = PostFxTarget(viewInfo, antialias::VI_LINEAR_DST);
	const unsigned short savedSource = source;
	const unsigned short savedDest = dest;
	if (!PostFx(viewInfo)[0x6231])
	{
		if (when == 1 || when == 4)
		{
			if (when == 1)
				memset(unk_14FEB3B48, 0, sizeof(unk_14FEB3B48));
			draw3d::BeginView(state, viewInfo);
			draw3d::SetViewRect(state, viewInfo);
			source = PostFxTarget(viewInfo, draw3d::VI_SCENE_TARGET);
			dest = when == 4 ? PostFxTarget(viewInfo, draw3d::VI_SCENE_COPY_TARGET) : source;
		}
		else if (when == 2)
		{
			dest = PostFxTarget(viewInfo, 0xB0DFE);
			source = PostFxTarget(viewInfo, dest == PostFxTarget(viewInfo, 0xB0E4A) ? 0xB0E48 : 0xB0E4A);
		}

		const int forced = Dvar_GetInt(r_postFxIndex);
		if (forced >= 0)
		{
			if (unk_142ECB860[forced].when == when)
				RB_PostFx(state, viewInfo, forced, Dvar_GetBool(r_postFxUseTweaks));
		}
		else
		{
			int active[37];
			int count = 0;
			for (int i = 0; i < 37; ++i)
			{
				const PostFxEntry &fx = unk_142ECB860[i];
				if (fx.when != when)
					continue;
				if ((fx.flags & 1) && !*(const int *)(*(const char *const *)(viewInfo + 0x1428) + 0x1C8))
					continue;
				if (fx.usingFx && fx.usingFx(viewInfo))
					active[count++] = i;
			}
			if (count)
			{
				if (when == 4)
					sub_141D457F0(state, PostFxTarget(viewInfo, draw3d::VI_SCENE_TARGET), RT_COLOR0,
					              PostFxTarget(viewInfo, draw3d::VI_SCENE_COPY_TARGET), RT_COLOR0);
				qsort(active, count, sizeof(active[0]), PFX_SortByPriority);
				for (int i = 0; i < count; ++i)
					RB_PostFx(state, viewInfo, active[i], false);
			}
		}

		if (when == 3)
		{
			if (RB_UsingGenericFilter(viewInfo, false))
				RB_GenericFilterFX(state, viewInfo, false);
		}
		else if (when == 2)
			PostFxTarget(viewInfo, 0xB0DFE) = dest;
		else if (when == 1)
		{
			source = savedSource;
			dest = savedDest;
		}
	}
	ScopedCriticalSection_Destruct(&lock);
}
