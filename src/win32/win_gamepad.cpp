// win32/win_gamepad.cpp (reconstructed): the PC gamepads. The PS4 build has the same functions in
// orbis/orbis_gamepad.cpp (GPad_*), which give the names; the PC GamePad entry is its own (0x70 bytes, XInput or a
// DualShock through libScePad).

#include <math.h>
#include "qcommon/com_clients.h"
#include "universal/dvar.h"

struct XINPUT_VIBRATION
{
	unsigned short wLeftMotorSpeed;
	unsigned short wRightMotorSpeed;
};

struct ScePadVibrationParam
{
	unsigned char largeMotor;
	unsigned char smallMotor;
};

extern "C" unsigned long XInputSetState(unsigned long userIndex, XINPUT_VIBRATION *vibration);
extern "C" int scePadSetVibration(int handle, const ScePadVibrationParam *param);

// s_gamePads (159B7D2B0): one entry per controller port. Only the fields used here are laid out.
struct GamePad
{
	bool enabled;
	int device;                  // 0..3: XInput user slots, 4..7: DualShock pads (index into s_gamePadDevices)
	unsigned int digitals;
	unsigned int lastDigitals;
	float analogs[2];
	float lastAnalogs[2];
	float sticks[4];
	float lastSticks[4];
	bool stickDown[4][2];
	bool stickDownLast[4][2];
	float lowRumble;             // 0..1, the PS4 GamePad's names
	float highRumble;
	XINPUT_VIBRATION vibration;  // the motor speeds last sent
	char unknown05C[0x14];
};
static_assert(sizeof(GamePad) == 0x70, "GamePad");

// s_gamePadDevices (159B7D260): per device, the XInput user index or the libScePad handle.
struct GamePadDevice
{
	int handle;
	int unknown04;
};

extern GamePad s_gamePads[];

enum ProfileSetting
{
	PROFILE_GPAD_RUMBLE = 1,  // the PS4 enum's value
	PROFILE_LEFT_STICK_LIMIT = 16,
	PROFILE_RIGHT_STICK_LIMIT = 17,
};

int Settings_GetInt(ProfileSetting setting, int controllerIndex);  // 14171E710
extern GamePadDevice s_gamePadDevices[8];

struct XINPUT_GAMEPAD
{
	unsigned short buttons;
	unsigned char leftTrigger;
	unsigned char rightTrigger;
	short thumbLX, thumbLY;
	short thumbRX, thumbRY;
};

struct GamePadButtonMap
{
	unsigned int input;
	unsigned int output;
};

extern const GamePadButtonMap s_xinputButtonMap[14];
extern const dvar_t *gpad_button_deadzone;
extern const dvar_t *gpad_stick_deadzone_max;
extern const dvar_t *gpad_stick_pressed;
extern const dvar_t *gpad_stick_pressed_hysteresis;
bool Storage_IsFileReady(int controllerIndex, int file, int mode);

static float StickLimit(ProfileSetting setting, int portIndex)
{
	// Settings_GetInt returns the raw bits of this floating-point setting.
	int bits = Settings_GetInt(setting, portIndex);
	return __builtin_bit_cast(float, bits);
}

// 1423BB210. A stick deflected past the profile limit suppresses its click.
void GPad_UpdateDigitals(int portIndex, const XINPUT_GAMEPAD *state)
{
	GamePad &pad = s_gamePads[portIndex];
	pad.lastDigitals = pad.digitals;
	pad.digitals = 0;
	for (const GamePadButtonMap &button : s_xinputButtonMap)
		if (state->buttons & button.input)
			pad.digitals |= button.output;

	float left = 1.0f, right = 1.0f;
	if (Storage_IsFileReady(portIndex, 0, 0))
	{
		left = StickLimit(PROFILE_LEFT_STICK_LIMIT, portIndex);
		right = StickLimit(PROFILE_RIGHT_STICK_LIMIT, portIndex);
	}
	if (fabsf(pad.sticks[2]) > right || fabsf(pad.sticks[3]) > right)
		pad.digitals &= ~0x80u;
	if (fabsf(pad.sticks[0]) > left || fabsf(pad.sticks[1]) > left)
		pad.digitals &= ~0x40u;
}

// 1423BB420
void GPad_UpdateAnalogs(int portIndex, const XINPUT_GAMEPAD *state)
{
	GamePad &pad = s_gamePads[portIndex];
	float deadzone = Dvar_GetFloat(gpad_button_deadzone);
	for (int i = 0; i < 2; ++i)
	{
		pad.lastAnalogs[i] = pad.analogs[i];
		float value = (i ? state->rightTrigger : state->leftTrigger) / 255.0f;
		float scaled = (value - deadzone) / (1.0f - deadzone);
		pad.analogs[i] = scaled <= 0.0f ? 0.0f : scaled;
	}
}

// 1423BB4F0. Tick units for the inner dead zone, normalized units for the outer.
void GPad_ConvertStickToVec2(short x, short y, float *out, float inner)
{
	inner /= 255.0f;
	float dx = x / 32767.0f, dy = y / 32767.0f;
	float outer = Dvar_GetFloat(gpad_stick_deadzone_max);
	float length = sqrtf(dx * dx + dy * dy);
	float inverse = 1.0f / (length <= 0.0f ? 1.0f : length);
	float magnitude = 0.0f;
	if (!(inner > length))  // An unordered comparison also reaches the scaling path.
		magnitude = length > 1.0f - outer ? 1.0f : (length - inner) / (1.0f - (outer + inner));
	out[0] = dx * inverse * magnitude;
	out[1] = dy * inverse * magnitude;
}

// 1423BB620
void GPad_UpdateSticks(int portIndex, const XINPUT_GAMEPAD *state, float left, float right)
{
	float sticks[4];
	GPad_ConvertStickToVec2(state->thumbLX, state->thumbLY, sticks, left);
	GPad_ConvertStickToVec2(state->thumbRX, state->thumbRY, sticks + 2, right);
	GamePad &pad = s_gamePads[portIndex];
	for (int axis = 0; axis < 4; ++axis)
	{
		pad.lastSticks[axis] = pad.sticks[axis];
		pad.sticks[axis] = sticks[axis];
	}
	float pressed = Dvar_GetFloat(gpad_stick_pressed);
	float hysteresis = Dvar_GetFloat(gpad_stick_pressed_hysteresis);
	for (int axis = 0; axis < 4; ++axis)
	{
		for (int dir = 0; dir < 2; ++dir)
		{
			bool down = pad.stickDown[axis][dir];
			pad.stickDownLast[axis][dir] = down;
			float threshold = down ? pressed - hysteresis : pressed + hysteresis;
			pad.stickDown[axis][dir] = dir ? pad.sticks[axis] < -threshold : pad.sticks[axis] > threshold;
		}
	}
}

// 1423BB7E0  win32/win_gamepad.cpp
// Clears the port's motor speeds and, when the pad is enabled, sends them (zero) to its device.
void GPad_StopRumbles(int portIndex)
{
	GamePad *pad = &s_gamePads[portIndex];
	pad->vibration.wRightMotorSpeed = 0;
	pad->vibration.wLeftMotorSpeed = 0;
	if (!pad->enabled)
		return;
	unsigned int device = (unsigned int)pad->device;
	if (device <= 3)
	{
		XInputSetState(s_gamePadDevices[device].handle, &pad->vibration);
	}
	else if (device - 4 <= 3)
	{
		ScePadVibrationParam param = {0, 0};
		scePadSetVibration(s_gamePadDevices[device].handle, &param);
	}
}

// 1423BB860  win32/win_gamepad.cpp
// With rumble enabled in the profile and the port's local client last using the gamepad, turns the port's rumble
// levels into motor speeds and sends them; otherwise stops the motors.
void GPad_UpdateRumbles(int portIndex)
{
	if (!Settings_GetInt(PROFILE_GPAD_RUMBLE, portIndex))
	{
		GPad_StopRumbles(portIndex);
		return;
	}
	// the local client this controller belongs to (-1 when none; the original then reads the entry before the array)
	int localClientNum = -1;
	for (int i = 0; i < 2; ++i)
	{
		if (clientGameStates[i].controllerIndex == portIndex)
		{
			localClientNum = clientGameStates[i].localClientNum;
			break;
		}
	}
	if (clientGameStates[localClientNum].lastInput != LAST_INPUT_GAMEPAD)
	{
		GPad_StopRumbles(portIndex);
		return;
	}
	GamePad *pad = &s_gamePads[portIndex];
	float low = pad->lowRumble;
	float high = pad->highRumble;
	pad->vibration.wLeftMotorSpeed = (unsigned short)(int)(low * 65535.0f);
	pad->vibration.wRightMotorSpeed = (unsigned short)(int)(high * 65535.0f);
	if (!pad->enabled)
		return;
	unsigned int device = (unsigned int)pad->device;
	if (device <= 3)
	{
		XInputSetState(s_gamePadDevices[device].handle, &pad->vibration);
	}
	else if (device - 4 <= 3)
	{
		ScePadVibrationParam param;
		param.largeMotor = (unsigned char)(int)(low * 255.0f);
		param.smallMotor = (unsigned char)(int)(high * 255.0f);
		scePadSetVibration(s_gamePadDevices[device].handle, &param);
	}
}

// 1423BBBE0
bool GPad_InUse(int localClientNum)
{
	return clientGameStates[localClientNum].lastInput == LAST_INPUT_GAMEPAD;
}
