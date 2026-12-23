// gfx_d3d/rb_lighting.h (reconstructed): lighting a scene. Names from the PS4 builds.
#pragma once

#include "gfx_d3d/r_dvars.h"

struct ComputeShaderSetEntry;

void RB_SetDeferredLightingConstants(char *state, const char *viewInfo);  // 141D5B6F0
void RB_GpuCullLights(char *state, const char *viewInfo);                 // 141D5DE20
void RB_SetTexturesForDeferred(char *state, const char *viewInfo, unsigned short gbufferRenderTarget);           // 141D5BA00
void sub_141D5BF40(char *state, const char *data, const char *viewInfo, unsigned short gbufferRenderTarget);
void RB_DeferredLighting(char *state, char *data, const char *viewInfo);  // 141D5CA10

// Steps of RB_DeferredLighting
void jqFlush(unsigned long long *batchGroup, unsigned long long most = 0);  // 14009EF90 does jobs until these are done
void RB_SpotShadowMaps_Static(char *state, char *data, const char *viewInfo);
void sub_141D5C6B0(char *state, char *data, const char *viewInfo);        // the motion vectors, when the view wants them
void RB_SSAO(char *state, char *data, const char *viewInfo);
void sub_141D4A810(char *state, int mode);                                // which part of the depth range is drawn into

extern const ComputeShaderSetEntry *unk_1486F0AC8;  // compute shaders: which lights, reflection probes and decals reach which
extern const ComputeShaderSetEntry *unk_1486F0AD0;  // part of the screen
extern const ComputeShaderSetEntry *unk_1486F0AD8;

extern const dvar_t *unk_1486BF5A0;                 // an int: how to work out ambient occlusion
extern const dvar_t *unk_1486BF848;
extern void *unk_15465FD88;                         // a read-write view: cleared for each scene
// Compute shaders; the PS4 build's names of them, in rgp, after each
extern const ComputeShaderSetEntry *unk_1486F0448;  // deferredLighting
extern const ComputeShaderSetEntry *unk_1486F0458;  // the same, when unk_1486BF850 or the view's motion vectors ask for more
extern const ComputeShaderSetEntry *unk_1486F0460;
extern const ComputeShaderSetEntry *unk_1486F0C50;  // showProbeBlends
extern const ComputeShaderSetEntry *unk_1486F0468;  // deferredPermuteClear
extern const ComputeShaderSetEntry *unk_1486F0478;  // deferredPermuteClassify
extern const ComputeShaderSetEntry *unk_1486F0488;  // deferredPermuteClassifyNoSun
extern const ComputeShaderSetEntry *unk_1486F0490;  // deferredPermuteDraw
extern const ComputeShaderSetEntry *unk_1486F04A8;  // deferredPermuteUberResolve
extern const ComputeShaderSetEntry *unk_1486F04B0;  // deferredPermuteUberResolveHemi
extern const ComputeShaderSetEntry *unk_1486F04C8[3][64];  // one per kind of tile, three times: as the first three above
