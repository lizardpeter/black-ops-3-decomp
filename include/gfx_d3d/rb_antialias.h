// gfx_d3d/rb_antialias.h (reconstructed): the anti-aliasing passes. File name descriptive: the PS4 builds have them in rb_postfx.cpp.
#pragma once

struct ComputeShaderSetEntry;
struct dvar_t;
struct GfxBuffer;

void R_InitFXAABuffers(unsigned int width, unsigned int height);
void R_InitSMAABuffers(unsigned int width, unsigned int height);
void sub_141D63660();  // release the SMAA buffers
void RB_FxFXAA(char *state, const char *viewInfo);      // 141D64900
bool sub_141D636C0(char *state, const char *viewInfo);  // SMAA's first two passes
void sub_141D63D80(char *state, char *viewInfo);        // and what follows them

extern GfxBuffer g_fxaaWorkQueueHBuffer;                 // 14A29BA38: which pixels to do across, and which down
extern GfxBuffer g_fxaaWorkQueueVBuffer;                 // 14A322818
extern GfxBuffer g_fxaaIndirectBuffer;                   // 14A322840: how many groups that takes: two sets of arguments
extern GfxBuffer g_smaaMorphologicalWorkQueueHBuffer;    // 14A322628
extern GfxBuffer g_smaaMorphologicalWorkQueueVBuffer;    // 14A3227F0
extern GfxBuffer g_smaaFilmicWorkQueueBuffer;            // 14A3227A0
extern GfxBuffer g_smaaIndirectBuffer;                   // 14A3227C8

extern const dvar_t *r_fxaaContrastThreshold;            // 1486BEEC8
extern const dvar_t *r_fxaaSubpixelRemoval;              // 1486BEEE0
extern const dvar_t *r_fxaaDebug;                        // 1486BEEB0
extern const dvar_t *r_smaaQuincunx;                     // 1486BEED0

// Compute shaders, by the names they are loaded with
extern const ComputeShaderSetEntry *unk_1486EFEF8;       // fxaa_hemi_aa_pass1_compute
extern const ComputeShaderSetEntry *unk_1486EFF00;       // fxaa_hemi_aa_resolve_work_queue_compute
extern const ComputeShaderSetEntry *unk_1486EFF08;       // fxaa_hemi_aa_pass2h_compute
extern const ComputeShaderSetEntry *unk_1486EFF10;       // fxaa_hemi_aa_pass2v_compute
extern const ComputeShaderSetEntry *unk_1486EFF18;       // fxaa_hemi_aa_pass2h_debug_compute
extern const ComputeShaderSetEntry *unk_1486EFF20;       // fxaa_hemi_aa_pass2v_debug_compute
extern const ComputeShaderSetEntry *unk_1486EFD38;       // smaa_pass1_compute_hq
extern const ComputeShaderSetEntry *unk_1486EFD40;       // smaa_pass2v_compute
extern const ComputeShaderSetEntry *unk_1486EFD48;       // smaa_pass2h_compute
extern const ComputeShaderSetEntry *unk_1486EFD50;       // smaa_pass4_compute
extern const ComputeShaderSetEntry *unk_1486EFD58;       // smaa_resolve_morphological_work_queue_compute
extern const ComputeShaderSetEntry *unk_1486EFD60;       // smaa_resolve_filmic_work_queue_compute
extern const char *unk_1486EFD10;                        // materials: $smaa_pass3
extern const char *unk_1486EFD18;                        // $smaa_pass4
extern const char *unk_1486EFD28;                        // smaa_pass3_work_queue_hq
extern const char *unk_1486EFB20;                        // the image $smaa_tex

extern unsigned int unk_148B56C00[][0x1800];              // which streamed images were used: a set of bits per frame in flight
extern int unk_148C0EF84;                                // which of them is being written
void sub_141DF2D80(const char *image, int parts, unsigned int *used);  // notes that an image is, up to a part (PS4: in R_StreamTouchImage)
int sub_141D634D0();                                     // R_GetAATechnique
void RB_FxLinearPingPong(char *viewInfo, unsigned short renderTarget);  // 141D5E930: what the next pass reads and draws to change places
