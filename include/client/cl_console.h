// client/cl_console.h (reconstructed: only what reconstructed code uses so far)
#pragma once

#include "universal/dvar.h"

// A line of text being typed. Member names from the PS4 builds where the use is the same.
struct field_t
{
	int cursor;
	int scroll;
	int drawWidth;
	int maxChars;
	int widthInPixels;
	float charHeight;
	int fixedSize;
	char buffer[256];
	short unknown11C;
	long long unknown120;
};
static_assert(sizeof(field_t) == 0x128 && __builtin_offsetof(field_t, buffer) == 0x1C &&
                  __builtin_offsetof(field_t, unknown120) == 0x120,
              "field_t");

// The completion of what is typed (PS4: conDrawInputGlob); only its start is known here.
struct ConDrawInputGlob
{
	char autoCompleteChoice[64];
	int matchIndex;
};
static_assert(__builtin_offsetof(ConDrawInputGlob, matchIndex) == 0x40, "ConDrawInputGlob");

// A command the console knows (PS4: cmd_function_s)
struct cmd_function_t
{
	cmd_function_t *next;
	const char *name;
	const char *autoCompleteDir;
	const char *autoCompleteExt;
	void (*function)();
	bool allowed;  // on the list of what the console may run and complete (sub_1413E6130)
};
static_assert(__builtin_offsetof(cmd_function_t, function) == 0x20 && __builtin_offsetof(cmd_function_t, allowed) == 0x28,
              "cmd_function_t");

extern field_t g_consoleField;             // 1440ABEB0
extern ConDrawInputGlob conDrawInputGlob;  // 14F2E0DD0
extern int g_console_field_width;          // 1430F7E74
extern bool con_outputVisible;             // 14F2F3F44: con.outputVisible, the output window is shown
extern cmd_function_t *cmd_functions;      // 158AE2B88
extern char byte_158A58664[];              // the mod that is loaded

// Which print channels each place shows, a bit for each of 256 (con_channelshow, con_channelhide); place 0 is the console
extern unsigned int con_channelFilters[][8];  // 14F3B0A90

// Marks the commands and dvars that are on the console's list (253 names and what con_restricted_list adds)
void sub_1413E6130();
// The next line of `text` from `start` on, each command in it behind "#dcr#": run it only if it is on the list
int sub_1413E63A0(const char *text, int start, int size, char *line);

void Con_ToggleConsole();
void sub_1413E6580(int localClientNum, const char *text);
