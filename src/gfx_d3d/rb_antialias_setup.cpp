// Anti-aliasing settings and work buffers. The PS4 builds have these in gfx_d3d/rb_postfx.cpp.
// The PC version drops temporal techniques in split screen and when alternating between GPUs.

#include "gfx_d3d/rb_antialias_bodies.h"
#include "gfx_d3d/r_videomode.h"
#include "client/client.h"

extern const dvar_t *unk_1486BF4D0;
extern const dvar_t *unk_1486BEEC0;

// 141D634D0  R_GetAATechnique
int sub_141D634D0()
{
	const int technique = Dvar_GetInt(unk_1486BF4D0);
	const bool split = splitscreen_playerCount && Dvar_GetInt(splitscreen_playerCount) > 1;
	const bool alternate = !Dvar_GetBool(unk_1486BEEC0) && dx_gpuCount > 1;
	if ((split || alternate) && technique >= antialias::AA_SMAA_T2X && technique <= antialias::AA_FILMIC_T2X)
		return 2;
	return technique;
}

// 141D63660
void sub_141D63660()
{
	R_ReleaseGfxBuffer(&g_smaaFilmicWorkQueueBuffer);
	R_ReleaseGfxBuffer(&g_smaaMorphologicalWorkQueueHBuffer);
	R_ReleaseGfxBuffer(&g_smaaMorphologicalWorkQueueVBuffer);
	unk_14FEB3A28 = nullptr;
	unk_14FEB3B38 = nullptr;
	R_ReleaseGfxBuffer(&g_smaaIndirectBuffer);
	unk_14FEB3A10 = nullptr;
}

// 141D63560
void R_InitSMAABuffers(unsigned int width, unsigned int height)
{
	sub_141D63660();
	const int technique = sub_141D634D0();
	if (technique < 2 || technique > antialias::AA_FILMIC_T2X)
		return;

	const int count = width * height / 4;
	const unsigned int queue = GFX_BUFFER_READ_WRITE | GFX_BUFFER_COUNTER;
	unk_14FEB3A28 = nullptr;
	unk_14FEB3B38 = nullptr;
	R_CreateGfxBuffer(&g_smaaMorphologicalWorkQueueHBuffer, queue, nullptr, 12, count, true, true);
	R_CreateGfxBuffer(&g_smaaMorphologicalWorkQueueVBuffer, queue, unk_14FEB3B38, 12, count, true, true);
	R_CreateGfxBuffer(&g_smaaFilmicWorkQueueBuffer, queue, unk_14FEB3A28, 8, count, true, true);
	unk_14FEB3A10 = nullptr;
	R_CreateGfxBuffer(&g_smaaIndirectBuffer, GFX_BUFFER_READ_WRITE | GFX_BUFFER_INDIRECT, nullptr, 4, 6, true, true);
}

// 141D647E0
void R_InitFXAABuffers(unsigned int width, unsigned int height)
{
	R_ReleaseGfxBuffer(&g_fxaaWorkQueueHBuffer);
	unk_14FEB3A20 = nullptr;
	R_ReleaseGfxBuffer(&g_fxaaWorkQueueVBuffer);
	unk_14FEB3B40 = nullptr;
	R_ReleaseGfxBuffer(&g_fxaaIndirectBuffer);
	unk_14FEB3A18 = nullptr;
	if (sub_141D634D0() != 1 || width > antialias::FXAA_MOST || height > antialias::FXAA_MOST)
		return;

	const int count = width * height / 4;
	const unsigned int queue = GFX_BUFFER_READ_WRITE | GFX_BUFFER_COUNTER;
	unk_14FEB3A20 = nullptr;
	R_CreateGfxBuffer(&g_fxaaWorkQueueHBuffer, queue, nullptr, 16, count, true, true);
	unk_14FEB3B40 = nullptr;
	R_CreateGfxBuffer(&g_fxaaWorkQueueVBuffer, queue, nullptr, 16, count, true, true);
	unk_14FEB3A18 = nullptr;
	R_CreateGfxBuffer(&g_fxaaIndirectBuffer, GFX_BUFFER_READ_WRITE | GFX_BUFFER_INDIRECT, nullptr, 4, 6, true, true);
}

// 141D5E930
// A nonzero destination overrides the normal pair once. On the following swap the game picks up the
// original pair again, with whichever of its targets was not the source becoming the new source.
void RB_FxLinearPingPong(char *viewInfo, unsigned short renderTarget)
{
	unsigned short &source = *(unsigned short *)(viewInfo + antialias::VI_LINEAR_SRC);
	unsigned short &dest = *(unsigned short *)(viewInfo + antialias::VI_LINEAR_DST);
	char &overridden = viewInfo[0xB0E56];
	if (renderTarget)
	{
		dest = renderTarget;
		overridden = 1;
	}
	else if (overridden)
	{
		const unsigned short first = antialias::Target(viewInfo, 0xB0E48);
		const unsigned short second = antialias::Target(viewInfo, 0xB0E4A);
		const bool useFirst = source == second;
		source = useFirst ? first : second;
		dest = useFirst ? second : first;
		overridden = 0;
	}
	else
	{
		const unsigned short oldSource = source;
		source = dest;
		dest = oldSource;
	}
}
