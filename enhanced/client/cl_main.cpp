// P0011: CL_RegisterDvars registers m_mouseSensitivity in MW2019 units (see enhanced/client/cl_input.cpp).
// P0049: CL_ConnectionlessPacket passes the stats commands on only from the client's server.

#include "universal/dvar.h"
#include "client/client.h"
#include "qcommon/cmd.h"
#include "qcommon/msg.h"
#include "win32/win_net.h"

#define T7_SOURCE "client/cl_main.cpp"
#include <t7_static.h>

// The original registrations, with m_mouseSensitivity in MW2019 units.
void CL_RegisterDvars()
{
	CL_Project_RegisterDvars();
	m_pitch = Dvar_RegisterFloat(0x48063E85, "", 0.022f, -1.0f, 1.0f, 0x0, "", false);
	m_yaw = Dvar_RegisterFloat(0xF7BDFE42, "", 0.022f, -1.0f, 1.0f, 0x0, "", false);
	m_forward = Dvar_RegisterFloat(0x431D5220, "", 0.25f, -1.0f, 1.0f, 0x0, "", false);
	m_side = Dvar_RegisterFloat(0x058BEAA0, "", 0.25f, -1.0f, 1.0f, 0x0, "", false);
	m_filter = Dvar_RegisterBool(0xE1BDECFF, "", false, 0x0, "", false);
	m_mouseFilter = Dvar_RegisterFloat(0x95476D28, "", 0.0f, 0.0f, 10.0f, 0x0, "", false);
	m_mouseAcceleration = Dvar_RegisterFloat(0xA87F084A, "", 0.0f, 0.0f, 1.0f, 0x0, "", false);
	m_mouseSensitivity = Dvar_RegisterFloat(0x247B172F, "", 1.5f, 0.01f, 100.0f, 0x0, "", false);  // P0011: MW2019 units
	Dvar_RegisterFloat(0xFA89035C, "", 0.0f, 0.0f, 100.0f, 0x0, "", false);  // cl_mouseAccel
	cl_freelook = Dvar_RegisterBool(0xA30619D8, "", true, 0x0, "", false);
	Dvar_RegisterString(0xBD8A89B8, "", "", 0x20, "", false);  // cl_motdString
	cl_ingame = Dvar_RegisterBool(0xD9428E7C, "", false, 0x20, "", false);
	cl_userTestBuild = Dvar_RegisterBool(0xB756FDBE, "", false, 0x100, "", false);
	Dvar_RegisterInt(0x703D51B4, "", 0, 0, 3, 0x0, "", false);  // mortarStrikesLeft
	player_name = Dvar_RegisterString(0xE2075DD8, "", "Unknown Soldier", 0x20, "", false);
	Dvar_RegisterBool(0x91CD4E52, "", false, 0x0, "", false);  // systemlink
	cl_voice = Dvar_RegisterBool(0xA55D0A3B, "", true, 0x0, "", false);
	maxVoicePacketsPerFrame = Dvar_RegisterInt(0x40714298, "", 10, 0, 500, 0x0, "", false);
	cl_timeout = Dvar_RegisterFloat(0xF5FB9F58, "", 20.0f, 0.0f, 3600.0f, 0x0, "", false);
	cl_connectTimeout = Dvar_RegisterFloat(0x201D7CBC, "", 120.0f, 0.0f, 3600.0f, 0x0, "", false);
	cl_connectionAttempts = Dvar_RegisterInt(0xDBE2D1E9, "", 40, 0, 2147483647, 0x0, "", false);
	Dvar_RegisterBool(0x59BEE1FA, "", false, 0x0, "", false);  // doublescreen
	splitscreen = Dvar_RegisterBool(0x2016892B, "", false, 0x0, "", false);
	splitscreen_playerCount = Dvar_RegisterInt(0xE84000BE, "", 1, 1, 2, 0x0, "", false);
	splitscreen_horizontal = Dvar_RegisterBool(0x2FAFEC8A, "", false, 0x10, "", false);
	Dvar_RegisterFloat(0xE7BC727D, "", 0.25f, 0.0f, 10.0f, 0x1000, "", false);  // cl_profileWriteLimiter
	cl_disableHeroRenders = Dvar_RegisterBool(0xF6E7B260, "", true, 0x0, "", false);
}

// 1413F7750, declared with the address by pointer: Win64 passes a 16-byte struct by reference to a copy the caller
// makes, and that copy must be 16-byte aligned. The game's MSVC code relies on it (movaps from the copy at
// 1413F8BDA); clang aligns its copy only to alignof(netadr_t), 4, which faulted in the game. So the copy is made here,
// aligned, and passed as the pointer the ABI passes anyway.
bool CL_DispatchConnectionlessPacket(int localClientNum, const netadr_t *from, msg_t *msg);

// clientConnections (0x1440A9288): a pointer to the local clients' connections, 0x25378 bytes each; the server the
// client is connected to is at 0x10
extern unsigned char *clientConnections;
enum { CLIENT_CONNECTION_SIZE = 0x25378, CLIENT_CONNECTION_SERVER_ADDRESS = 0x10 };

// The sender is the server: the same address type and net id (4 matches any), and for an IP address the same IP and
// port; a bot or loopback address is told apart by its port.
static bool CL_IsFromServer(const netadr_t *from, const netadr_t *server)
{
	if (from->type != server->type)
		return false;
	if (from->type == NA_BOT || from->type == NA_LOOPBACK)
		return from->port == server->port;
	if (from->localNetID != server->localNetID && from->localNetID != 4 && server->localNetID != 4)
		return false;
	if (from->type == NA_RAWIP || from->type == NA_IP)
		return from->port == server->port && from->ip[0] == server->ip[0] && from->ip[1] == server->ip[1] &&
		       from->ip[2] == server->ip[2] && from->ip[3] == server->ip[3];
	return true;
}

static bool CL_IsStatsCommand(const char *cmd)
{
	static const char *const names[] = { "requeststats", "statresponse" };
	for (const char *name : names) {
		int i = 0;
		for (;; ++i) {
			char a = cmd[i], b = name[i];
			if (a >= 'A' && a <= 'Z')
				a = (char)(a + 0x20);
			if (a != b)
				break;
			if (a == '\0')
				return true;
		}
	}
	return false;
}

// 1413F8DD0  client/cl_main.cpp
// P0049 (B0089): 'requeststats' and 'statresponse' are passed to the dispatcher only when they come from the server
// this client is connected to. The dispatcher acts on both whoever sends them: the first puts a connected client,
// in game too, back to sending its stats (nothing in this build sends it), the second makes the sender the stats
// netchan's address. Anything else, and these from the server, is handled as the original does.
bool CL_ConnectionlessPacket(int localClientNum, netadr_t from, msg_t *msg)
{
	msg->overflowed = 0;
	msg->readcount = 0;
	msg->bit = 0;
	MSG_ReadLong(msg);
	char line[1024];
	int cursize = msg->cursize, splitSize = msg->splitSize;
	for (unsigned int n = 0;; ++n) {
		char c;
		int at = msg->readcount;
		if (at < splitSize + cursize) {
			c = at < cursize ? (char)msg->data[at] : (char)msg->splitData[at - cursize];
			msg->readcount = at + 1;
		} else {
			msg->overflowed = 1;
			c = '\0';
		}
		if (c == '\n')
			c = '\0';
		if (n < sizeof(line))
			line[n] = c == (char)0x92 ? '\'' : c == '%' ? '.' : c;
		if (c == '\0')
			break;
	}
	line[sizeof(line) - 1] = '\0';
	CmdArgs *args = t_tlsData->cmdArgs;
	sub_142205D10(-1, 0, line, CMD_MAX_ARGV_POOL - args->totalUsedArgvPool, false, args);
	bool handled = false;
	const char *cmd = args->argc[args->nesting] > 0 ? args->argv[args->nesting][0] : "";
	const netadr_t *server = (const netadr_t *)(clientConnections + (long long)localClientNum * CLIENT_CONNECTION_SIZE +
	                                            CLIENT_CONNECTION_SERVER_ADDRESS);
	if (!CL_IsStatsCommand(cmd) || CL_IsFromServer(&from, server)) {
		alignas(16) netadr_t copy = from;
		handled = CL_DispatchConnectionlessPacket(localClientNum, &copy, msg);
	}
	Cmd_EndTokenizedString(t_tlsData->cmdArgs);
	return handled;
}
