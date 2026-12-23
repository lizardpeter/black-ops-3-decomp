// The enhanced build's own items in the options menus (enhanced/ui/enhanced_options.cpp, docs/menus.md).
#pragma once

struct lua_State;

// Makes the options pages the UI loads from now on include them: call it on the UI's VM once ui.uieditor.datasources is
// loaded and before the menus are.
void UI_InstallEnhancedOptions(lua_State *s);
