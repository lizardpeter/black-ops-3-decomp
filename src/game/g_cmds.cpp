// game/g_cmds.cpp (reconstructed): the menu-response client commands. Names from the PS4 symbol builds
// (records/names.tsv); the Store build inlines SV_Cmd_ArgvBuffer, I_stricmp and the BG cache lookups.
#include "game/g_cmds.h"

// SV_Cmd_ArgvBuffer, inlined: argument i of the current command into buf (I_strncpyz; "" past argc or for a null)
static void SV_Cmd_ArgvBuffer(int i, char *buf, int size)
{
	const int nesting = sv_cmd_args.nesting;
	const char *src = i < sv_cmd_args.argc[nesting] ? sv_cmd_args.argv[nesting][i] : "";
	if (!src)
	{
		buf[0] = 0;
		return;
	}
	for (int n = 0; n < size; ++n)
	{
		buf[n] = src[n];
		if (!src[n])
			return;
	}
	buf[size - 1] = 0;
}

static void CopyString(char *buf, const char *src, int size)
{
	for (int n = 0; n < size; ++n)
	{
		buf[n] = src[n];
		if (!src[n])
			return;
	}
	buf[size - 1] = 0;
}

// The response goes to the script as (response, menu name) on the menuresponse callback
static void MenuResponse_Notify(gentity_t *ent, const char *response, const char *menu, bool viaStringOfSize)
{
	if (viaStringOfSize)
	{
		IncInParam(0);
		unk_143F66B70->type = VAR_STRING;
		unsigned int len = 0;
		while (response[len])
			++len;
		unk_143F66B70->u = SL_GetStringOfSize(response, 0, len + 1);
	}
	else
		Scr_AddString(0, response);
	Scr_AddString(0, menu);
	unsigned int thread = sub_1413907F0(0, ent->number, unk_14827DF00, 2, primaryLocalClient);
	ScrVar_ReleaseVariable(0, thread);
}

// 141A49130  game/g_cmds.cpp
// "mr <server id> <menu index> <response>": a client answers a script menu. The Store build adds a check the PS4 beta
// lacks: 'killserverpc', 'endgame' and 'endround' only reach the script when this machine is hosting the game lobby
// (unk_14BF6C0F8, unk_14BF6C148), and the sender is banned otherwise. That check is machine-wide, not about the
// sender: on a player-hosted game it passes for every client, so any of them can end the match (records/bugs.tsv
// B0086). The ban message's client number is computed in the original from the entity's offset in g_entities,
// through an encoded pointer (unk_14A29BA30) decoded by an obfuscated state machine; for every gentity that is its own
// number, which is what this uses.
void Cmd_MenuResponse_f(gentity_t *ent)
{
	char response[MENU_STRING_SIZE];
	char menuBuffer[MENU_STRING_SIZE];
	char serverId[MENU_STRING_SIZE];
	const char *menu = menuBuffer;
	if (sv_cmd_args.argc[sv_cmd_args.nesting] != 4)
	{
		menuBuffer[0] = 0;
		CopyString(response, "bad", MENU_STRING_SIZE);
	}
	else
	{
		SV_Cmd_ArgvBuffer(1, serverId, MENU_STRING_SIZE);
		if (atoi(serverId) != sv_serverId_value)
			return;
		SV_Cmd_ArgvBuffer(2, menuBuffer, MENU_STRING_SIZE);
		unsigned int index = (unsigned int)atoi(menuBuffer);
		if (index < BG_CACHE_SCRIPT_MENUS)
			menu = unk_14E46E990 + (size_t)(int)index * BG_CACHE_ENTRY_SIZE;
		SV_Cmd_ArgvBuffer(3, response, MENU_STRING_SIZE);
	}
	if (!I_stricmp(response, "badspawn"))
	{
		SpawnSystem_Cmd_User_BadSpawn(ent);
		return;
	}
	if (!I_stricmp(response, "killserverpc") || !I_stricmp(response, "endgame") || !I_stricmp(response, "endround"))
	{
		if (unk_14BF6C0F8 == 0 || unk_14BF6C148 != 2)
		{
			Cbuf_AddText(primaryLocalClient, va("banClient %i\n", ent->number));
			return;
		}
	}
	MenuResponse_Notify(ent, response, menu, true);
}

// 141A4B200  game/g_cmds.cpp
// "mr" with the menu and the response as indexes into the server's name caches (0 meaning the text itself). Neither
// index is checked against the cache size (B0087), and no response is checked at all, so this path also skips the end-
// match check above (B0086).
void Cmd_MenuResponse_Precached_f(gentity_t *ent)
{
	char response[MENU_STRING_SIZE];
	char menuBuffer[MENU_STRING_SIZE];
	char serverId[MENU_STRING_SIZE];
	const char *menu = menuBuffer;
	const char *responsePtr = response;
	if (sv_cmd_args.argc[sv_cmd_args.nesting] != 4)
	{
		menuBuffer[0] = 0;
		CopyString(response, "bad", MENU_STRING_SIZE);
	}
	else
	{
		SV_Cmd_ArgvBuffer(1, serverId, MENU_STRING_SIZE);
		if (atoi(serverId) != sv_serverId_value)
			return;
		SV_Cmd_ArgvBuffer(2, menuBuffer, MENU_STRING_SIZE);
		int index = atoi(menuBuffer);
		if (index != 0)
			menu = unk_14E46E990 + (int64_t)index * BG_CACHE_ENTRY_SIZE;
		SV_Cmd_ArgvBuffer(3, response, MENU_STRING_SIZE);
		int responseIndex = atoi(response);
		if (responseIndex != 0)
			responsePtr = unk_14E784B90 + (int64_t)responseIndex * BG_CACHE_ENTRY_SIZE;
	}
	MenuResponse_Notify(ent, responsePtr, menu, false);
}
