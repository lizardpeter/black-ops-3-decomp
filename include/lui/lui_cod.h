// LUI/LUI_CoD.h (reconstructed: only what reconstructed code uses so far). RootData and the LUI_CoD.cpp globals are
// Treyarch's definitions from the PS4 symbol builds; the PC RootData is the same 0xB0 bytes (s_rootData's stride,
// initialScreenShown at +0xAD).
#pragma once

typedef float LUIMatrix[4][4];

struct RootData
{
	LUIMatrix projectionMatrix;
	LUIMatrix inverseProjectionMatrix;
	unsigned int viewParmIndex;
	int lastSystemUpdateTime;
	int lastGameUpdateTime;
	char name[32];
	bool inUse;
	bool initialScreenShown;
};
static_assert(sizeof(RootData) == 0xB0, "RootData");
static_assert(__builtin_offsetof(RootData, initialScreenShown) == 0xAD, "RootData::initialScreenShown");

extern RootData s_rootData[];           // 1585DFD60, one per controller
extern RootData s_fullscreenRootData;   // 1585DFED0
extern bool s_luaInFrontend;            // 143112ECB
extern int s_uiScreen;                  // 1585C9058
// The PS4 compiler split the static s_messageDialoglInfoMode into pieces; .2, the model UI_CoD_SetInitialMenu
// notifies, is this one (15993E7CC).
extern unsigned short s_messageDialoglInfoMode_2;

void UI_SetActiveMenu(int localClientNum, int menu);

struct lua_State;
extern lua_State *UI_luaVM;  // 149AD3B28: the UI's VM

struct scoreboardLine_s
{
	unsigned short model;
	unsigned short team;
	unsigned short clientNum;
	unsigned short clientNumScoreInfoUpdated;
	unsigned short ping;
	unsigned short currentStreak;
	unsigned short heroState;
	unsigned short heroProgress;
};

// The PS4's scoreboardTeam_s with two more models a line
struct scoreboardTeam_s
{
	unsigned short count;
	unsigned short numAlive;
	unsigned short shoutcasterListenInActive;
	bool scoreboardFlipped;
	scoreboardLine_s line[18];
};
static_assert(sizeof(scoreboardTeam_s) == 0x128, "scoreboardTeam_s");

extern scoreboardTeam_s sharedUiInfo_scoreboardTeam[3];  // 1490FC14C: the PS4's sharedUiInfo.scoreboardTeam

void sub_14202B490();
