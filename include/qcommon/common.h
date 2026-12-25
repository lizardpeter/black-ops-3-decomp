// qcommon/common.h (reconstructed: what Com_Frame uses). Names marked "unknown" are descriptive.
#pragma once

#include "demo/demo_common.h"

struct dvar_t;
struct ScopedCriticalSection;

// A running window of the last 32 frame times, in milliseconds (QueryPerformanceCounter ticks times
// com_msecPerTick): times[index] is replaced each frame, total keeps their sum. Names unknown.
struct FrameTimeHistory
{
	float times[32];
	float total;
	int index;
};

// Deferred calls the main thread makes at the top of the frame for up to 10 ms (159B40D30, stride 0x18). Name unknown.
struct DeferredCall
{
	bool pending;
	void (*function)(void *argument);
	void *argument;
};

// connstate_t and clientUIActive_t: Treyarch's definitions from the PS4 symbol builds (docs/builds.md). The PC
// element is larger (0x1078); the fields past migrationState are not used here.
enum connstate_t
{
	CA_DISCONNECTED = 0,
	CA_CINEMATIC = 1,
	CA_UICINEMATIC = 2,
	CA_LOGO = 3,
	CA_CONNECTING = 4,
	CA_CHALLENGING = 5,
	CA_CONFIRMLOADING = 6,
	CA_CONNECTED = 7,
	CA_SENDINGDATA = 8,
	CA_LOADING = 9,
	CA_PRIMED = 10,
	CA_ACTIVE = 11,
};

// clientUIActives (1440E38F0, one per local client): the game tests flags as a byte at +0 and reads
// connectionState at +8, as in the PS4 layout.
struct clientUIActive_t
{
	int flags;
	int keyCatchers;
	connstate_t connectionState;
	int nextScrollTime;
	int migrationState;
	char unknown014[0x1064];
};
static_assert(sizeof(clientUIActive_t) == 0x1078, "clientUIActive_t");
extern clientUIActive_t clientUIActives[2];
enum                                // keyCatchers: who takes the keys and characters
{
	KEYCATCH_CONSOLE = 0x1,
	KEYCATCH_LUI = 0x8,
	KEYCATCH_UI = 0x10,
	KEYCATCH_CHAT = 0x20,
};

// What Sys_QueEvent queues and Sys_GetEvent hands out (IW's sysEvent_t, with the controller).
struct sysEvent_t
{
	int controllerIndex;
	int time;                       // when, on the game's millisecond clock or Windows' (B0157)
	int type;                       // SE_*
	int value;
	int value2;
	int ptrLength;
	void *ptr;                      // allocated by whoever queued it, freed by Com_EventLoop
};
static_assert(sizeof(sysEvent_t) == 0x20, "sysEvent_t");
sysEvent_t *Sys_GetEvent(sysEvent_t *event);  // 1423BF460: returns `event`
struct field_t;
struct ScreenPlacement;
void CL_KeyEvent(int localClientNum, int key, int down, int time);  // 1413EFC50
bool Field_CharEvent(int localClientNum, const ScreenPlacement *placement, field_t *field, int character);  // 1413EA6C0
void sub_14203C9A0(int localClientNum, int key);     // a key for the menus
void sub_142211E70();                                // the packets that came over the loopback
void Com_KeyEvent(int localClientNum, int key, int down, int time);  // part of Com_EventLoop
extern char unk_1440ACFE0[][0x1940];                 // per client, the field its chat is typed in first
extern ScreenPlacement unk_1440E5CA0;                // where the console is drawn
extern bool byte_1490E7A30;                          // the menus take characters
extern bool byte_14F2E0E25;                          // the console's text changed

extern const dvar_t *com_maxfps;
extern const dvar_t *com_smoothFrames;
extern const dvar_t *com_forceSVLockStep;
extern const dvar_t *com_statmon;
extern const dvar_t *sv_running;
extern const dvar_t *sv_paused;
extern const dvar_t *cl_paused;
extern const dvar_t *allowTaskManagerRSU;
extern const dvar_t *ui_level_sv;
extern const dvar_t *fs_game;
extern const dvar_t *dvar_DC3DB9C4;  // int; at 2 the frame calls sub_142325D00 after the client frame

extern int com_frameTime;            // Sys_Milliseconds at the start of the last frame
extern int com_lastFrameIndex;       // frame counter: the frame's smoothing slot is com_lastFrameIndex % 3
extern float com_rawFrameSeconds;    // the frame's measured time in seconds, before clamping
extern int com_smoothMsec[3];        // com_smoothFrames: running sums of frame msec, one per slot
extern float com_smoothSeconds[3];   // the same in seconds
extern int com_frameEndTime;         // 14A333F48: the frame waits at its end until Sys_Milliseconds reaches this
extern double com_msecPerTick;       // milliseconds per QueryPerformanceCounter tick
extern FrameTimeHistory com_frameTimes;        // whole frames
extern FrameTimeHistory com_clientFrameTimes;  // the client part of the frame
extern DeferredCall com_deferredCalls[];
extern volatile long com_deferredCallsBusy;   // 159A00CD8: the main thread is running deferred calls
extern volatile int com_deferredCallsHold;    // 159A00CDC: another thread holds them off while set
extern int dword_1599E7624;                   // how many deferred call slots there are
extern unsigned char byte_158835226;          // deferred calls are run
extern int dword_143B13A60;
extern long long com_pendingTime;             // 148DEE508: added to qword_154896EA8 and qword_154896EB0
extern long long qword_154896EA8;
extern long long qword_154896EB0;
extern int sv_pausedTime;                     // 158BAAAAC: msec added while sv_paused
extern void *qword_148D06420;                 // the GDK task queue whose completions the frame dispatches
extern unsigned long long *const ptr_1433614D0[2];
extern unsigned long long qword_1548F7458;
extern unsigned char byte_1548F76B8;
extern unsigned char unk_1548F7688[];
extern unsigned char s_runningUILevel;      // 1548FD0EF: set while the UI level runs (Com_Shutdown sets it)
extern char byte_158A58664[];                 // the fs_game whose mod is loaded
extern unsigned char sv_allowSelfTick;        // 148F8D69A
extern int sv_lastMainTickMS;                 // 148F8D690
extern unsigned char sv_killServer;           // 148FA109C
extern const char *sv_killReason;       // 148FA10A0
extern int dword_1491000E4;
extern int com_statmonTime;                   // 15A3C93D0

int Com_GetClientFpsLimit(int controller);    // 14100E130: sv_clientFpsLimit from the client's server info
void Com_EventLoop(bool poll);
void R_BeginRemoteScreenUpdate();
void R_EndRemoteScreenUpdate();
void TaskManager2_ProcessTasks(int controllerIndex);
// 142218A60 and its state (PC only: the PS4 Com_SwitchMode calls Com_LoadCommonFastFile directly). The PC's
// Com_SwitchMode (1422168D0) and two other callers set the flags and the pending byte and call it; Com_Frame calls it
// every frame, so a load that could not start yet starts later.
void sub_142218A60();
extern bool byte_1548FE74F;        // a common fastfile load is pending
extern unsigned int dword_158FAB2CC;  // its flags: 8 load the mod's zone first (then 0x10), 0x10 the load is fatal
bool sub_142218510();
bool sub_1421EFF50(const char *zoneName);  // whether the mod (byte_158A58664) has the file; ignores zoneName
void sub_1422188C0();
// The PC one takes fatal second; its first argument is unused, and the one caller (142218A60) leaves rcx as it is
bool Com_LoadCommonFastFile(int, bool fatal);
void Com_PrintWarning(int, int, const char *fmt, ...);  // the PS4 one takes (consoleLabel_e, fmt, ...)
bool sub_1421F0750(int localClientNum);
bool sub_142218640();
bool sub_142218730();
void UGC_LoadModByPublisherId(int localClientNum, const char *publisherId, bool a3);
void Cbuf_Execute(int localClientNum, int controllerIndex);
bool XTaskQueueDispatch(void *queue, int port, unsigned int timeoutInMs);
bool Live_GetConnectivityInformation(int index, int *info, int a3);
void ProcessInviteJoin(void *a1);
int Com_TimeScaleMsec(int msec);  // 142216EB0: the frame's msec after slow motion, time scale and fixed time

// Slow motion (SlowMotionCommon g_slowmoCommon at 148DEE328: Treyarch's layout from the PS4 build, which agrees
// with every PC offset read here). Only the fields Com_TimeScaleMsec uses are laid out.
struct SlowMotionCommon
{
	bool enable;
	int type;
	int delayMsec;
	float startTimescale;
	float endTimescale;
	int startMsec;
	int endMsec;
};
extern SlowMotionCommon g_slowmoCommon;
extern float com_codeTimeScale;   // 148DEE2F4: the scale slow motion ramps
extern float com_timescaleValue;  // 148DEE2B0: the scale applied to this frame
extern float g_acculMsec;         // 158BAAAA8: the scaled msec's carried fraction
extern float s_fixedtime_frac;    // 158FAB408: com_fixedtime_float's carried fraction
extern const dvar_t *com_timescale;
extern const dvar_t *dev_timescale;
extern const dvar_t *com_fixedtime;
extern const dvar_t *com_fixedtime_float;

void Demo_Frame(int msec, int scaledMsec);
void Com_Shutdown(const char *reason);
int sub_142325D00();  // the server pause check: PS4 SV_Frame has it inline (sets sv_paused; nonzero when paused)
void SV_WaitServer();
void SV_FrameInternal(int msec);
int SV_Frame(int msec);
void CL_RunOncePerClientFrame(int localClientNum, int msec, float sec_base);
void sub_1413ED0D0();
void NetStats_Frame();
void BG_Cache_CheckForChecksumMismatchForClient(int localClientNum, int msec);
void sub_1422170E0();  // PS4 Com_Frame has this inline: picks the splitscreen primary client and sets the initial menu
void Com_SetupInitialMode(int localClientNum);
extern const dvar_t *ui_enabled;       // 148DEE368
extern const dvar_t *lobby_beginPlay;  // 148DE3C08
void SCR_UpdateScreen();
void GPad_UpdateRumbles(int controllerIndex);
void GPad_StopRumbles(int controllerIndex);
void StatMon_Warning(int type);  // the PS4 one also takes the duration (3000); the PC one has it built in
const dvar_t *Dvar_GetSessionModeSpecificDvarInternal(const dvar_t *dvar, int sessionMode);
const char *sub_142396F80(const dvar_t *dvar);
extern unsigned int com_sessionModeState;

// Com_Frame's parts (src/qcommon/common.cpp). The split is the reconstruction's, so the enhanced build can replace
// only the wait (enhanced/qcommon/common.cpp).
int Com_FrameMaxFps(int controller);
int Com_FrameWait(int maxFps, int minMsec);
void Com_Frame();
