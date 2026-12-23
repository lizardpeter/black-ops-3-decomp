// gfx_d3d/r_oit.h (reconstructed): order-independent transparency. File and function names from the PS4 builds.
#pragma once

struct ComputeShaderSetEntry;
struct dvar_t;

void R_OIT_Apply(char *state, const char *viewInfo);   // 141DC80B0

// The compute shader that puts it on the picture, by the names they are loaded with: oit_apply_ship and oit_apply_shadow, and the
// same as they are when unk_1486BF190 isn't 0, which nothing found so far names
extern const ComputeShaderSetEntry *unk_1486F0428;
extern const ComputeShaderSetEntry *unk_1486F0430;
extern const ComputeShaderSetEntry *unk_1486F0438;
extern const ComputeShaderSetEntry *unk_1486F0440;
extern const dvar_t *unk_1486BF190;
extern const dvar_t *r_fx_backlighting_amount;         // 1486BF7A0
