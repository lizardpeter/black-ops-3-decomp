// client_mp/client_mp.h (reconstructed): clientActive_t, the per-local-client game state, with Treyarch's field
// names from the PS4 symbol builds at their PC offsets. The PC header before snap is 0x20 bytes longer than the
// PS4 one (snap at 0x90, PS4 0x70), and the fields from cgameMaxPitchSpeed on are 0x778 bytes earlier than on the
// PS4 (0xBF48 there). Only the parts the reconstruction reads are laid out; each sits at its own offset.
#pragma once

#include "universal/playerstate.h"

struct clSnapshot_t
{
	int valid;
	int snapFlags;
	int serverTime;
	int physicsTime;
	int messageNum;
	int deltaNum;
	int ping;
	int cmdNum;
	playerState_s ps;  // continues past the part laid out
};

struct clientActive_t
{
	union
	{
		struct
		{
			char unknown000[0x90];
			clSnapshot_t snap;
		};
		struct
		{
			char unknown000_2[0xB7D0];
			float cgameMaxPitchSpeed;
			float cgameMaxYawSpeed;
		};
		struct
		{
			char unknown000_3[0xB8B8];
			unsigned int cgameExtraButton_bits[3];  // game_button_bits_t
			int cgamePredictedDataServerTime;
			float viewangles[3];
		};
	};
};
static_assert(__builtin_offsetof(clientActive_t, snap) + __builtin_offsetof(clSnapshot_t, ps) == 0xB0, "snap.ps");
static_assert(__builtin_offsetof(clientActive_t, cgameMaxPitchSpeed) == 0xB7D0, "cgameMaxPitchSpeed");
static_assert(__builtin_offsetof(clientActive_t, viewangles) == 0xB8C8, "viewangles");
