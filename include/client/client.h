// client/client.h (reconstructed: only what reconstructed code uses so far)
#pragma once

#include "demo/demo_common.h"

#include "universal/dvar.h"

struct dvar_t;
#include "client_mp/client_mp.h"

enum { MAX_MOUSE_HISTORY = 8 };

// Mouse movement in device counts, double-buffered: the input side (CL_MouseEvent, 1413AC9E0) stores this frame's
// counts at mouseIndex; CL_GetMouseMovement reads them, flips the index and clears the other slot. clientMouse_t
// and mouseIn are Treyarch's names (PS4 symbol builds, client/cl_input.cpp); the PC layout is the same.
struct clientMouse_t
{
	int mouseDx[2];
	int mouseDy[2];
	int mouseIndex;
};
static_assert(sizeof(clientMouse_t) == 0x14, "clientMouse_t");
extern clientMouse_t mouseIn;
extern int cls_frametime;  // milliseconds this client frame

extern const dvar_t *m_pitch;
extern const dvar_t *m_yaw;
extern const dvar_t *m_forward;
extern const dvar_t *m_side;
extern const dvar_t *m_filter;
extern const dvar_t *m_mouseFilter;
extern const dvar_t *m_mouseAcceleration;
extern const dvar_t *m_mouseSensitivity;
extern const dvar_t *cl_freelook;
extern const dvar_t *cl_ingame;
extern const dvar_t *cl_userTestBuild;
extern const dvar_t *player_name;
extern const dvar_t *cl_voice;
extern const dvar_t *maxVoicePacketsPerFrame;
extern const dvar_t *cl_timeout;
extern const dvar_t *cl_connectTimeout;
extern const dvar_t *cl_connectionAttempts;
extern const dvar_t *splitscreen;
extern const dvar_t *splitscreen_playerCount;
extern const dvar_t *splitscreen_horizontal;
extern const dvar_t *cl_disableHeroRenders;

// The cgame's per-local-client globals (cg_t, 0x342720 bytes each) are reached through an encrypted pointer
// (docs/obfuscation.md). The exe inlines the decode at every use; it also has out-of-line copies, all the same
// algorithm, and reconstructed code calls one of them.
extern unsigned long long cg_arrayEncoded;
extern int cg_localClientCount;
unsigned long long sub_141406ED0();  // decodes cg_arrayEncoded
enum { CG_SIZE = 0x342720 };

const playerState_s *CG_GetPredictedPlayerState(int localClientNum);
float BG_GetWeaponADSTurnRateScalar(unsigned long long weapon);  // the weapon's ADS sensitivity multiplier (attachments override)

// Aim assist's input and output for one command (layout from CL_MouseMove's use; Ghosts' AimInput/AimOutput have the
// same roles). Padding is left as the original leaves it: unwritten.
// AimInput/AimOutput field names are Treyarch's (PS4 symbol builds); the PC AimInput has mouseInput and padding
// before the button bits, which the PS4 one lacks.
struct AimInput
{
	float deltaTime;        // cls_frametime in seconds
	float deltaTimeScaled;  // 149BB4714 (ms) in seconds
	float pitch;
	float pitchAxis;        // mouse Y in the mouse-direction path
	float pitchMax;
	float yaw;
	float yawAxis;          // mouse X in the mouse-direction path
	float yawMax;
	float forwardAxis;
	float rightAxis;
	unsigned short mouseInput;  // always 1 here
	unsigned short pad2A;
	unsigned int buttons[3];
	int localClientNum;
	unsigned int pad3C;
	const playerState_s *ps;
	float adsFrac;
	unsigned short meleeChargeEnt;
	unsigned short meleeChargeDist;
};
static_assert(sizeof(AimInput) == 0x50, "AimInput");

struct AimOutput
{
	float pitch;
	float yaw;
	unsigned short meleeChargeEnt;
	unsigned short meleeChargeDist;
};

// usercmd_s and kbutton_t as Treyarch defines them (PS4 symbol builds); every PC offset used here agrees.
struct usercmd_s
{
	int serverTime;
	unsigned int button_bits[3];  // game_button_bits_t (bitarray<72>)
	int angles[3];
	unsigned long long weapon;    // union Weapon
	unsigned long long offHandWeapon;
	unsigned long long lastWeaponAltModeSwitch;
	signed char forwardmove;
	signed char rightmove;
	signed char upmove;
	signed char pitchmove;
	signed char yawmove;
	unsigned short meleeChargeEnt;
	unsigned short meleeChargeDist;
	union
	{
		float rollmove;
		short damageKick[2];
	};
	char selectedLocation[2];
	unsigned char selectedYaw;
	unsigned short lastInput;
	unsigned short streamerState;
};
static_assert(sizeof(usercmd_s) == 0x50, "usercmd_s (PS4 size)");

struct kbutton_t
{
	int down[2];
	unsigned int downtime;
	unsigned int msec;
	bool active;
	bool wasPressed;
	bool mustRelease;
	float val;
};
static_assert(sizeof(kbutton_t) == 0x18, "kbutton_t");

// playersKb (14F2C6B20): kbutton_t[MAX_LOCAL_CLIENTS][49] on the PC ([4][47] on the PS4). Button 8 is the strafe
// button and 13 mouse look, at the same indices on both (PS4 CL_MouseMove reads playersKb[lc][8] and [13]).
// Button 48 is +talk (CL_ExecBinding's bindings 0x69/0x6A); voice reads only local client 0's (sub_141EE98E0).
enum { KB_BUTTON_COUNT = 49, KB_STRAFE = 8, KB_MLOOK = 13, KB_TALK = 48 };
extern kbutton_t playersKb[][KB_BUTTON_COUNT];
extern int cls_aimFrametime;             // 149BB4714
extern const dvar_t *aim_mouseDirection; // 14E418348: a vec2 dvar CL_MouseMove writes the mouse direction to

clientActive_t *CL_GetLocalClientGlobals(int localClientNum);
bool BG_MeleeChargeShouldLockView(const playerState_s *ps);
bool sub_1408A5010(int localClientNum);
void AimAssist_UpdateMouseInput(const AimInput *input, AimOutput *output);
void sub_140104EA0(unsigned long long direction, const AimInput *input, AimOutput *output);
void Dvar_SetVec2(const dvar_t *dvar, float x, float y);
const dvar_t *Dvar_GetSessionModeSpecificDvarInternal(const dvar_t *dvar, int sessionMode);
extern unsigned int com_sessionModeState;  // 158AE65C4; the low 4 bits, sign-extended, are the session mode

float CL_KeyState(kbutton_t *key);        // 141397820
void CL_MouseMove(int localClientNum, usercmd_s *cmd);
void CL_GetMouseMovement(int localClientNum, float *mx, float *my, bool consume);
void sub_1413ACDF0(int localClientNum, float *mx, float *my);
void CL_RegisterDvars();
void CL_Project_RegisterDvars();
