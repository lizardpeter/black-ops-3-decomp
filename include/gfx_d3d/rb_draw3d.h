// gfx_d3d/rb_draw3d.h (reconstructed): drawing a scene. Names from the PS4 builds unless marked.
#pragma once

void RB_StandardDrawCommands(char *state, char *data, char *viewInfo);                                    // 141D4E220
void RB_RenderVolumetricLights(char *state, const char *data, const char *viewInfo, unsigned char mode);  // 141D4BB60
void RB_RenderDownsampledDepthForVolumetricsAfterOIT(char *state, char *data, const char *viewInfo);      // 141D4C090
void RB_PrepareVolumetricLightingData(char *state, char *data, const char *viewInfo);                     // 141D4C3F0
void RB_ApplyVolumetricLights(char *state, char *data, const char *viewInfo);                             // 141D4CED0

typedef void GfxDrawListFunction(const char *viewInfo, const char *drawList, char *state, int list);
// Draws one of a view's lists: runs what a worker recorded, or calls the function. Returns how many draws there are.
int RB_DrawCommandBuffer(char *state, char *data, const char *viewInfo, unsigned char recorded, void *unused0, GfxDrawListFunction *draw,
	void *unused1, int list);
void R_DrawLit(const char *viewInfo, const char *drawList, char *state, int list);
void R_DrawEmissiveFX(const char *viewInfo, const char *drawList, char *state, int list);
void R_DrawViewModelTrans(const char *viewInfo, const char *drawList, char *state, int list);

// Steps of a scene
void sub_141D4D750(char *state, char *data, const char *viewInfo);
bool R_GetClearColor(float *color);              // what to clear the view with, if it is to be
void R_SetGameTime(char *state, unsigned char temporalSuperSampling, float time);
void R_SetSubpixelOffset(char *state, unsigned char temporalSuperSampling);
void RB_DrawDepthPrepassCommandBuffer(char *state, const char *viewInfo, int when);
void RB_DeferredLighting(char *state, char *data, const char *viewInfo);
void RB_SSSBlur(char *state, char *data, const char *viewInfo);
void FxComputeRender_DispatchLmapGen(char *state, const char *viewInfo);
void sub_141D4DCA0(char *state, char *data, const char *viewInfo);
void sub_141D4D3C0(char *state, char *data, const char *viewInfo);
void RB_PostFxFromTable(char *state, const char *viewInfo, int when);
void sub_141D4B0A0(char *state, char *data);
void RB_EndSceneRendering(char *state, void *input, const char *viewInfo);
void RB_PostFxChain(char *state, const char *viewInfo);
void sub_141D4DAB0(char *state, const char *viewInfo, unsigned short renderTarget);
unsigned short sub_141D6DD20(char *state, const char *viewInfo);
void *const *sub_141D6DDB0(char *state, const char *viewInfo);
void RB_FullScreenFilter(char *state, const char *material);                                    // a triangle over everything, drawn at once
// Draws code texture 8, of a size, into an image: its middle, if the image is smaller
void R_Resolve(char *state, unsigned int width, unsigned int height, const void *image, unsigned char crop, unsigned char convert);
void RB_VolumetricLightSetConstants(char *state, const void *unused, const char *viewInfo, unsigned short from, unsigned short to);
void sub_141D50930(char *state, const char *material, unsigned short renderTarget, float s0, float t0, float s1, float t1);
