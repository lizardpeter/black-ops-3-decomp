// The late latch's last step in the engine's own state (enhanced/gfx_vk/layer_latch.cpp): which copies of the scene's
// constants the GPU turns. That it turns them rightly is test_latch.cpp's.
#include "../../enhanced/gfx_d3d/r_late_latch.h"
#include "vk_latch.h"

static LateLatchGpuView s_latchView;
const LateLatchGpuView *RB_LateLatchGpuView()  // enhanced/gfx_d3d/r_late_latch.cpp's, which isn't part of this program
{
	return &s_latchView;
}

static int LatchTest()
{
	GfxContext *context = GfxContext_Create();
	alignas(16) static char state[STATE_SIZE];
	alignas(16) static float scene[3024 / 4], other[2016 / 4];
	alignas(16) static float viewInfo[0x290 / 4], anotherViewInfo[0x290 / 4];
	*(void **)(state + STATE_DEVICE) = context;
	STATE_FIELD(state, STATE_CONSTANT_DATA + 8) = scene;
	STATE_FIELD(state, STATE_CONSTANT_DATA + 3 * 8) = other;
	STATE_FIELD(state, STATE_CONSTANT_DATA + 8 * 8) = other;
	const char *&drawn = *(const char **)(state + SOURCE_VIEW_INFO);
	int &gun = *(int *)(state + SOURCE_VIEW_MODEL_MODE);
	// looking along +x, up is +z: right, up, ahead
	const float view[16] = {0, 0, 1, 0, -1, 0, 0, 0, 0, 1, 0, 0, 30, -20, 5, 1};
	const float shadow[16] = {0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
	memcpy(viewInfo, view, sizeof(view));
	memcpy(anotherViewInfo, view, sizeof(view));
	const auto Matrix = [&](u32 at, const float *m) { memcpy(scene + at, m, 64); };
	float projected[16], inverse[16] = {};
	for (u32 row = 0; row < 4; row++)
	{
		projected[row * 4] = view[row * 4] * 0.75f;
		projected[row * 4 + 1] = view[row * 4 + 1] * 1.25f;
		projected[row * 4 + 2] = row == 3;
		projected[row * 4 + 3] = view[row * 4 + 2];
		for (u32 column = 0; column < 3 && row < 3; column++)
			inverse[column * 4 + row] = view[row * 4 + column];
	}
	inverse[15] = 1.0f;
	float block[60] = {};
	memcpy(block, projected, 64);
	memcpy(block + 16, projected, 64);
	memcpy(block + 32, inverse, 64);
	GfxBufferObject *motion = GfxBufferObject_Create(sizeof(block), true, block);
	void *const motionBuffer[1] = {motion};

	GfxVkLatchParms parms = {};
	parms.perCount[0] = -0.001f;
	parms.least[0] = -0.1f;
	parms.most[0] = 0.1f;
	GfxVkLatchParms_SetAxes(&parms, view, 0.0f, 1.0f);
	gfxVkLatch_mouseNow = +[](int *x, int *y) { *x = -50, *y = 0; };  // to the left by 0.05

	const auto Flush = [&](bool dirty) {
		state[STATE_CONSTANT_DIRTY + 1] = dirty;
		gfxvk::R_FlushConstantBuffers(state);
		CHECK(!state[STATE_CONSTANT_DIRTY + 1], "still to be written");
		return (const float *)context->shared[1].at.data;
	};
	enum { COPIES = 8 };
	const float *copies[COPIES];
	for (u32 frame = 0; frame < 3; frame++)
	{
		context->BeginFrame();
		s_latchView = {(const char *)viewInfo, {motionBuffer, nullptr}};
		drawn = (const char *)viewInfo;
		gun = 0;
		Matrix(16, view), Matrix(32, projected), Matrix(64, inverse);
		CHECK(Flush(true) && !GfxVkLatch_Turned(), "frame %u: turned without being asked to", frame);
		copies[0] = (const float *)context->shared[1].at.data;
		if (frame != 1)
			GfxVkLatch_Arm(&parms);
		Matrix(32, shadow), Matrix(16, shadow), Matrix(64, shadow);  // shadow maps first: nothing of the view's
		Flush(true);
		CHECK(!GfxVkLatch_Turned(), "frame %u: turned for a shadow map", frame);
		Matrix(16, view), Matrix(32, projected), Matrix(64, inverse);
		copies[1] = Flush(true);
		CHECK(GfxVkLatch_Turned() == (frame != 1), "frame %u: turned: %d", frame, GfxVkLatch_Turned());
		CHECK(Flush(false) == copies[1], "frame %u: written again though nothing changed", frame);
		gun = 1;                       // the same constants, for the gun
		copies[2] = Flush(false);
		gun = 0;                       // and for the world again
		copies[3] = Flush(false);
		context->Submit();
		drawn = (const char *)anotherViewInfo;  // another camera that happens to look the same way
		copies[4] = Flush(false);
		drawn = (const char *)viewInfo;
		Matrix(16, shadow);            // left over from something else
		copies[5] = Flush(true);
		Matrix(16, view), Matrix(32, shadow);
		copies[6] = Flush(true);
		gun = 0x40000000;
		copies[7] = Flush(false);
		CHECK(context->EndFrame(), "frame %u: %s", frame, gfxVk.error);
		GfxVk_WaitForPoint(GfxVk_Point());

		const float s = sinf(0.05f), c = cosf(0.05f);
		// ahead is now (c, s, 0) and right (s, -c, 0) in the world
		const float turnedView[8] = {s, 0, c, 0, -c, 0, s, 0};
		const auto Same = [&](const float *got, const float *want, u32 count) {
			for (u32 i = 0; i < count; i++)
				if (fabsf(got[i] - want[i]) > 1e-5f)
					return false;
			return true;
		};
		const bool latched = frame != 1;
		for (u32 i = 0; i < COPIES; i++)
		{
			const bool world = latched && (i == 1 || i == 3 || i == 5 || i == 6);
			const float *wantView = i == 5 ? shadow : world ? turnedView : view;
			CHECK(Same(copies[i] + 16, wantView, 8), "frame %u: copy %u's view: %g %g %g", frame, i, copies[i][16], copies[i][17], copies[i][18]);
			if (i < 6)
				CHECK(fabsf(copies[i][35] - (world ? c : 1.0f)) < 1e-5f && fabsf(copies[i][32] - (world ? s * 0.75f : 0.0f)) < 1e-5f, "frame %u: copy %u's view to the screen: %g %g",
					frame, i, copies[i][32], copies[i][35]);
			else
				CHECK(!memcmp(copies[i] + 32, shadow, 64), "frame %u: copy %u's other matrix", frame, i);
			CHECK(fabsf(copies[i][64 + 8] - (world ? c : 1.0f)) < 1e-5f && fabsf(copies[i][64 + 9] - (world ? s : 0.0f)) < 1e-5f, "frame %u: copy %u's view to the world: %g %g",
				frame, i, copies[i][72], copies[i][73]);
		}
		const float *moved = (const float *)GfxBufferObject_Use(motion)->allocation.mapped;
		if (!frame)
			CHECK(fabsf(moved[32 + 8] - c) < 1e-5f && fabsf(moved[3] - 1.0f) < 1e-5f, "the motion block: %g %g", moved[40], moved[3]);
	}
	return s_failures;
}
