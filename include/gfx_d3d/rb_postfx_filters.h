// gfx_d3d/rb_postfx_filters.h: callbacks in the post-effect table.
#pragma once

bool RB_UsingElectrifiedFX(const char *viewInfo);
bool RB_UsingTransportedFX(const char *viewInfo);
unsigned char RB_UsingCatsEyeFX(const char *viewInfo);
bool RB_UsingEVScanlinesFX(const char *viewInfo);
unsigned char RB_UsingRadialPulseFX(const char *viewInfo);
bool sub_141D669C0(const char *viewInfo);
unsigned char sub_141D66A00(const char *viewInfo);
unsigned char sub_141D66A80(const char *viewInfo);
unsigned char sub_141D66A90(const char *viewInfo);
unsigned char RB_UsingSpeedBlurFX(const char *viewInfo);
unsigned char RB_UsingCleanseFX(const char *viewInfo);
unsigned char RB_UsingCleansePulseFX(const char *viewInfo);
bool RB_UsingEACPathFX(const char *viewInfo);
unsigned char RB_UsingRandomFadeFX(const char *viewInfo);

bool RB_UsingEVFX(const char *viewInfo);
bool RB_UsingKeylineFrontEndFx(const char *viewInfo);
bool RB_UsingKeylineFrontEndExtracamFx(const char *viewInfo);
unsigned char RB_UsingMotionPulseFX(const char *viewInfo);
bool RB_UsingTacScanFX(const char *viewInfo);
bool RB_UsingHotZoneFX(const char *viewInfo);
unsigned char RB_UsingWeakPointFX(const char *viewInfo);
bool RB_UsingHitZoneFX(const char *viewInfo);
bool RB_UsingGenericFilter(const char *viewInfo, bool early);
int PFX_SortByPriority(const void *a, const void *b);

bool RB_UsingWaterSheetingFX(const char *viewInfo);
unsigned char RB_UsingScreenDarkeningFX(const char *viewInfo);
bool RB_UsingScreenDarkeningFX2(const char *viewInfo);
bool RB_UsingAberrationFX(const char *viewInfo);
bool RB_UsingEdgeFX(const char *viewInfo);
bool RB_UsingHeatPulseFX(const char *viewInfo);
bool RB_UsingKeylineFx(const char *viewInfo);
unsigned char sub_141D66AA0(const char *viewInfo);
bool RB_UsingWobbleFx(const char *viewInfo);
bool RB_UsingChaserFX(const char *viewInfo);
bool RB_UsingRadioactiveFX(const char *viewInfo);
bool RB_UsingUiHudFX(const char *viewInfo);
bool RB_UsingFsblurFX(const char *viewInfo);
bool RB_UsingBlurAndTint(const char *viewInfo);
bool sub_141D66CC0(const char *viewInfo);

bool RB_SetupAberrationFX(char *state, const char *viewInfo);
bool RB_SetupUiHudFX(char *state, const char *viewInfo);
bool RB_SetupKeylineFrontEndFx(char *state, const char *viewInfo);
bool RB_SetupKeylineFrontEndExtracamFx(char *state, const char *viewInfo);
bool sub_141D68650(char *state, const char *viewInfo);
bool sub_141D68670(char *state, const char *viewInfo);
bool RB_SetupFsblurFX(char *state, const char *viewInfo);
bool RB_SetupBlurAndTint(char *state, const char *viewInfo);
bool sub_141D68CF0(char *state, const char *viewInfo);
bool RB_SetupRandomFadeFX(char *state, const char *viewInfo);
bool RB_SetupSpeedBlurFX(char *state, const char *viewInfo);
bool RB_SetupCleanseFX(char *state, const char *viewInfo);
bool RB_SetupCleansePulseFX(char *state, const char *viewInfo);
bool RB_SetupScreenDarkeningFX(char *state, const char *viewInfo);
bool RB_SetupScreenDarkeningFX2(char *state, const char *viewInfo);

bool RB_SetupEVFX(char *state, const char *viewInfo);
bool RB_SetupEdgeFX(char *state, const char *viewInfo);
bool RB_SetupEVScanlinesFX(char *state, const char *viewInfo);
bool RB_SetupKeylineFx(char *state, const char *viewInfo);
bool RB_SetupWobbleFx(char *state, const char *viewInfo);
bool RB_SetupTacScanFX(char *state, const char *viewInfo);
bool sub_141D692A0(char *state, const char *viewInfo);
bool RB_SetupMotionPulseFX(char *state, const char *viewInfo);
bool RB_SetupRadioactiveFX(char *state, const char *viewInfo);
bool RB_SetupRadialPulseFX(char *state, const char *viewInfo);

bool RB_SetupHotZoneFX(char *state, const char *viewInfo);
bool RB_SetupWeakPointFX(char *state, const char *viewInfo);
bool RB_SetupHitZoneFX(char *state, const char *viewInfo);
bool RB_SetupEACPathFX(char *state, const char *viewInfo);
bool sub_141D69040(char *state, const char *viewInfo);

bool RB_SetupElectrifiedFX(char *state, const char *viewInfo);
bool RB_SetupTransportedFX(char *state, const char *viewInfo);
bool RB_SetupWaterSheetingFX(char *state, const char *viewInfo);
bool RB_SetupCatsEyeFX(char *state, const char *viewInfo);

void RB_PostFx(char *state, const char *viewInfo, int index, bool useTweaks);
void RB_GenericFilterFX(char *state, const char *viewInfo, bool early);
