// win32/win_gamepad.cpp (reconstructed): the PC gamepads. The PS4 build has the same functions in
// orbis/orbis_gamepad.cpp (GPad_*), which give the names; the PC GamePad entry is its own (0x70 bytes, XInput or a
// DualShock through libScePad).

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
	char unknown008[0x50];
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
