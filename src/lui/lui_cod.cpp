// LUI/LUI_CoD.cpp (the PS4 symbol builds' source file for UI_CoD_Init)
#include "lui/scoreboard_models_inline.h"

// 14202B490  LUI/LUI_CoD.cpp
// The scoreboard part of UI_CoD_Init, inline in the PS4 builds' and a function of its own here. UI_CoD_Init calls it
// each time the UI starts, after the UI's data sources are loaded and before the menus are.
void sub_14202B490()
{
	scoreboard_models::Init();
}
