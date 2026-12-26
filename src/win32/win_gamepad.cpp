// win32/win_gamepad.cpp (reconstructed): the PC gamepads. The PS4 build has the same functions in
// orbis/orbis_gamepad.cpp (GPad_*), which give the names; the PC GamePad entry is its own (0x70 bytes, XInput or a
// DualShock through libScePad).

#include <math.h>
#include "client/client.h"
#include "lui/ui_datamodel.h"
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
	int portIndex;  // -1 when unassigned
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

struct ScePadData
{
	char unknown00[0x4C];
	bool connected;
	char unknown4D[0x33];
};

struct XINPUT_STATE
{
	unsigned int packet;
	XINPUT_GAMEPAD state;
};

extern "C" unsigned long XInputGetState(unsigned long userIndex, XINPUT_STATE *state);
extern "C" int scePadReadState(int handle, ScePadData *data);
extern "C" int scePadOpen(int user, int type, int index, const void *options);
extern "C" int scePadClose(int handle);

using GamePadCallback = void (*)(int);
extern GamePadCallback s_removedCB;
extern GamePadCallback s_insertedCB;
extern const dvar_t *unk_1493317F0;
void sub_1413E79F0(int portIndex);
void sub_1413F2130(int localClientNum);
void sub_1423BBDD0();

static void NotifyControllerModels()
{
	for (int i = 0; i < 2; ++i)
		if (clientGameStates[i].controllerTypeModel)
			UI_Model_NotifySubscriptions(clientGameStates[i].controllerTypeModel);
}

// 1423BB9A0. Reset a port and return the associated client to keyboard input.
void sub_1423BB9A0(int portIndex)
{
	GamePad &pad = s_gamePads[portIndex];
	pad = {};
	pad.device = 8;
	XInputSetState(portIndex, &pad.vibration);
	XINPUT_GAMEPAD empty = {};
	GPad_UpdateSticks(portIndex, &empty, 0, 0);
	GPad_UpdateDigitals(portIndex, &empty);
	GPad_UpdateAnalogs(portIndex, &empty);
	sub_1413E79F0(portIndex);
	int client = Com_ControllerIndex_GetLocalClientNum(portIndex);
	sub_1413F2130(client);
	Com_LocalClient_LastInput_Set(client, LAST_INPUT_KEYBOARD, true);
}

// 1423BBAB0. Report a transition only if its callback has been installed.
void sub_1423BBAB0(int portIndex)
{
	GamePad &pad = s_gamePads[portIndex];
	bool previous = pad.enabled;
	pad.enabled = false;
	unsigned int device = pad.device;
	if (device < 4)
	{
		XINPUT_STATE state;
		pad.enabled = XInputGetState(s_gamePadDevices[device].handle, &state) == 0;
	}
	else if (device < 8)
	{
		ScePadData data;
		pad.enabled = scePadReadState(s_gamePadDevices[device].handle, &data) >= 0 && data.connected;
	}
	if (s_removedCB && previous && !pad.enabled)
	{
		sub_1423BBDD0();
		s_removedCB(portIndex);
		sub_1423BB9A0(portIndex);
	}
	else if (s_insertedCB && !previous && pad.enabled)
	{
		s_insertedCB(portIndex);
		NotifyControllerModels();
	}
}

static void UnassignDevice(int portIndex)
{
	GamePad &pad = s_gamePads[portIndex];
	if (pad.device == 8)
		return;
	if ((unsigned int)pad.device < 8)
		s_gamePadDevices[pad.device].portIndex = -1;
	pad.device = 8;
	sub_1423BBAB0(portIndex);
}

// 1423BBC00. Detach the old assignments on both ends first.
void sub_1423BBC00(int portIndex, unsigned int device)
{
	UnassignDevice(portIndex);
	if (device < 8)
	{
		GamePadDevice &target = s_gamePadDevices[device];
		if (target.portIndex != -1)
			UnassignDevice(target.portIndex);
		if (target.handle >= 0)
		{
			target.portIndex = portIndex;
			s_gamePads[portIndex].device = device;
			sub_1423BBAB0(portIndex);
		}
	}
}

// 1423BBCF0
void sub_1423BBCF0()
{
	int assigned = 8;
	for (int port = 0; port < 2; ++port)
	{
		GamePad &pad = s_gamePads[port];
		if (pad.device != 8 && s_gamePadDevices[pad.device].handle >= 0)
			continue;
		pad.device = 8;
		for (int device = 0; device < 8; ++device)
		{
			if (s_gamePadDevices[device].handle >= 0 && s_gamePadDevices[device].portIndex == -1)
			{
				sub_1423BBC00(port, device);
				assigned = device;
				break;
			}
		}
	}
	if (assigned != 8 && splitscreen_playerCount && Dvar_GetInt(splitscreen_playerCount) > 1
	    && s_gamePads[1].device == 8)
		sub_1423BBC00(1, assigned);
}

// 1423BBDD0. Discover up to four devices from each input provider.
void sub_1423BBDD0()
{
	if (!Dvar_GetBool(unk_1493317F0))
		return;
	for (int i = 0; i < 4; ++i)
	{
		XINPUT_STATE state;
		if (XInputGetState(i, &state) == 0)
			s_gamePadDevices[i].handle = i;
		else
			s_gamePadDevices[i] = {-1, -1};
	}
	for (int i = 4; i < 8; ++i)
	{
		int handle = s_gamePadDevices[i].handle;
		if (handle == -1)
		{
			handle = scePadOpen(i - 3, 0, 0, nullptr);
			if (handle < 0)
				continue;
		}
		ScePadData data;
		if (scePadReadState(handle, &data) < 0 || !data.connected)
		{
			s_gamePadDevices[i] = {-1, -1};
			scePadClose(handle);
		}
		else
			s_gamePadDevices[i].handle = handle;
	}
}

// 1423BBF10
void sub_1423BBF10()
{
	for (int i = 0; i < 2; ++i)
		sub_1423BB9A0(i);
	for (int i = 0; i < 8; ++i)
	{
		if (i >= 4 && s_gamePadDevices[i].handle >= 0)
			scePadClose(s_gamePadDevices[i].handle);
		s_gamePadDevices[i] = {-1, -1};
	}
	sub_1423BBDD0();
	sub_1423BBCF0();
	NotifyControllerModels();
}

// 1423BBFB0
void sub_1423BBFB0()
{
	sub_1423BBDD0();
	sub_1423BBCF0();
	NotifyControllerModels();
}
