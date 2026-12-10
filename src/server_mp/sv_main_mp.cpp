// server_mp/sv_main_mp.cpp (reconstructed): the server frame. Names and path from the PS4 symbol builds.
#include "qcommon/common.h"
#include "universal/dvar.h"

// 142327390  server_mp/sv_main_mp.cpp
// The same body as PS4 SV_Frame(int); Com_Frame has a copy of it inline for its self-tick branch (msec -1).
int SV_Frame(int msec)
{
	if (!msec)
		sv_allowSelfTick = 0;
	if (sv_killServer)
	{
		sv_allowSelfTick = 0;
		const char *reason = sv_killReason;
		if (!reason || !*reason)
			reason = "EXE_SERVERKILLED";
		s_runningUILevel = 1;
		Com_Shutdown(reason);
		sv_killServer = 0;
		sv_killReason = nullptr;
		return msec;
	}
	if (Dvar_GetBool(sv_running))
	{
		if (sub_142325D00())
			SV_WaitServer();
		else
			SV_FrameInternal(msec);
	}
	return msec;
}
