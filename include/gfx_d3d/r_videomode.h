// gfx_d3d/r_videomode.h (reconstructed): changing the video mode, and the renderer's end. File name descriptive.
#pragma once

struct dvar_t;

// Messages the renderer sends its window, so that its thread makes these calls
enum
{
	WM_T7_CREATE_SWAP_CHAIN = 0x8042,  // wParam: the factory, lParam: DXGI_SWAP_CHAIN_DESC
	WM_T7_PRESENT = 0x8043,            // wParam: the sync interval
	WM_T7_SET_FULLSCREEN = 0x8044,     // wParam: whether, lParam: on which IDXGIOutput, or 0
};

void sub_141DAC790();
void sub_141DAD310();
void sub_141DA8620();

enum { SAMPLER_STATE_COUNT = 0x4000 };

extern const dvar_t *unk_1486BF0E0;    // bool: go back into fullscreen by itself after Alt+Tab
extern const dvar_t *unk_1486BF1D0;    // int: the last r_fullscreen that wasn't 0
extern void *unk_143B131F0[];          // the videos that are open
extern int unk_143B13244;              // how many
extern void *unk_1486C3958;            // an index buffer
extern bool unk_14FEB3B6F;
void sub_141DAD010(bool *renderThreadRuns);  // waits for the render thread, the first time
void sub_141364230(void *video);             // closes one
void sub_1414E0180();
void sub_141D86C50();
void sub_141DC86D0();
void sub_14156BF50(bool all);                // releases the particles' buffers
void sub_141DB3C80();
void sub_141DB2310();
extern "C" int MFShutdown();
extern "C" int NvAPI_Stereo_DestroyHandle(void *stereoHandle);  // 140034580

// What 141DA8620 releases besides the globals of r_startup.h
extern void *unk_15467D0A8;            // memory whose buffer is released next to it
extern void *unk_15467D0A0;
extern void *unk_1546790C0;
extern void *unk_1546790B0;
extern void *unk_14FEB3A20;
extern void *unk_14FEB3B40;
extern void *unk_14FEB3A18;
extern void *unk_14FEB3A28;
extern void *unk_14FEB3B38;
extern void *unk_14FEB3A10;
enum
{
	VIEW_GROUP_STRIDE = 0xF08,         // each: two sets of 16 rows of views, a row's second five right behind its first
	VIEW_GROUP_SETS = 2,
	VIEW_GROUP_SET_SIZE = 0x780,
	VIEW_GROUP_ROWS = 16,
	VIEW_GROUP_ROW_SIZE = 0x78,
	VIEW_GROUP_VIEWS = 5,
};
extern char unk_14FD313D0[];
extern unsigned int unk_1486C3938;     // how many groups
struct GfxBuffer;
extern GfxBuffer unk_14A5086B8;
extern GfxBuffer unk_14A860618;
extern GfxBuffer unk_14A8604D8;
extern GfxBuffer unk_14A860578;
extern GfxBuffer g_fxaaWorkQueueHBuffer;
extern GfxBuffer g_fxaaWorkQueueVBuffer;
extern GfxBuffer g_fxaaIndirectBuffer;
extern GfxBuffer g_smaaFilmicWorkQueueBuffer;
extern GfxBuffer g_smaaMorphologicalWorkQueueHBuffer;
extern GfxBuffer g_smaaMorphologicalWorkQueueVBuffer;
extern GfxBuffer g_smaaIndirectBuffer;
void sub_141DCA6D0();
int sub_142923280(void *library);      // FT_Done_FreeType
