# runtime/loader/xinput_stubs.s: XINPUT9_1_0.dll's exports, each a jump through its slot to the system DLL's
# function (filled by LoadSystemXInput), so every argument passes through untouched whatever the signature.
	.text
	.globl XInputGetCapabilities
XInputGetCapabilities: jmpq *xinput_slots+0(%rip)
	.globl XInputGetDSoundAudioDeviceGuids
XInputGetDSoundAudioDeviceGuids: jmpq *xinput_slots+8(%rip)
	.globl XInputGetState
XInputGetState: jmpq *xinput_slots+16(%rip)
	.globl XInputSetState
XInputSetState: jmpq *xinput_slots+24(%rip)
