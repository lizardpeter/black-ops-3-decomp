// P0009: r_refreshRate accepts up to 1000 Hz (B0012). P0021: registers r_lateLatch (docs/late-latch.md).
// P0033: V-Sync is off by default (R_RegisterDvars3, at the end of this file).
//
// The original registers r_refreshRate with the domain [1, 240]. Dvar_SetVariant rejects anything outside a dvar's
// domain and keeps the old value, so on a monitor faster than 240 Hz: the first-run hardware detection (141DA9620)
// tries to set the fastest mode's rate and is refused (the default, 60, stays); choosing a faster rate in the menu or
// the console is refused too; and the swap chain (141DA7A00) then picks the mode closest to at most 240. Display-mode
// enumeration has no limit of its own and com_maxfps already goes to 1000, so the domain is the only cap. The enhanced
// build allows up to 1000 Hz, com_maxfps's own ceiling; the default and everything else this function registers
// are unchanged. docs/refresh-rate.md.

#include "universal/dvar.h"
#include "gfx_d3d/r_dvars.h"
#include "../sound/snd_wasapi.h"
#include "r_late_latch.h"
#include "../gfx_vk/r_latency.h"

#define T7_SOURCE "gfx_d3d/r_dvars.cpp"
#include <t7_static.h>

T7_STATIC const dvar_t *s_developer T7_AT("", "s_developer");
T7_STATIC const dvar_t *s_sv_cheats T7_AT("", "s_sv_cheats");
T7_STATIC const char *s_debugShowNames[] T7_AT("", "s_debugShowNames");
T7_STATIC const char *s_sizeNames[] T7_AT("", "s_sizeNames");
T7_STATIC const char *s_textureAnisoNames[] T7_AT("", "s_textureAnisoNames");
T7_STATIC const char *s_maxTextureSizeNames[] T7_AT("", "s_maxTextureSizeNames");
T7_STATIC const char *s_colorMapNames[] T7_AT("", "s_colorMapNames");
T7_STATIC const char *s_specularGlossMapNames[] T7_AT("", "s_specularGlossMapNames");
T7_STATIC const char *s_alphaMapNames[] T7_AT("", "s_alphaMapNames");
T7_STATIC const char *s_specularMapNames[] T7_AT("", "s_specularMapNames");
T7_STATIC const char *s_glossMapNames[] T7_AT("", "s_glossMapNames");
T7_STATIC const char *s_occlusionMapNames[] T7_AT("", "s_occlusionMapNames");
T7_STATIC const char *s_showPenetrationNames[] T7_AT("", "s_showPenetrationNames");
T7_STATIC const char *s_showCollisionNames[] T7_AT("", "s_showCollisionNames");
T7_STATIC const char *s_showCollisionGroupNames[] T7_AT("", "s_showCollisionGroupNames");
T7_STATIC const char *s_showCollisionPolyTypeNames[] T7_AT("", "s_showCollisionPolyTypeNames");
T7_STATIC const char *s_forceLodNames[] T7_AT("", "s_forceLodNames");

// 141D976E0  gfx_d3d/r_dvars.cpp
void R_RegisterDvars7()
{
	r_exposureTweak = Dvar_RegisterBool(0x0488B535, "", false, 0x40, "", false);
	r_exposureValue = Dvar_RegisterFloat(0x9E388F86, "", 3.0f, -32.0f, 31.0f, 0x40, "", false);
	r_exposureEyeWeight = Dvar_RegisterFloat(0xDBE3190E, "", 0.5f, 0.0f, 1.0f, 0x40, "", false);
	Dvar_RegisterVec3(0xADC8196C, "", 0.0f, 0.0f, 0.0f, -5.0f, 5.0f, 0x40, "", false);  // r_finalShiftX
	Dvar_RegisterVec3(0xD3CA93D5, "", 0.0f, 0.0f, 0.0f, -5.0f, 5.0f, 0x40, "", false);  // r_finalShiftY
	Dvar_RegisterBool(0x15730EA4, "", false, 0x100, "", false);  // r_primaryLightUseTweaks
	Dvar_RegisterFloat(0x24674DDB, "", 1.0f, 0.0f, 10.0f, 0x100, "", false);  // r_primaryLightTweakDiffuseStrength
	Dvar_RegisterFloat(0xFBC093DE, "", 1.0f, 0.0f, 10.0f, 0x100, "", false);  // r_primaryLightTweakSpecularStrength
	r_num_viewports = Dvar_RegisterInt(0x42AC6A90, "", 0, 0, 4, 0x0, "", false);
	s_developer = Dvar_RegisterInt(0x3C109F4D, "", 0, 0, 2, 0x0, "", false);
	s_sv_cheats = Dvar_RegisterBool(0xF70E34E1, "", false, 0x24, "", false);
	r_monitor = Dvar_RegisterInt(0x5FE4031A, "", 0, 0, 8, 0x10, "", false);
	r_currentMonitor = Dvar_RegisterInt(0x383BE173, "", 0, 0, 8, 0x0, "", false);
	r_monitorCount = Dvar_RegisterInt(0x69CBE7A7, "", 0, 0, 8, 0x0, "", false);
	r_mode = Dvar_RegisterString(0x236AF761, "", "800x600", 0x10, "", false);
	r_refreshRate = Dvar_RegisterFloat(0x3727533B, "", 60.0f, 1.0f, 1000.0f, 0x10, "", false);  // P0009: was 240
	r_sceneResolutionMultiplier = Dvar_RegisterInt(0xBB27457F, "", 100, 50, 200, 0x10, "", false);
	r_videoMemoryMultiplier = Dvar_RegisterFloat(0x7EF0C871, "", 1.0f, 0.75f, 1.0f, 0x0, "", false);
	dvar_EBC13010 = Dvar_RegisterFloat(0xEBC13010, "", 0.0f, 0.0f, 1.0f, 0x0, "", false);
	r_cmdlistChain = Dvar_RegisterBool(0x531063B3, "", true, 0x0, "", false);
	r_grassEnable = Dvar_RegisterBool(0x5FB22163, "", true, 0x0, "", false);
	Dvar_RegisterInt(0x695C2335, "", 0, 0, 2, 0x0, "", false);  // r_takeScreenShot
	r_skyTransition = Dvar_RegisterFloat(0x57DE83E6, "", 0.0f, 0.0f, 1.0f, 0x40, "", false);
	r_skyRotation = Dvar_RegisterFloat(0x42C821AD, "", 0.0f, -360.0f, 360.0f, 0x40, "", false);
	Dvar_RegisterBool(0xB3220890, "", false, 0x40, "", false);  // r_enableCubicUpsample
	Dvar_RegisterFloat(0x6B423062, "", -0.5f, -1.0f, 1.0f, 0x40, "", false);  // r_cubicUpsampleParam
	Dvar_RegisterInt(0x18DEC138, "", 0, 0, 32, 0x40, "", false);  // r_skyBoxColorIDX
	Dvar_RegisterInt(0x2106C1D2, "", 0, 0, 2, 0x100, "", false);  // r_blinkForwardSSS
	Dvar_RegisterInt(0x1A204438, "", 0, 0, 2, 0x100, "", false);  // r_blinkTrans
	Dvar_RegisterInt(0xA8BE071C, "", 0, 0, 2, 0x100, "", false);  // r_blinkCullNone
	r_sortDrawSurfsBsp = Dvar_RegisterBool(0x69DAC11C, "", false, 0x100, "", false);
	r_sortDrawSurfsStaticModel = Dvar_RegisterBool(0x2738B26E, "", true, 0x100, "", false);
	Dvar_RegisterBool(0xA8DFDF97, "", true, 0x100, "", false);  // r_sortBackToFront
	Dvar_RegisterEnum(0x94D6B133, "", s_debugShowNames, 0, 0x100, "", false);  // r_debugShowPrimaryLights
	Dvar_RegisterEnum(0xA8CEC8EA, "", s_debugShowNames, 0, 0x100, "", false);  // r_debugShowDynamicLights
	Dvar_RegisterInt(0x46067315, "", -1, -1, 3000, 0x100, "", false);  // r_debugShowLightBoundsSelect
	Dvar_RegisterEnum(0x5E161647, "", s_debugShowNames, 0, 0x100, "", false);  // r_debugShowProbes
	r_debugShowProbeBlends = Dvar_RegisterBool(0xA5FB2F7C, "", false, 0x100, "", false);
	Dvar_RegisterInt(0x25B45D18, "", -1, -1, 256, 0x100, "", false);  // r_debugShowProbesBoundsSelect
	r_debugDisableLocalProbes = Dvar_RegisterBool(0x0B6712FD, "", false, 0x100, "", false);
	Dvar_RegisterBool(0x70D89D25, "", false, 0x100, "", false);  // r_debugShowCoronas
	Dvar_RegisterBool(0xABDA3A59, "", false, 0x100, "", false);  // r_debugMetalStorm
	r_disableGenericFilter = Dvar_RegisterBool(0xF8963311, "", false, 0x100, "", false);
	Dvar_RegisterBool(0x58C6B0CF, "", false, 0x100, "", false);  // r_drawDebugFogParams
	Dvar_RegisterInt(0xCE3883FC, "", 0, 0, 109, 0x100, "", false);  // r_rendertarget_debug_display
	Dvar_RegisterInt(0xCD6A7C70, "", -2, -2, 126, 0x100, "", false);  // r_ui3d_debug_display
	Dvar_RegisterInt(0xD5F31084, "", -1, -1, 126, 0x100, "", false);  // r_ui3d_use_debug_values
	Dvar_RegisterFloat(0x20BFA81E, "", 0.0f, 0.0f, 1024.0f, 0x100, "", false);  // r_ui3d_x
	Dvar_RegisterFloat(0x46C22287, "", 0.0f, 0.0f, 1024.0f, 0x100, "", false);  // r_ui3d_y
	Dvar_RegisterFloat(0x329F70C9, "", 1024.0f, 0.0f, 1024.0f, 0x100, "", false);  // r_ui3d_w
	Dvar_RegisterFloat(0x80E74EAE, "", 1024.0f, 0.0f, 1024.0f, 0x100, "", false);  // r_ui3d_h
	Dvar_RegisterBool(0x4B95848B, "", false, 0x100, "", false);  // r_font_cache_debug_display
	Dvar_RegisterEnum(0xB85D3C07, "", s_sizeNames, 0, 0x100, "", false);  // r_extracam_show_render_targets
	r_extracam_custom_aspectratio = Dvar_RegisterFloat(0x00D31D5F, "", -1.0f, -1.0f, 5.0f, 0x40, "", false);
	Dvar_RegisterBool(0x4D5B1CD3, "", false, 0x100, "", false);  // r_extracam_add_debug_cam
	Dvar_RegisterInt(0xEC6B7572, "", 1200, 64, 1920, 0x100, "", false);  // r_extracam_add_debug_cam_width
	Dvar_RegisterBool(0x1521B806, "", false, 0x100, "", false);  // r_extracam_remove_debug_cam
	Dvar_RegisterBool(0x42B140D7, "", false, 0x100, "", false);  // r_extracam_show_axis
	Dvar_RegisterInt(0x14E3F791, "", -1, -1, 12, 0x100, "", false);  // r_qrcode_debug_display
	Dvar_RegisterFloat(0x69E783CF, "", 400.0f, 0.0f, 2000.0f, 0x100, "", false);  // r_qrcode_debug_display_size
	Dvar_RegisterFloat(0xA0669E75, "", -1.0f, -2.0f, 2000.0f, 0x100, "", false);  // r_shader_constant_set_debug_range
	r_shader_constant_set_enable = Dvar_RegisterBool(0xA591BC4F, "", true, 0x100, "", false);
	r_fog_disable = Dvar_RegisterBool(0xC690B1E9, "", false, 0x100, "", false);
	// P0021: the late latch, on unless turned off (r_lateLatch 0); a new dvar, after all of the original's
	r_lateLatch = Dvar_RegisterBool(0x4113CAB2, "", true, 0x0, "", false);
	// P0106: on Vulkan, turned once more by the GPU as it gets to the view (0: only as the frame is recorded)
	r_lateLatchGpu = Dvar_RegisterBool(0xD64E5FAC, "", true, 0x0, "", false);
	// P0092: the renderer of the next start; read from config.ini before the game runs (enhanced/gfx_vk/renderer_choice.cpp)
	Dvar_RegisterBool(0xB2A86D9D, "", false, 0x0, "", false);  // r_vulkan
	// P0103: the low latency modes (enhanced/gfx_vk/r_latency.cpp). 1: the best the GPU has
	r_lowLatency = Dvar_RegisterInt(0xF6613118, "", 1, 0, 5, 0x0, "", false);
	// P0108: only as much sound waits for the device as has to (enhanced/sound/snd_wasapi.cpp)
	snd_lowLatency = Dvar_RegisterBool(0xFEAAA1A1, "", true, 0x0, "", false);
}

// P0033: r_vsync defaults to off. The original registers it on, so a first start (no profile yet) presents with sync
// interval 1: the frame waits for the display's refresh, which adds latency and caps the frame rate at the refresh
// rate. The enhanced build registers it off; the setting stays in the game, and a value the profile or a config file
// sets (the menu's V-Sync option, "r_vsync 1") still wins. Everything else is the original's (src/gfx_d3d/r_dvars.cpp).
// 141D91AF0  gfx_d3d/r_dvars.cpp
void R_RegisterDvars3()
{
	r_asyncCompute = Dvar_RegisterBool(0x8193C08F, "", false, 0x100, "", false);
	r_gbufferDepthSort = Dvar_RegisterBool(0xEBE44F58, "", false, 0x0, "", false);
	r_gbufferDepthSortStaticModels = Dvar_RegisterBool(0xF8193178, "", false, 0x0, "", false);
	r_ignorehwgamma = Dvar_RegisterBool(0x976DC398, "", false, 0x10, "", false);
	r_texFilterQuality = Dvar_RegisterInt(0x055FBDD8, "", 1, 0, 2, 0x10, "", false);
	Dvar_RegisterEnum(0x95A9C652, "", s_textureAnisoNames, 0, 0x100, "", false);  // r_forceTextureAniso
	Dvar_RegisterEnum(0x88C02FB1, "", s_maxTextureSizeNames, 0, 0x100, "", false);  // r_forceMaxTextureSize
	Dvar_RegisterBool(0xB5097332, "", false, 0x0, "", false);  // r_forceGbufferVertexOnly
	r_autoLodCullRadius = Dvar_RegisterFloat(0x187BB1D0, "", 1.0f, 0.0f, 10000.0f, 0x0, "", false);
	r_lodScaleRigid = Dvar_RegisterFloat(0x392ADBE6, "", 1.0f, 1.0f, 4.0f, 0x100, "", false);
	r_lodBiasRigid = Dvar_RegisterFloat(0xB0CB9CD7, "", 0.0f, -1000.0f, 0.0f, 0x100, "", false);
	Dvar_RegisterBool(0xEAAE8448, "", false, 0x100, "", false);  // r_autoLodScale
	r_modelLodBias = Dvar_RegisterFloat(0x6BBFB7E7, "", 1.0f, 0.01f, 10.0f, 0x0, "", false);
	r_modelLodLimit = Dvar_RegisterInt(0xF7A1A581, "", 0, 0, 2, 0x0, "", false);
	r_lodThresholdPixelArea = Dvar_RegisterFloat(0x017DE7F9, "", 4.0f, 1.0f, 100.0f, 0x100, "", false);
	r_zfar = Dvar_RegisterFloat(0xD58C7539, "", 0.0f, 0.0f, 3.40282347e+38f, 0x100, "", false);
	r_fog = Dvar_RegisterBool(0x8450AD98, "", true, 0x100, "", false);
	r_picmip = Dvar_RegisterInt(0x827C284A, "", 0, 0, 3, 0x0, "", false);
	dvar_F16300C0 = Dvar_RegisterInt(0xF16300C0, "", 0, 0, 15, 0x10, "", false);
	dvar_DC4A3483 = Dvar_RegisterInt(0xDC4A3483, "", 128, 4, 4096, 0x10, "", false);
	r_colorMap = Dvar_RegisterEnum(0x7BFE6BED, "", s_colorMapNames, 1, 0x100, "", false);
	r_normalMap = Dvar_RegisterFloat(0x1E3F2101, "", 0.0f, 0.0f, 1.0f, 0x100, "", false);
	Dvar_RegisterEnum(0x208C1C1B, "", s_specularGlossMapNames, 0, 0x100, "", false);  // r_specularGlossMap
	r_alphaMap = Dvar_RegisterEnum(0x83EC83B6, "", s_alphaMapNames, 0, 0x100, "", false);
	r_specularMap = Dvar_RegisterEnum(0xA0455E8F, "", s_specularMapNames, 1, 0x100, "", false);
	r_glossMap = Dvar_RegisterEnum(0xF9116CD4, "", s_glossMapNames, 1, 0x100, "", false);
	r_occlusionMap = Dvar_RegisterEnum(0x83C7F1B7, "", s_occlusionMapNames, 1, 0x100, "", false);
	r_clothPrimaryTint = Dvar_RegisterLinearColorRGB(0xFE63E841, "", 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0x100, "", false);
	r_clothSecondaryTint = Dvar_RegisterLinearColorRGB(0x867A54ED, "", 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0x100, "", false);
	r_showTris = Dvar_RegisterInt(0xAD2764A1, "", 0, 0, 2, 0x100, "", false);
	r_showTriCounts = Dvar_RegisterBool(0xF6FA2502, "", false, 0x100, "", false);
	r_showSurfCounts = Dvar_RegisterBool(0x09C06B6F, "", false, 0x100, "", false);
	r_showVertCounts = Dvar_RegisterBool(0x8C9A47A6, "", false, 0x100, "", false);
	Dvar_RegisterEnum(0xD64B174A, "", s_showPenetrationNames, 0, 0x100, "", false);  // r_showPenetration
	Dvar_RegisterInt(0x55C3B9C2, "", 0, 0, 3, 0x100, "", false);  // debug_reflection
	Dvar_RegisterInt(0xBF06EE8C, "", 0, 0, 1, 0x100, "", false);  // debug_reflection_matte
	Dvar_RegisterInt(0x04392AD0, "", 0, 0, 2, 0x100, "", false);  // debug_color_pallete
	Dvar_RegisterColorXYZ(0x99F81AEC, "", 3.86f, 3.98f, 4.55f, 0.0f, 100.0f, 0x0, "", false);  // r_materialXYZ
	Dvar_RegisterColorLAB(0x98270FF0, "", 100.0f, 0.0f, 0.0f, -100.0f, 100.0f, 0x0, "", false);  // r_materialLab
	r_norefresh = Dvar_RegisterBool(0xC641BDDE, "", false, 0x100, "", false);
	Dvar_RegisterFloat(0xFA636B74, "", 1.0f, 0.0f, 1.0f, 0x100, "", false);  // r_scaleViewport
	Dvar_RegisterInt(0xD717A2F5, "", 2, 2, 4, 0x0, "", false);  // name unknown
	r_smp_worker_threads = Dvar_RegisterInt(0x0C054237, "", 2, 2, 4, 0x0, "", false);
	// P0033: off by default (the original's default is on); a value from the profile or a config file still wins
	r_vsync = Dvar_RegisterBool(0x168D7283, "", false, 0x0, "", false);
	r_clearColor = Dvar_RegisterColor(0xE137C6D8, "", 0.0f, 0.0f, 0.0f, 0.0f, 0x0, "", false);
	r_clearColor2 = Dvar_RegisterColor(0xCF49EE8A, "", 0.0f, 0.0f, 0.0f, 0.0f, 0x0, "", false);
	r_viewportBackingColor = Dvar_RegisterColor(0x2669FDF2, "", 0.0f, 0.0f, 0.0f, 1.0f, 0x0, "", false);
	r_dobjLimit = Dvar_RegisterInt(0x052DAF18, "", 1024, 0, 1024, 0x100, "", false);
	Dvar_RegisterInt(0x6966BAEC, "", 1536, 0, 2048, 0x100, "", false);  // r_modelLimit
	r_brushLimit = Dvar_RegisterInt(0x3D264FC1, "", 512, 0, 1024, 0x100, "", false);
	Dvar_RegisterBool(0x485F884B, "", true, 0x100, "", false);  // r_spotLightShadows
	Dvar_RegisterBool(0x13988919, "", true, 0x100, "", false);  // r_spotLightSModelShadows
	Dvar_RegisterBool(0xA1BCA3D4, "", true, 0x100, "", false);  // r_spotLightEntityShadows
	r_lockPvs = Dvar_RegisterBool(0x6A059212, "", false, 0x100, "", false);
	r_lockPvsInCode = Dvar_RegisterBool(0xBAE3C620, "", false, 0x100, "", false);
	Dvar_RegisterBool(0xAAD07092, "", false, 0x100, "", false);  // r_skipPvs
	r_enableOccluders = Dvar_RegisterBool(0x37D1066F, "", true, 0x100, "", false);
	r_lockFrameRateTo30Hz = Dvar_RegisterInt(0x53F1A9CA, "", -1, -1, 1, 0x0, "", false);
	r_lockFrameRateTo30Hz_enable = Dvar_RegisterBool(0xAE65DAE4, "", false, 0x0, "", false);
	Dvar_RegisterBool(0xAAA26FCF, "", true, 0x0, "", false);  // r_lockFrameRateTo30Hz_dynResOff
	r_useStrict30HzConditions = Dvar_RegisterBool(0xBDCA1F53, "", true, 0x0, "", false);
	r_showCollision = Dvar_RegisterEnum(0xE1C72C11, "", s_showCollisionNames, 0, 0x100, "", false);
	r_showCollisionGroups = Dvar_RegisterEnum(0x9262C8D9, "", s_showCollisionGroupNames, 0, 0x100, "", false);
	r_showCollisionPolyType = Dvar_RegisterEnum(0x6C233F1B, "", s_showCollisionPolyTypeNames, 0, 0x100, "", false);
	r_showCollisionDepthTest = Dvar_RegisterBool(0x7CBDF710, "", true, 0x100, "", false);
	r_showCollisionDist = Dvar_RegisterFloat(0xC90E6511, "", 500.0f, 1.0f, 3.40282347e+38f, 0x100, "", false);
	r_forceLod = Dvar_RegisterEnum(0x23FF26BA, "", s_forceLodNames, 8, 0x100, "", false);
	Dvar_RegisterBool(0xBF5F4BA7, "", false, 0x140, "", false);  // sm_sunAlwaysCastsShadow
	Dvar_RegisterFloat(0xAA439EF9, "", 1.0f, 0.0f, 1.0f, 0x40, "", false);  // r_flameScaler
	r_zombieNameAllowFriendsList = Dvar_RegisterBool(0xC0DA8E91, "", true, 0x40, "", false);
	r_zombieNameAllowDevList = Dvar_RegisterBool(0x953186EB, "", true, 0x40, "", false);
	Dvar_RegisterFloat(0x27C43CDB, "", 1.0f, 0.0f, 5.0f, 0x140, "", false);  // sm_spotShadowLargeRadiusScale
	Dvar_RegisterBool(0x78D1F77B, "", false, 0x100, "", false);  // sm_strictCull
	Dvar_RegisterBool(0xDF4F8818, "", true, 0x100, "", false);  // sm_fastSunShadow
}
