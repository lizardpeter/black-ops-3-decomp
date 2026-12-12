// game/g_cmds.cpp, enhanced: menu responses that end or restart the match are taken only from the host's own players,
// and the precached form can no longer index past the server's name caches.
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

// SV_IsLocalClient, as the PS4 has it: the client's connection address is local (loopback or a bot), which is how a
// player-hosted game's own players are connected. Anything not a client slot is not local.
static bool SV_IsLocalClient(int clientNum)
{
	if (clientNum < 0 || clientNum >= MAX_CLIENTS || !unk_148F8CD98)
		return false;
	const unsigned char *client = unk_148F8CD98 + (size_t)clientNum * CLIENT_T_SIZE;
	return (*(const unsigned int *)(client + CLIENT_REMOTE_ADDRESS_TYPE) & ~2u) == 0;
}

// P0042 (B0086): the responses scripts end or restart the match on are accepted only from the host's own players;
// in a campaign, where co-op level transitions send them, 'endgame' and 'endround' stay open to everyone (as T7 Patch
// keeps them).
static bool MenuResponse_Allowed(const gentity_t *ent, const char *response)
{
	const bool endGame = !I_stricmp(response, "endgame") || !I_stricmp(response, "endround");
	const bool hostOnly = endGame || !I_stricmp(response, "killserverpc") || !I_stricmp(response, "restart_level_zm");
	if (!hostOnly || SV_IsLocalClient(ent->number))
		return true;
	const int mode = (int)((unsigned int)com_sessionModeState << 28) >> 28;
	return endGame && mode == MODE_CAMPAIGN;
}

// 141A49130  game/g_cmds.cpp
// P0042 (B0086): a response that ends or restarts the match from anyone but the host's own players is dropped before
// the original's check. That check only asks whether this machine hosts the game lobby, which on a player-hosted game
// is true whoever sends the response, so any client could end the match. Everything else is the original's,
// including its ban when the machine is not hosting.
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
	if (!MenuResponse_Allowed(ent, response))
		return;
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
// P0043 (B0087) and P0042 (B0086): the menu index must be 0..0x40 and the response index 0..0x100 (the server caches'
// sizes, as the PS4's BG_Cache lookups assert), or the command is dropped instead of reading a name from past the
// cache; and the resolved response then goes through the same host-only check as the plain form. The plain form's
// machine-wide check is not added: the game's own quit path sends 'endround' this way, and an offline game may not
// have that lobby state, so the host could no longer end its own match. Otherwise the original's.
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
		if (index < 0 || index > BG_CACHE_SCRIPT_MENUS)
			return;
		if (index != 0)
			menu = unk_14E46E990 + (int64_t)index * BG_CACHE_ENTRY_SIZE;
		SV_Cmd_ArgvBuffer(3, response, MENU_STRING_SIZE);
		int responseIndex = atoi(response);
		if (responseIndex < 0 || responseIndex > BG_CACHE_EVENT_STRINGS)
			return;
		if (responseIndex != 0)
			responsePtr = unk_14E784B90 + (int64_t)responseIndex * BG_CACHE_ENTRY_SIZE;
	}
	if (!MenuResponse_Allowed(ent, responsePtr))
		return;
	MenuResponse_Notify(ent, responsePtr, menu, false);
}
