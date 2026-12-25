// gfx_vk/vk_latch.h: the late latch's last step, on the GPU (P0106; docs/late-latch.md).
//
// The frame's view is turned once by the CPU, as the render thread starts on it. From there the frame still has to be
// recorded, sent, and reached by a GPU that may be busy with the one before. So a compute shader runs just before the first
// use of the view: it reads the mouse from memory the raw input thread writes at every report, and turns the view by what
// came since. Every shader of the game takes the camera from the same matrices at the same places of one constant buffer, of
// which each draw has a copy in the frame's upload space; the shader turns the copies the frame notes here. So the game's
// own shaders are as they were.
//
// The copies are noted while the frame is recorded, after the shader that will turn them: what it reads (a Job) is filled in
// when the commands are sent. A frame sent in several parts turns each part's copies with the turn of the first.
#pragma once

struct GfxVkLatchParms
{
	int base[2];                   // the mouse's totals (low 32 bits) that the view already has
	float perCount[2];             // radians a count turns: yaw to the left, pitch down
	float least[2], most[2];       // radians: how far each may still turn
	float up[3], side[3];          // the axes of the two in the view's space, in its handedness
	bool previousTurned;           // the last view shown was one this turned, and what this frame reprojects from
};

// The axes, from the view matrix (rows that take the world's axes to the view's space) and which way is level left of it
// in the world. A view's space is the world's in a mirror (right, up, ahead), where a turn goes the other way round its axis.
inline void GfxVkLatchParms_SetAxes(GfxVkLatchParms *parms, const float *view, float leftX, float leftY)
{
	const float *x = view, *y = view + 4, *z = view + 8;
	const float determinant = x[0] * (y[1] * z[2] - y[2] * z[1]) - x[1] * (y[0] * z[2] - y[2] * z[0]) + x[2] * (y[0] * z[1] - y[1] * z[0]);
	const float sign = determinant < 0.0f ? -1.0f : 1.0f;
	for (int i = 0; i < 3; i++)
	{
		parms->up[i] = z[i] * sign;
		parms->side[i] = (x[i] * leftX + y[i] * leftY) * sign;
	}
}

// What is at a noted address, 16-byte aligned: the game's per-scene constants with these matrices of the view in them...
enum
{
	GFXVK_LATCH_VIEW = 1,
	GFXVK_LATCH_VIEW_PROJECTION = 2,
	GFXVK_LATCH_INVERSE_VIEW = 4,
	GFXVK_LATCH_MOTION = 8,        // ...or a block for motion vectors: this view and the last
};

// The mouse's totals as the GPU reads them: written as one, and checked, so that half of one is never used.
struct alignas(16) GfxVkLatchMouse
{
	typedef int Words __attribute__((vector_size(16)));  // stored at once
	int x, y;
	unsigned int sequence, check;
};

inline unsigned int GfxVkLatchMouse_Check(int x, int y, unsigned int sequence)
{
	const unsigned int swapped = (unsigned int)y << 16 | (unsigned int)y >> 16;
	return (unsigned int)x ^ swapped ^ sequence ^ 0x9E3779B9u;
}

bool GfxVkLatch_Create();              // false: this GPU does without
void GfxVkLatch_Destroy();
bool GfxVkLatch_Ready();
// The raw input thread, after it counted a report: the mouse's totals now (low 32 bits). At any time, latch or not.
void GfxVkLatch_Report(int x, int y);
GfxVkLatchMouse *GfxVkLatch_MouseForTests();
// The mouse's totals now, asked for as the frame is sent: for a GPU that reads half a record.
extern void (*gfxVkLatch_mouseNow)(int *x, int *y);

// The thread that records the frame:
void GfxVkLatch_Arm(const GfxVkLatchParms *parms);  // this frame's view can be turned
void GfxVkLatch_Disarm();                           // no more of it is noted
bool GfxVkLatch_Armed();
bool GfxVkLatch_Turned();                           // something was noted in this frame
bool GfxVkLatch_LastTurned();                       // the last frame's view was turned
bool GfxVkLatch_StartsPart();                       // the next note records commands: no pass may be open
struct VkCommandBuffer_T;
void GfxVkLatch_Note(VkCommandBuffer_T *commands, struct GfxVkUpload *constants, unsigned int what);
// vk_device.cpp: before the commands recorded so far are sent, and as a frame begins
void GfxVkLatch_BeforeSend();
void GfxVkLatch_BeginFrame();
