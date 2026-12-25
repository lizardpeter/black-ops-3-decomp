// Mouse input: from device counts to the scaled movement CL_MouseMove (1413AE730) turns into view angles. Original
// names partly from the engine lineage (Ghosts' client_mp/cl_input.cpp has the same three steps); source path
// assumed. docs/input-sensitivity.md.
//
// One count turns the view by m_yaw (0.022) degrees times the scale computed here:
//   (m_mouseSensitivity + m_mouseAcceleration * speed) * ADS blend * tan(vertical FOV / 2) / tan(65-at-4:3 / 2)
// so sensitivity follows the field of view in hip fire too (B0016), changes with speed when acceleration is on,
// and can be smoothed over eight frames (m_mouseFilter) or halved (m_filter).

#include <math.h>
#include <string.h>

#include "universal/dvar.h"
#include "client/client.h"
#include "qcommon/com_clients.h"
#include "qcommon/common.h"

#define T7_SOURCE "client/cl_input.cpp"
#include <t7_static.h>

T7_STATIC float s_lastMouseX T7_AT("", "s_lastMouseX");
T7_STATIC float s_lastMouseY T7_AT("", "s_lastMouseY");
T7_STATIC float s_mouseHistoryX[][MAX_MOUSE_HISTORY] T7_AT("", "s_mouseHistoryX");
T7_STATIC float s_mouseHistoryY[][MAX_MOUSE_HISTORY] T7_AT("", "s_mouseHistoryY");

// 1413ACBD0  client/cl_input.cpp
// The mouse movement of this frame, in counts. With consume false it only repeats the last result. m_filter halves
// it (the original's averaging with the other buffer survives only as the halving); m_mouseFilter > 0 replaces it
// by a weighted average of the last eight frames, weights (m_mouseFilter / 20)^i.
void CL_GetMouseMovement(int localClientNum, float *mx, float *my, bool consume)
{
	if (!consume)
	{
		*mx = s_lastMouseX;
		*my = s_lastMouseY;
		return;
	}
	bool halve = Dvar_GetBool(m_filter);
	float y = (float)mouseIn.mouseDy[mouseIn.mouseIndex];
	float x = (float)mouseIn.mouseDx[mouseIn.mouseIndex];
	if (halve)
	{
		y = y * 0.5f;
		x = x * 0.5f;
	}
	*mx = x;
	*my = y;
	float filter = Dvar_GetFloat(m_mouseFilter);
	if (filter > 0.0f)
	{
		memmove(&s_mouseHistoryX[localClientNum][1], &s_mouseHistoryX[localClientNum][0],
		        (MAX_MOUSE_HISTORY - 1) * sizeof(float));
		memmove(&s_mouseHistoryY[localClientNum][1], &s_mouseHistoryY[localClientNum][0],
		        (MAX_MOUSE_HISTORY - 1) * sizeof(float));
		float decay = filter / 20.0f;
		s_mouseHistoryX[localClientNum][0] = *mx;
		s_mouseHistoryY[localClientNum][0] = *my;
		float weight = 1.0f;
		float total = 0.0f;
		float sumX = 0.0f;
		float sumY = 0.0f;
		for (unsigned int i = 0; i != MAX_MOUSE_HISTORY; i++)
		{
			total += weight;
			sumX += weight * s_mouseHistoryX[localClientNum][i];
			sumY += weight * s_mouseHistoryY[localClientNum][i];
			weight *= decay;
		}
		*mx = sumX / total;
		*my = sumY / total;
	}
	mouseIn.mouseIndex ^= 1;
	s_lastMouseX = *mx;
	s_lastMouseY = *my;
	mouseIn.mouseDx[mouseIn.mouseIndex] = 0;
	mouseIn.mouseDy[mouseIn.mouseIndex] = 0;
}

// 1413ACDF0  client/cl_input.cpp
// The last movement (s_lastMouse*) scaled for CL_MouseMove: sensitivity plus acceleration by speed (counts per
// millisecond), times the weapon's ADS sensitivity blended in by the ADS fraction, times the current vertical
// FOV's tangent over that of the default 65 (0.47780272 = tan(32.5 deg) * 3/4). With no cgame the tangent is read
// from address 0x131D6C (a null cg_t): the original has the same read.
void sub_1413ACDF0(int localClientNum, float *mx, float *my)
{
	float x = s_lastMouseX;
	float y = s_lastMouseY;
	float speed = sqrtf(x * x + y * y);
	speed = speed / (float)cls_frametime;
	float accel = Dvar_GetFloat(m_mouseAcceleration);
	float sens = Dvar_GetFloat(m_mouseSensitivity);
	sens = sens + accel * speed;
	const playerState_s *ps = CG_GetPredictedPlayerState(localClientNum);
	float adsFrac = ps->fWeaponPosFrac;
	float adsSens = BG_GetWeaponADSTurnRateScalar(ps->weapon);
	sens = sens * (adsSens * adsFrac + (1.0f - adsFrac));
	unsigned long long cgArray = sub_141406ED0();
	unsigned long long cg = cgArray && localClientNum < cg_localClientCount
	                            ? cgArray + (unsigned long long)(long long)localClientNum * CG_SIZE
	                            : 0;
	sens = sens * (*(const float *)(cg + 0x131D6C) / 0.47780272f);
	*my = sens * y;
	*mx = sens * x;
}

static inline signed char ClampChar(int i)
{
	if (i < -128)
		return (signed char)-128;
	return (signed char)(i > 127 ? 127 : i);
}


// The cgame's limit for one turn, scaled to this frame: max(-cap, min(delta, cap)), cap = limit * frame seconds.
// With `limited` (cl +0xB8 == 1 and not cl +0x790 bit 0) a limit outside (0, 360] means 360 degrees a second.
static inline float CL_CapTurn(float delta, float limit, bool limited, float frameSeconds)
{
	if (limited ? !(limit > 0.0f) || !(360.0f - limit >= 0.0f) : false)
		limit = 360.0f;
	else if (!(limit > 0.0f))
		return delta;
	float cap = limit * frameSeconds;
	float upper = delta - cap >= 0.0f ? cap : delta;
	float lower = -cap;
	return lower - upper >= 0.0f ? lower : upper;
}

// 1413AE730  client/cl_input.cpp
// The mouse into this command: yaw by m_yaw, pitch by m_pitch (or forward/back with m_forward when mouse look is
// off), strafe with m_side while +strafe is held, each turn capped by the cgame's speed limits for this frame; the
// clamped mouse amounts go into the command (+0x3B pitch, +0x3C yaw), then aim assist corrects the view.
void CL_MouseMove(int localClientNum, usercmd_s *cmd)
{
	clientActive_t *cl = CL_GetLocalClientGlobals(localClientNum);
	if (!cls_frametime)
		return;
	if (cl->snap.ps.pm_flags & 0x400000010000000ULL)
		return;
	if (cl->snap.ps.handState[0].weaponState == 0x3F)
		return;
	if (cl->snap.ps.animMovement.flags & 8)
		return;
	float frameSeconds = (float)cls_frametime * 0.001f;
	float my;
	float mx;
	sub_1413ACDF0(localClientNum, &mx, &my);
	if (!BG_MeleeChargeShouldLockView(CG_GetPredictedPlayerState(localClientNum)))
	{
		bool lockMove = false;
		if ((cl->snap.ps.otherFlags & 0x200) && demo.state != DEMO_STATE_PLAYING)
		{
			lockMove = true;
			cmd->forwardmove = 0;
			cmd->rightmove = 0;
		}
		if (mx != 0.0f || my != 0.0f)
		{
			int yawAmount = 0;
			int pitchAmount = 0;
			bool limited = cl->snap.ps.pm_type == 1 && !(cl->snap.ps.linkFlags & 1);
			if (playersKb[localClientNum][KB_STRAFE].active)
			{
				if (!lockMove)
				{
					float side = Dvar_GetFloat(m_side);
					int moved = (int)floorf(side * mx + 0.5f);
					cmd->rightmove = ClampChar(cmd->rightmove + moved);
				}
			}
			else
			{
				float yawSpeed = Dvar_GetFloat(m_yaw);
				float delta = CL_CapTurn(yawSpeed * mx, cl->cgameMaxYawSpeed, limited, frameSeconds);
				cl->viewangles[1] = cl->viewangles[1] - delta;
				float amount = 127.0f - mx >= 0.0f ? mx : 127.0f;
				yawAmount = -(int)amount;
			}
			if ((playersKb[localClientNum][KB_MLOOK].active || Dvar_GetBool(cl_freelook)) && !playersKb[localClientNum][KB_STRAFE].active)
			{
				float pitchSpeed = Dvar_GetFloat(m_pitch);
				float delta = CL_CapTurn(pitchSpeed * my, cl->cgameMaxPitchSpeed, limited, frameSeconds);
				cl->viewangles[0] = delta + cl->viewangles[0];
				float amount = 127.0f - my >= 0.0f ? my : 127.0f;
				pitchAmount = (int)((float)(Dvar_GetFloat(m_pitch) > 0.0f ? 1 : -1) * amount);
			}
			else if (!lockMove)
			{
				float forward = Dvar_GetFloat(m_forward);
				int moved = (int)floorf(forward * my + 0.5f);
				cmd->forwardmove = ClampChar(cmd->forwardmove - moved);
			}
			cmd->pitchmove = ClampChar(cmd->pitchmove + pitchAmount);
			cmd->yawmove = ClampChar(cmd->yawmove + yawAmount);
		}
	}
	if (clientGameStates[localClientNum].lastInput == LAST_INPUT_GAMEPAD || !sub_1408A5010(localClientNum))
		return;
	AimInput input;
	input.deltaTime = frameSeconds;
	input.deltaTimeScaled = (float)cls_aimFrametime * 0.001f;
	input.pitch = cl->viewangles[0];
	input.pitchAxis = 0.0f;
	input.pitchMax = 0.0f;
	input.yaw = cl->viewangles[1];
	input.yawAxis = 0.0f;
	input.yawMax = 0.0f;
	input.forwardAxis = 0.0f;
	input.rightAxis = 0.0f;
	input.mouseInput = 1;
	input.buttons[0] = cl->cgameExtraButton_bits[0] | cmd->button_bits[0];
	input.buttons[1] = cl->cgameExtraButton_bits[1] | cmd->button_bits[1];
	input.buttons[2] = cl->cgameExtraButton_bits[2] | cmd->button_bits[2];
	input.localClientNum = localClientNum;
	const playerState_s *ps = CG_GetPredictedPlayerState(localClientNum);
	input.ps = (const playerState_s *)ps;
	input.meleeChargeDist = (unsigned short)ps->meleeChargeDist;
	input.meleeChargeEnt = (unsigned short)ps->meleeChargeEnt;
	input.adsFrac = ps->fWeaponPosFrac;
	AimOutput output;
	if (!(ps->pm_flags & 0x20000000000000ULL) || cl->snap.ps.pm_type - 2U <= 1)
	{
		AimAssist_UpdateMouseInput(&input, &output);
	}
	else
	{
		input.pitchAxis = my;
		input.yawAxis = mx;
		if ((int)cmd->button_bits[0] < 0)
			cmd->button_bits[1] |= 0x30000000;
		output.meleeChargeDist = input.meleeChargeDist;
		output.meleeChargeEnt = input.meleeChargeEnt;
		output.pitch = input.pitch;
		output.yaw = input.yaw;
		if (my != 0.0f || mx != 0.0f)
		{
			float baseX;
			float baseY;
			const dvar_t *direction = aim_mouseDirection;
			if (!direction)
			{
				baseX = 0.0f;
				baseY = 0.0f;
			}
			else
			{
				const dvar_t *variant = direction;
				if (*(const int *)((const char *)direction + 0x1C) == 0xF)
				{
					variant = Dvar_GetSessionModeSpecificDvarInternal(direction, (int)(com_sessionModeState << 28) >> 28);
					direction = aim_mouseDirection;
				}
				baseX = *(const float *)((const char *)variant + 0x28);
				baseY = *(const float *)((const char *)variant + 0x2C);
			}
			float x = mx + baseX;
			float y = my + baseY;
			float length = sqrtf(y * y + x * x);
			float one = 1.0f;
			if (-length >= 0.0f)
				length = one;
			float inverse = one / length;
			x = x * inverse;
			y = y * inverse;
			Dvar_SetVec2(direction, x * 250.0f, y * 250.0f);
			unsigned long long packed = (unsigned long long)*(unsigned int *)&y
			                            | (unsigned long long)*(unsigned int *)&x << 32;
			sub_140104EA0(packed, &input, &output);
		}
	}
	cl->viewangles[0] = output.pitch;
	cl->viewangles[1] = output.yaw;
	cmd->meleeChargeEnt = output.meleeChargeEnt;
	cmd->meleeChargeDist = output.meleeChargeDist;
}

// 141397820  client/cl_input.cpp
// How much of the last frame a key was down, 0 to 1, and starts counting anew. A key that went down in this frame has not been
// down for any of it yet (B0157).
float CL_KeyState(kbutton_t *key)
{
	int msec = (int)key->msec;
	key->msec = 0;
	if (key->active)
	{
		msec = key->downtime ? msec + (com_frameTime - (int)key->downtime) : com_frameTime;
		key->downtime = (unsigned int)com_frameTime;
	}
	if (msec <= 0)
		return 0.0f;
	if ((unsigned int)msec >= (unsigned int)cls_frametime)
		return 1.0f;
	return (float)msec / (float)(unsigned int)cls_frametime;
}
