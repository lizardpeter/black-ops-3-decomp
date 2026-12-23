// gfx_d3d/r_dvars.h (reconstructed: only what reconstructed code uses so far)
#pragma once

struct dvar_t;

extern const dvar_t *dvar_EBC13010;
extern const dvar_t *r_bloomUseLutALT;
extern const dvar_t *vc_LUT;             // which of the world's colour tables to use, from 1; negative: with nothing else
extern const dvar_t *r_backBufferCount;  // registered by 141D91120
extern const dvar_t *r_cmdlistChain;
extern const dvar_t *r_convergence;      // registered by 141D91120 (3D Vision)
extern const dvar_t *r_fullscreen;       // registered by 141D91120: 0 windowed, 1 fullscreen, 2 borderless
extern const dvar_t *r_maxFrameLatency;  // registered by 141D91120: frames DXGI may queue (0: DXGI's default)
extern const dvar_t *r_currentMonitor;
extern const dvar_t *r_debugDisableLocalProbes;
extern const dvar_t *r_debugShowProbeBlends;
extern const dvar_t *r_disableGenericFilter;
extern const dvar_t *r_exposureEyeWeight;
extern const dvar_t *r_exposureTweak;
extern const dvar_t *r_exposureValue;
extern const dvar_t *r_extracam_custom_aspectratio;
extern const dvar_t *r_fog_disable;
extern const dvar_t *r_grassEnable;
extern const dvar_t *r_mode;
extern const dvar_t *r_monitor;
extern const dvar_t *r_monitorCount;
extern const dvar_t *r_num_viewports;
extern const dvar_t *r_refreshRate;
extern const dvar_t *r_sceneResolutionMultiplier;
extern const dvar_t *r_shader_constant_set_enable;
extern const dvar_t *r_skyRotation;
extern const dvar_t *r_skyTransition;
extern const dvar_t *r_sortDrawSurfsBsp;
extern const dvar_t *r_sortDrawSurfsStaticModel;
extern const dvar_t *r_videoMemoryMultiplier;
extern const dvar_t *r_vsync;            // registered by 141D91AF0: sync interval 1 when set

// registered by 141D91AF0
extern const dvar_t *dvar_DC4A3483;
extern const dvar_t *dvar_F16300C0;
extern const dvar_t *r_alphaMap;
extern const dvar_t *r_asyncCompute;
extern const dvar_t *r_autoLodCullRadius;
extern const dvar_t *r_brushLimit;
extern const dvar_t *r_clearColor;
extern const dvar_t *r_clearColor2;
extern const dvar_t *r_clothPrimaryTint;
extern const dvar_t *r_clothSecondaryTint;
extern const dvar_t *r_colorMap;
extern const dvar_t *r_dobjLimit;
extern const dvar_t *r_enableOccluders;
extern const dvar_t *r_fog;
extern const dvar_t *r_forceLod;
extern const dvar_t *r_gbufferDepthSort;
extern const dvar_t *r_gbufferDepthSortStaticModels;
extern const dvar_t *r_glossMap;
extern const dvar_t *r_ignorehwgamma;
extern const dvar_t *r_lockFrameRateTo30Hz;
extern const dvar_t *r_lockFrameRateTo30Hz_enable;
extern const dvar_t *r_lockPvs;
extern const dvar_t *r_lockPvsInCode;
extern const dvar_t *r_lodBiasRigid;
extern const dvar_t *r_lodScaleRigid;
extern const dvar_t *r_lodThresholdPixelArea;
extern const dvar_t *r_modelLodBias;
extern const dvar_t *r_modelLodLimit;
extern const dvar_t *r_norefresh;
extern const dvar_t *r_normalMap;
extern const dvar_t *r_occlusionMap;
extern const dvar_t *r_picmip;
extern const dvar_t *r_showCollision;
extern const dvar_t *r_showCollisionDepthTest;
extern const dvar_t *r_showCollisionDist;
extern const dvar_t *r_showCollisionGroups;
extern const dvar_t *r_showCollisionPolyType;
extern const dvar_t *r_showSurfCounts;
extern const dvar_t *r_showTriCounts;
extern const dvar_t *r_showTris;
extern const dvar_t *r_showVertCounts;
extern const dvar_t *r_smp_worker_threads;
extern const dvar_t *r_specularMap;
extern const dvar_t *r_texFilterQuality;
extern const dvar_t *r_useStrict30HzConditions;
extern const dvar_t *r_viewportBackingColor;
extern const dvar_t *r_zfar;
extern const dvar_t *r_zombieNameAllowDevList;
extern const dvar_t *r_zombieNameAllowFriendsList;

void R_RegisterDvars7();
void R_RegisterDvars3();
