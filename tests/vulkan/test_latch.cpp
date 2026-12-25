// The late latch on the GPU (enhanced/gfx_vk/vk_latch.h) on a real Vulkan implementation: the matrices of a view, turned by
// the shader, against the same view made anew from the turned angles, in double precision. Run by tests/vulkan/run.py under
// the validation layer.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "vk_device.h"
#include "vk_latch.h"

static int s_failures;
#define CHECK(condition, ...) \
	do \
	{ \
		if (!(condition)) \
		{ \
			s_failures++; \
			printf("FAIL %s:%d: ", __FILE__, __LINE__); \
			printf(__VA_ARGS__); \
			printf("\n"); \
		} \
	} while (0)

struct Angles
{
	double yaw, pitch, roll;       // radians: to the left, down, clockwise
};

struct Matrix
{
	double m[4][4];
};

static Matrix Product(const Matrix &a, const Matrix &b)
{
	Matrix out = {};
	for (int i = 0; i < 4; i++)
		for (int j = 0; j < 4; j++)
			for (int k = 0; k < 4; k++)
				out.m[i][j] += a.m[i][k] * b.m[k][j];
	return out;
}

static const double s_eye[3] = {-812.25, 3071.5, 190.0};

// As MatrixForViewer (docs/late-latch.md): right, up, ahead from the game's axes; seen from the eye, or from the world's origin.
static Matrix View(const Angles &a, bool fromEye)
{
	const double sy = sin(a.yaw), cy = cos(a.yaw), sp = sin(a.pitch), cp = cos(a.pitch), sr = sin(a.roll), cr = cos(a.roll);
	const double ahead[3] = {cp * cy, cp * sy, -sp};
	const double left[3] = {sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, sr * cp};
	const double up[3] = {cr * sp * cy + sr * sy, cr * sp * sy - sr * cy, cr * cp};
	Matrix v = {};
	for (int i = 0; i < 3; i++)
	{
		v.m[i][0] = -left[i];
		v.m[i][1] = up[i];
		v.m[i][2] = ahead[i];
		for (int j = 0; j < 3 && !fromEye; j++)
			v.m[3][j] -= s_eye[i] * (j == 0 ? -left[i] : j == 1 ? up[i] : ahead[i]);
	}
	v.m[3][3] = 1.0;
	return v;
}

static Matrix Inverse(const Matrix &view)  // of a rotation and a move
{
	Matrix out = {};
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++)
		{
			out.m[i][j] = view.m[j][i];
			out.m[3][j] -= view.m[3][i] * view.m[j][i];
		}
	out.m[3][3] = 1.0;
	return out;
}

static Matrix Projection(double x, double y, double jitterX, double jitterY, double depth, double near)
{
	Matrix p = {};
	p.m[0][0] = x;
	p.m[1][1] = y;
	p.m[2][0] = jitterX;
	p.m[2][1] = jitterY;
	p.m[2][2] = depth;
	p.m[2][3] = 1.0;
	p.m[3][2] = near;
	return p;
}

enum { ROWS = 24, COPIES = 150 };
struct alignas(16) Constants
{
	float row[ROWS][4];
};

static void Put(Constants *to, u32 at, const Matrix &m)
{
	for (int i = 0; i < 4; i++)
		for (int j = 0; j < 4; j++)
			to->row[at + i][j] = (float)m.m[i][j];
}

// Mouse moves for the shader are read through this.
static int s_now[2];
static void MouseNow(int *x, int *y)
{
	*x = s_now[0];
	*y = s_now[1];
}

static void Report(int x, int y, bool torn)
{
	GfxVkLatch_Report(x, y);
	if (torn)
	{
		// the shader reads it in place; the test finds the record by what was just written
		GfxVkLatchMouse *record = GfxVkLatch_MouseForTests();
		record->x++;
	}
}

struct Case
{
	const char *name;
	Angles from;
	int counts[2];
	bool torn;                     // the record is half another one: the counts of when it was sent are used
	bool jump;                     // a mouse move larger than the culling allowed for
	bool previousTurned;
	bool parts;                    // the frame is sent in two
};

static const double PER_COUNT = 0.0002, MOST = 0.06;

static double Limited(double v, double least, double most)
{
	return v < least ? least : v > most ? most : v;
}

static void Compare(const Case &c, const char *what, const float *got, const Constants &want, u32 from, u32 count)
{
	for (u32 r = from; r < from + count; r++)
	{
		double size = 1.0;
		for (int i = 0; i < 4; i++)
			size = fmax(size, fabs(want.row[r][i]));
		for (int i = 0; i < 4; i++)
			if (fabs(got[r * 4 + i] - want.row[r][i]) > 3e-6 * size)
			{
				CHECK(false, "%s: %s row %u column %d: %.9g, expected %.9g", c.name, what, r, i, got[r * 4 + i], want.row[r][i]);
				return;
			}
	}
}

static bool s_ranBefore;

static void Run(const Case &c)
{
	const Matrix shape = Projection(0.71, 1.27, 0.0003, -0.0007, c.parts ? 0.25 : 0.0, 1.5);
	static Angles lastFrom = {0.37, 0.01, 0.0}, lastTurned;
	const Angles previous = lastFrom, before = c.previousTurned ? lastTurned : lastFrom;
	GfxVkLatchParms parms = {};
	parms.base[0] = 0x7FFFFFF0;    // the totals' low 32 bits may turn over
	parms.base[1] = -77;
	parms.perCount[0] = (float)-PER_COUNT;
	parms.perCount[1] = (float)PER_COUNT;
	for (int i = 0; i < 2; i++)
	{
		parms.least[i] = (float)-MOST;
		parms.most[i] = (float)MOST;
	}
	parms.most[1] = 0.02f;         // near the lowest the game lets one look
	const Matrix view = View(c.from, true);
	float rows[16];
	for (int i = 0; i < 16; i++)
		rows[i] = (float)view.m[i / 4][i % 4];
	GfxVkLatchParms_SetAxes(&parms, rows, (float)-sin(c.from.yaw), (float)cos(c.from.yaw));
	parms.previousTurned = c.previousTurned;

	const int x = (int)((u32)parms.base[0] + (u32)c.counts[0]), y = parms.base[1] + c.counts[1];
	Report(c.torn ? 5 : x, c.torn ? 6 : y, c.torn);
	s_now[0] = x;
	s_now[1] = y;
	const double yaw = Limited(-PER_COUNT * c.counts[0], -MOST, MOST);
	const double pitch = Limited(PER_COUNT * c.counts[1], -MOST, 0.02);
	const Angles turned = {c.from.yaw + yaw, c.from.pitch + pitch, c.from.roll};
	lastFrom = c.from;
	lastTurned = turned;

	const auto Fill = [&](Constants *to, const Angles &a, u32 what, bool fromEye)
	{
		const Matrix v = View(a, fromEye);
		if (what & GFXVK_LATCH_VIEW)
			Put(to, 4, v);
		if (what & GFXVK_LATCH_VIEW_PROJECTION)
			Put(to, 8, Product(v, shape));
		if (what & GFXVK_LATCH_INVERSE_VIEW)
			Put(to, 16, Inverse(v));
	};
	const auto FillMotion = [&](Constants *to, const Angles &a, const Angles &last)
	{
		Put(to, 0, Product(View(last, false), shape));
		Put(to, 4, Product(View(last, true), shape));
		Put(to, 8, Inverse(View(a, false)));
	};

	VkCommandBuffer cmd = GfxVk_BeginFrame();
	CHECK(GfxVkLatch_LastTurned() == s_ranBefore, "%s: the last frame's turn", c.name);
	s_ranBefore = true;
	GfxVkLatch_Arm(&parms);
	CHECK(GfxVkLatch_Armed(), "%s: not armed", c.name);
	static Constants want[COPIES];
	static GfxVkUpload at[COPIES];
	for (u32 i = 0; i < COPIES; i++)
	{
		if (c.parts && (i == 40 || i == 41))
			cmd = GfxVk_SubmitPart();
		Constants made;
		for (u32 k = 0; k < ROWS * 4; k++)
			made.row[k / 4][k % 4] = 1000.0f + (float)(i * 100 + k);  // what isn't the view's stays
		want[i] = made;
		const bool motion = i == 7, fromEye = i & 1;
		const u32 what = motion ? (u32)GFXVK_LATCH_MOTION : i % 8;
		if (motion)
		{
			FillMotion(&made, c.from, previous);
			FillMotion(&want[i], turned, before);
		}
		else
		{
			Fill(&made, c.from, what, fromEye);
			Fill(&want[i], turned, what, fromEye);
		}
		CHECK(GfxVkUpload_Alloc(sizeof(Constants), 256, &at[i]), "%s: %s", c.name, gfxVk.error);
		memcpy(at[i].data, &made, sizeof(made));
		GfxVkLatch_Note(cmd, &at[i], what);
	}
	GfxVkLatch_Disarm();
	CHECK(GfxVk_EndFrame(), "%s: %s", c.name, gfxVk.error);
	GfxVk_WaitForPoint(GfxVk_Point());
	for (u32 i = 0; i < COPIES; i++)
	{
		const float *got = (const float *)at[i].data;
		const u32 what = i == 7 ? (u32)GFXVK_LATCH_MOTION : i % 8;
		char name[64];
		snprintf(name, sizeof(name), "copy %u (%u)", i, what);
		if (i != 7)
			for (u32 r = 0; r < ROWS; r++)
			{
				const u32 part = r >= 4 && r < 8 ? 1 : r >= 8 && r < 12 ? 2 : r >= 16 && r < 20 ? 4 : 0;
				if (!(what & part))
					CHECK(!memcmp(got + r * 4, want[i].row[r], 16), "%s: %s: row %u isn't the view's but changed", c.name, name, r);
			}
		Compare(c, name, got, want[i], 0, ROWS);
		if (s_failures > 20)
			return;
	}
}

int main(int, char **)
{
	const GfxVkInitParms parms = {false, true};
	if (!GfxVk_Init(&parms))
	{
		printf("GfxVk_Init: %s\n", gfxVk.error);
		return 1;
	}
	CHECK(GfxVkLatch_Ready(), "no latch on this GPU");
	gfxVkLatch_mouseNow = MouseNow;
	if (GfxVkLatch_Ready())
	{
		const Case cases[] = {
			{"level", {0.4, 0.0, 0.0}, {120, -60}, false, false, false, false},
			{"looking up", {-2.9, -1.2, 0.0}, {-200, 90}, false, false, true, false},
			{"leaning", {1.7, 0.6, 0.3}, {90, -150}, false, false, true, true},
			{"half a record", {1.7, 0.6, -0.2}, {-31, 44}, true, false, true, false},
			{"a jump", {3.1, 0.2, 0.0}, {9000, 9000}, false, true, false, true},
			{"still", {3.1, 0.2, 0.0}, {0, 0}, false, false, true, false},
		};
		for (const Case &c : cases)
			Run(c);
		// a frame that notes nothing, and the one after it
		GfxVk_BeginFrame();
		CHECK(GfxVkLatch_LastTurned() && !GfxVkLatch_Armed(), "after the last case");
		CHECK(GfxVk_EndFrame(), "an empty frame: %s", gfxVk.error);
		GfxVk_BeginFrame();
		CHECK(!GfxVkLatch_LastTurned(), "after an empty frame");
		CHECK(GfxVk_EndFrame(), "a second empty frame: %s", gfxVk.error);
	}
	GfxVk_Shutdown();
	CHECK(GfxVkMemory_BytesInUse() == 0 && GfxVkMemory_BytesReserved() == 0, "memory left: %llu", (unsigned long long)GfxVkMemory_BytesInUse());
	printf("latch: %s\n", s_failures ? "FAILED" : "ok");
	return s_failures != 0;
}
