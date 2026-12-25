// The developer console: opening it and running what is typed. The rest of it (drawing, keys, completion) is the exe's.
// Path and names from the PS4 builds' symbols.

#include "client/cl_console.h"

#include <string.h>

#include "game/g_cmds.h"
#include "qcommon/common.h"

enum { KEYCATCH_CONSOLE = 1 };

// 1413DF2A0  client/cl_console.cpp:286
// The PS4's opens in any case. This one only with a mod loaded; without, it closes.
void Con_ToggleConsole()
{
	sub_1413E6130();
	memset(g_consoleField.buffer, 0, sizeof(g_consoleField.buffer));
	g_consoleField.drawWidth = 256;
	g_consoleField.cursor = 0;
	g_consoleField.scroll = 0;
	g_consoleField.unknown11C = 0;
	g_consoleField.unknown120 = 0;
	if (conDrawInputGlob.matchIndex >= 0 && conDrawInputGlob.autoCompleteChoice[0])
	{
		conDrawInputGlob.matchIndex = -1;
		conDrawInputGlob.autoCompleteChoice[0] = 0;
	}
	g_consoleField.charHeight = 18.0f;
	g_consoleField.widthInPixels = g_console_field_width;
	g_consoleField.fixedSize = 1;
	g_consoleField.maxChars = 0;
	con_outputVisible = false;
	if (!byte_158A58664[0])
	{
		clientUIActives[0].keyCatchers &= ~KEYCATCH_CONSOLE;
		clientUIActives[1].keyCatchers &= ~KEYCATCH_CONSOLE;
		return;
	}
	clientUIActives[0].keyCatchers ^= KEYCATCH_CONSOLE;
	clientUIActives[1].keyCatchers ^= KEYCATCH_CONSOLE;
}

// 1413E6580  client/cl_console.cpp
// Runs what was typed (Console_Key, and the text events of Com_EventLoop) line by line, limited to the console's list.
void sub_1413E6580(int localClientNum, const char *text)
{
	sub_1413E6130();
	int size = 0;
	for (const char *at = text; *at; at++)
		size++;
	int done = 0;
	do
	{
		char line[4096];
		done = sub_1413E63A0(text, done, size, line);
		Cbuf_AddText(localClientNum, line);
		Cbuf_AddText(localClientNum, "\n");
	} while (done < size);
}
