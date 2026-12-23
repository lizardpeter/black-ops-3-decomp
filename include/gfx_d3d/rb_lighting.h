// gfx_d3d/rb_lighting.h (reconstructed): lighting a scene. Names from the PS4 builds.
#pragma once

struct ComputeShaderSetEntry;

void RB_SetDeferredLightingConstants(char *state, const char *viewInfo);  // 141D5B6F0
void RB_GpuCullLights(char *state, const char *viewInfo);                 // 141D5DE20

extern const ComputeShaderSetEntry *unk_1486F0AC8;  // compute shaders: which lights, reflection probes and decals reach which
extern const ComputeShaderSetEntry *unk_1486F0AD0;  // part of the screen
extern const ComputeShaderSetEntry *unk_1486F0AD8;
