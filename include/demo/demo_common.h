// demo/demo_common.h (reconstructed): the demo (theater) globals. demoMain and its state are Treyarch's names from
// the PS4 symbol builds; the PC's state and playbackMode sit at the PS4's offsets 0x98 and 0x9C (demo at 1494B2D30).
#pragma once

enum demoState_t
{
	DEMO_STATE_PLAYING = 2,  // the one value the reconstructed code compares with
};

struct demoMain
{
	char unknown000[0x98];
	int state;  // demoState_t
	bool playbackMode;
};

extern demoMain demo;
