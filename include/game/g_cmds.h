// game/g_cmds.h: server-side client commands, as the Store build has them (the menu-response pair).
#pragma once

#include <stdint.h>

// gentity_t: only its entity number (s.number, +0) is used here; for a client's entity it is the client number
struct gentity_t
{
	int number;
};

// CmdArgs (sv_cmd_args), as the PS4 lays it out; only the argument stack is used here
struct CmdArgs
{
	int nesting;               // 0x00
	int localClientNum[8];     // 0x04
	int controllerIndex[8];    // 0x24
	int argshift[8];           // 0x44
	int argc[8];               // 0x64
	const char **argv[8];      // 0x88
};
static_assert(__builtin_offsetof(CmdArgs, argc) == 0x64, "argc");
static_assert(__builtin_offsetof(CmdArgs, argv) == 0x88, "argv");

// VariableValue: one script VM value (the parameter stack holds these)
struct VariableValue
{
	unsigned int u;            // 0x00: here, a script string
	int type;                  // 0x08: 2 = string
};

enum
{
	MENU_STRING_SIZE = 0x400,
	BG_CACHE_ENTRY_SIZE = 0x408,  // one cached name, 0x400 chars and its hash / refcount
	BG_CACHE_SCRIPT_MENUS = 0x40, // PS4 numItems: valid indexes 0..0x40 (0 = none)
	BG_CACHE_EVENT_STRINGS = 0x100,
	VAR_STRING = 2,
	MAX_CLIENTS = 18,
	CLIENT_T_SIZE = 0xE5170,
	CLIENT_REMOTE_ADDRESS_TYPE = 0x34, // client_t.header.netchan.remoteAddress.type
	MODE_CAMPAIGN = 2,
};

extern CmdArgs sv_cmd_args;
extern int sv_serverId_value;
extern int primaryLocalClient;
extern char unk_14E46E990[];             // server script-menu name cache
extern char unk_14E784B90[];             // server event-string name cache
extern VariableValue *unk_143F66B70;     // script parameter stack top
extern uint64_t unk_14827DF00;           // the menuresponse script callback
extern int unk_14BF6C0F8;                // lobby-host state (machine-wide host check)
extern int unk_14BF6C148;
extern unsigned char *unk_148F8CD98;     // svs.clients
extern int com_sessionModeState;         // low 4 bits, sign-extended: eModes

extern "C" int atoi(const char *s);
int I_stricmp(const char *s0, const char *s1);
const char *va(const char *format, ...);
void Cbuf_AddText(int localClientNum, const char *text);
void SpawnSystem_Cmd_User_BadSpawn(gentity_t *ent);
void IncInParam(int inst);
unsigned int SL_GetStringOfSize(const char *str, unsigned int user, unsigned int len);
void Scr_AddString(int inst, const char *value);
unsigned int sub_1413907F0(int inst, int entnum, uint64_t function, int params, int localClientNum);
void ScrVar_ReleaseVariable(int inst, unsigned int id);

void Cmd_MenuResponse_f(gentity_t *ent);
void Cmd_MenuResponse_Precached_f(gentity_t *ent);
