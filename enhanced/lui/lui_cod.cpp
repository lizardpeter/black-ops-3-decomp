// P0090: where the enhanced build puts its own items in the options menus (enhanced/ui/enhanced_options.cpp).
//
// UI_CoD_Init calls this function each time it has made the UI's Lua VM and loaded the scripts that define the data
// sources, and before it loads the menus, which define the options pages. What the original does here (the
// scoreboard's models) stays as it is and comes first.
#include "lui/scoreboard_models_inline.h"
#include "ui/enhanced_options.h"

void sub_14202B490()
{
	scoreboard_models::Init();
	UI_InstallEnhancedOptions(UI_luaVM);
}
