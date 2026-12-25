// P0101: the developer console (docs/console.md).
//
// The Store build has the whole console, but it opens only with a mod loaded, and this build has no mods. What is typed
// runs only when it is on a list of 253 names, and completion knows only those. Here ~ always opens it, everything typed
// runs, and completion offers every command and every dvar with a known name (enhanced/universal/dvar.cpp).
//
// The first time it opens, the channel "info" is shown: the answers of status, cmdlist, "Unknown command" and the like
// go there, and the original hides it. con_channelhide info hides it again.
//
// The list itself stays as it was for what else is held to it: remote commands (rcon) and files run with `exec`.
// Cheat-protected and read-only dvars refuse a change as before.

#include "client/cl_console.h"

#include <string.h>

#include "game/g_cmds.h"
#include "qcommon/common.h"

enum { KEYCATCH_CONSOLE = 1, CHANNEL_INFO = 9 };

static bool s_opened;

// What completion offers of the commands. sub_1413E6130 takes this back to the list whenever a listed run needs it.
static void OfferEveryCommand()
{
	for (cmd_function_t *command = cmd_functions; command; command = command->next)
		command->allowed = true;
}

void Con_ToggleConsole()
{
	OfferEveryCommand();
	if (!s_opened)
		con_channelFilters[0][0] |= 1u << CHANNEL_INFO;
	s_opened = true;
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
	clientUIActives[0].keyCatchers ^= KEYCATCH_CONSOLE;
	clientUIActives[1].keyCatchers ^= KEYCATCH_CONSOLE;
}

void sub_1413E6580(int localClientNum, const char *text)
{
	OfferEveryCommand();  // also those added since the console was opened
	Cbuf_AddText(localClientNum, text);
	Cbuf_AddText(localClientNum, "\n");
}
