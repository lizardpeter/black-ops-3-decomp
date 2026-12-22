// win32/win_wndproc.h (reconstructed): the game window's procedure, and what only it touches. File name descriptive.
#pragma once

#include <vcruntime_statics.h>
#include <winuser.h>

struct dvar_t;

long long sub_1423F3CE0(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

enum SysEventType
{
	SE_KEY = 1,
	SE_CHAR = 2,
};
enum
{
	K_MWHEELDOWN = 0xCD,
	K_MWHEELUP = 0xCE,
};
void Sys_QueEvent(int time, int type, int value, int value2, int value3, int ptrLength, void *ptr);  // 1423BF210
char sub_1423F3C00(LPARAM lParam, WPARAM virtualKey);  // the game's key for a Windows key message, 0 for none
void sub_1423BDAE0(int active);                        // the mouse is let go of, or taken again
void sub_1423BD2E0(unsigned int buttons);              // which mouse buttons are down
void Cbuf_InsertText(int localClientNum, const char *text);  // 142204AB0
[[noreturn]] void sub_142219A10();                     // quits at once
extern const dvar_t *cl_paused;
extern UINT unk_159B818F8;         // the message old mouse drivers send for the wheel
extern bool unk_15A3F81F0;
extern bool unk_1548A646F;         // set: losing the focus doesn't end fullscreen
extern int unk_1440E38F8;          // 9: Alt+F4 and Alt+Enter do nothing
extern int unk_149BBCB98;          // a size the window can have without r_mode following
extern int unk_149BBCB9C;
extern const dvar_t *unk_1486BF2E0;  // int: where the window is
extern const dvar_t *unk_1486BEF80;
extern HCURSOR unk_15A3F7DE0;      // the arrow, loaded on first use, and the guard of that
extern int unk_15A3F7DE8;
extern HCURSOR unk_15A3F81F8[2];   // the game's own cursors, loaded on first use
extern int unk_149059E0C;          // which one
