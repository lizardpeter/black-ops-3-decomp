#pragma once

#include <windows.h>

// The size the first monitor's panel is made for (Windows' preferred mode for it); false when Windows doesn't say.
bool Sys_NativeSize(int *width, int *height);
