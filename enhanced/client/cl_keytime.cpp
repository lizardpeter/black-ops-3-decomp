// P0105 (B0157): a movement key counts from the moment it was pressed to the moment it was let go of. As black-ops-2-decomp's
// P0004, done where this game differs (docs/input.md, "When a key counts").
//
// The movement keys give the part of the last frame they were down (CL_KeyState), and a frame's keys are handed out at the
// start of the frame's own work, just before that. But the bindings note a key's times as com_frameTime, the frame's start,
// whenever it was in truth: a key pressed since the last frame has been down for 0 ms of it, so the player only starts to
// move a whole frame later, and one let go of counts for the whole frame, so he stops a frame late too: 16.7 ms at 60 frames a
// second, 4.2 at 240. The time of each event is known; Com_EventLoop hands it to CL_KeyEvent, which has no use for it.
//
// Here:
// - an event's time is when the window's thread took it, on the game's clock to the millisecond (enhanced/win32/win_input.cpp:
//   that thread wakes for each message). The original's is Windows' message time, which moves in steps of 15.6 ms on
//   another clock;
// - after CL_KeyEvent has run a key's bindings, each button that went down or up with it gets the key's time in place of
//   com_frameTime (Com_KeyEvent);
// - a key can be pressed or let go of after the frame's start too, while the main thread waits for the display or in a low
//   latency mode. What is later than the frame's start counts for the next frame (CL_KeyState).
// A controller's buttons come another way (1413E88F0) and are as they were.
#include "client/client.h"
#include "qcommon/common.h"

#include <string.h>

#include <t7_redirect.h>

T7_REDIRECT("?Com_EventLoop@@YAX_N@Z");

static const int LOCAL_CLIENTS = 2;
static int s_releasedAt[LOCAL_CLIENTS][KB_BUTTON_COUNT];  // when each button last came up

void Com_KeyEvent(int localClientNum, int key, int down, int time)
{
	if ((unsigned int)localClientNum >= LOCAL_CLIENTS)
	{
		CL_KeyEvent(localClientNum, key, down, time);
		return;
	}
	kbutton_t *buttons = playersKb[localClientNum];
	kbutton_t before[KB_BUTTON_COUNT];
	memcpy(before, buttons, sizeof(before));
	const int frame = com_frameTime;
	CL_KeyEvent(localClientNum, key, down, time);
	for (int i = 0; i < KB_BUTTON_COUNT; i++)
	{
		kbutton_t *button = &buttons[i];
		if (button->active && !before[i].active && button->downtime == (unsigned int)frame)
		{
			button->downtime = (unsigned int)time;
		}
		else if (!button->active && before[i].active && button->msec == before[i].msec + ((unsigned int)frame - before[i].downtime))
		{
			const int held = time - (int)before[i].downtime;
			button->msec = before[i].msec + (unsigned int)(held > 0 ? held : 0);
			s_releasedAt[localClientNum][i] = time;
		}
	}
}

float CL_KeyState(kbutton_t *key)
{
	const int frame = com_frameTime;
	int msec = (int)key->msec;
	key->msec = 0;
	if (key->active)
	{
		if (!key->downtime)
			msec = frame;
		else if ((int)key->downtime - frame > 0)
			return msec > 0 ? (msec < cls_frametime ? (float)msec / (float)cls_frametime : 1.0f) : 0.0f;  // pressed since: the next frame's
		else
			msec += frame - (int)key->downtime;
		key->downtime = (unsigned int)frame;
	}
	if (msec <= 0)
		return 0.0f;
	if ((unsigned int)msec < (unsigned int)cls_frametime)
		return (float)msec / (float)(unsigned int)cls_frametime;
	const long long index = key - playersKb[0];
	if (!key->active && index >= 0 && index < LOCAL_CLIENTS * KB_BUTTON_COUNT)
	{
		// let go of since the frame's start: that much is the next frame's
		const int since = s_releasedAt[index / KB_BUTTON_COUNT][index % KB_BUTTON_COUNT] - frame, over = msec - cls_frametime;
		if (since > 0 && over > 0)
			key->msec = (unsigned int)(over < since ? over : since);
	}
	return 1.0f;
}
