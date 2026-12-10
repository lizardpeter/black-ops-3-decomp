// win32/win_gamepad.cpp (reconstructed): the PC gamepads. The PS4 build has the same functions in
// orbis/orbis_gamepad.cpp (GPad_*), which give the names; the PC GamePad entry is its own (0x70 bytes, XInput or a
// DualShock through libScePad).

#include "qcommon/com_clients.h"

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
	char unknown008[0x48];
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
};

int Settings_GetInt(ProfileSetting setting, int controllerIndex);  // 14171E710
extern GamePadDevice s_gamePadDevices[8];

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
