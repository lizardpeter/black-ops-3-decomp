// gfx_d3d/rb_postfx.h (reconstructed): post effects. File name from the PS4 builds' source file.
#pragma once

struct ComputeShaderSetEntry;

void RB_SetForwardLightingConstants(char *state, const char *viewInfo);  // 141D5E360
void sub_141D62430(char *state, const char *viewInfo);
void RB_CreateVisionLutCS(char *state, const char *viewInfo);            // 141D5E9B0
void colorTempMatrix(float *matrix, float temperature);                  // 14238AFA0, 4x4

extern const ComputeShaderSetEntry *unk_1486F0AF8;  // the compute shader of sub_141D62430
extern const ComputeShaderSetEntry *unk_1486F0AE8;  // rgp.createLutCS and createLutCSAlt in the PS4 build
extern const ComputeShaderSetEntry *unk_1486F0AF0;
extern char *unk_1486EFDA0;                         // rgp.world in the PS4 build
extern const char *unk_1486F0260;                   // a material: rgp.createLut2dv in the PS4 build
