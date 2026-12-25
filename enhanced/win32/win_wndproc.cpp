// B0119 (P0104): the game keeps its priority when its window loses the focus. The original goes to Windows' idle class, where
// anything else that is busy takes the processor from it: a game loading in the background, or beside another monitor's
// work, crawls. The rest of the window's procedure is the reconstruction's (include/win32/win_wndproc_bodies.h).
#include <windows.h>

#include "win32/win_wndproc.h"

#include <t7_redirect.h>

T7_REDIRECT("?sub_1423F3CE0@@YA_JPEAUHWND__@@I_K_J@Z");

void Sys_FocusChanged(bool)
{
}
