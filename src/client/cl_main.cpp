// Client main: dvar registration. Path from the PS4 symbols (client/cl_main.cpp); docs/builds.md.

#include "universal/dvar.h"
#include "client/client.h"
#include "qcommon/cmd.h"
#include "qcommon/msg.h"
#include "win32/win_net.h"

#define T7_SOURCE "client/cl_main.cpp"
#include <t7_static.h>

// 141405E50  client/cl_main.cpp
// Registers the client's input and connection dvars, after 141410080's. All take flags 0 or session-only flags:
// none is archived; the PC options file (config.ini) saves the ones the settings menu shows (MouseSensitivity ->
// m_mouseSensitivity, MouseVerticalSensitivity -> m_pitch, ...).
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
	m_mouseSensitivity = Dvar_RegisterFloat(0x247B172F, "", 2.0f, 0.1f, 30.0f, 0x0, "", false);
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

bool CL_DispatchConnectionlessPacket(int localClientNum, netadr_t from, msg_t *msg);  // 1413F7750

// 1413F8DD0  client/cl_main.cpp
// A connectionless packet for this client: the long after the header, then one line of text (at most 1023
// characters; a newline ends it, 0x92 becomes an apostrophe and '%' a dot) tokenized as a command and handed with
// the sender to CL_DispatchConnectionlessPacket, whose answer is returned. Who may send which command is the
// dispatcher's to check (B0089).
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
	bool handled = CL_DispatchConnectionlessPacket(localClientNum, from, msg);
	Cmd_EndTokenizedString(t_tlsData->cmdArgs);
	return handled;
}
