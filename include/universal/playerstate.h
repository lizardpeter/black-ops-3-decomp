// universal/playerstate.h (reconstructed): playerState_s, Treyarch's definition from the PS4 symbol builds, with
// the PC offsets the reconstruction uses. Every field below is at the PS4 offset up to linkFlags (0x6E0); the PC
// has 0x30 more bytes before animMovement (PS4 0x924), so the fields from there on are 0x30 later. The structure
// continues past meleeChargeEnt; only the part read here is laid out.
#pragma once

struct PlayerWeaponHandState
{
	int weaponTime;
	int weaponDelay;
	int weaponState;
	int weaponShotCount;
	char unknown10[0x0C];
};
static_assert(sizeof(PlayerWeaponHandState) == 0x1C, "PlayerWeaponHandState");

struct AnimMovement
{
	float startOrigin[3];
	float originErrorNormal[3];
	int timer;
	float originErrorDistance;
	float startYaw;
	float errorYaw;
	float timeScale;
	int targetFlags;
	int flags;
	int unknown34;
};
static_assert(sizeof(AnimMovement) == 0x38, "AnimMovement");

struct playerState_s
{
	int clientNum;
	int commandTime;
	int pm_type;
	int bobCycle;
	unsigned long long pm_flags;
	unsigned long long weapFlags;
	int otherFlags;
	int pm_time;
	char unknown028[0x2C];
	PlayerWeaponHandState handState[2];
	char unknown08C[0x234];
	unsigned long long weapon;  // union Weapon
	char unknown2C8[0x34];
	float fWeaponPosFrac;
	char unknown300[0x3E0];
	int linkFlags;
	char unknown6E4[0x270];
	AnimMovement animMovement;  // PS4 0x924
	char unknown98C[0x08];
	int meleeChargeDist;        // PS4 0x964
	int meleeChargeTime;
	int meleeChargeEnt;
};
static_assert(__builtin_offsetof(playerState_s, handState) == 0x54, "handState");
static_assert(__builtin_offsetof(playerState_s, weapon) == 0x2C0, "weapon");
static_assert(__builtin_offsetof(playerState_s, fWeaponPosFrac) == 0x2FC, "fWeaponPosFrac");
static_assert(__builtin_offsetof(playerState_s, linkFlags) == 0x6E0, "linkFlags");
static_assert(__builtin_offsetof(playerState_s, animMovement) == 0x954, "animMovement");
static_assert(__builtin_offsetof(playerState_s, meleeChargeDist) == 0x994, "meleeChargeDist");
static_assert(__builtin_offsetof(playerState_s, meleeChargeEnt) == 0x99C, "meleeChargeEnt");
