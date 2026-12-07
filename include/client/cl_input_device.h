// client/cl_input_device.h (reconstructed): the input device switch (keyboard and mouse vs. gamepad), per controller.
// Names unknown.
#pragma once

struct InputDeviceState
{
	int controllerIndex;  // the controller this entry is for, when it is in use
	int localClientNum;
	int localClientNum2;
	int unknown0C;
	int unknown10;
	int lastDevice;      // 1 = keyboard and mouse
	int lastDeviceTime;  // Sys_Milliseconds of the last switch
	int unknown1C;
	int unknown20;
};
static_assert(sizeof(InputDeviceState) == 0x24, "InputDeviceState");

extern InputDeviceState cl_inputDevice[];
extern int cl_inputDeviceController;  // the controller index keyboard and mouse input belongs to
