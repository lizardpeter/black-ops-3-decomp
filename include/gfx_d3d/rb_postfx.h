// gfx_d3d/rb_postfx.h (reconstructed): post effects. File name from the PS4 builds' source file.
#pragma once

struct ComputeShaderSetEntry;

void RB_SetForwardLightingConstants(char *state, const char *viewInfo);  // 141D5E360
void sub_141D62430(char *state, const char *viewInfo);

extern const ComputeShaderSetEntry *unk_1486F0AF8;  // the compute shader of sub_141D62430
