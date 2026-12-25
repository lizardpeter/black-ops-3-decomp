// gfx_d3d/r_rendercmds.h (reconstructed): the remote screen update (the render thread drawing a loading screen
// while the main thread is busy). The PS4 keeps this state in r_glob (GfxGlobals: startedRenderThread,
// isRenderingRemoteUpdate, remoteScreenUpdateNesting, remoteScreenUpdateInGame); the PC keeps it in globals next
// to each other at 1486F0D80, laid out differently, so each is its own extern here.
#pragma once

extern bool r_startedRenderThread;            // 1486F0D80: set once the render thread runs
extern int r_remoteScreenUpdateAck;           // 1486F0D8C: set by the render thread, cleared by the main thread
extern int dx_remoteScreenUpdateNesting;      // 1486F0D90: r_glob.remoteScreenUpdateNesting on the PS4
extern int r_remoteScreenUpdateInGame;        // 1486F0D94: r_glob.remoteScreenUpdateInGame: allowed while in game
extern int dword_1486F0D98;                   // 1486F0D98: > 0 disables the remote screen update
extern void *s_rendererEvent;                 // 1598048A8: the event the render thread waits on
extern int dword_147C79C08;                   // counts main-thread waits for the render thread
extern unsigned long long s_mainThreadId;     // 1598047E0
extern unsigned long long s_renderThreadId;   // 1598047E8
extern void *s_renderThreadDone;              // 1598047C8: set while the render thread isn't drawing a frame
extern void *s_renderThreadIdle;              // 159804D20: reset and set by it each time it looks for a frame
extern void *unk_1598048A0;                   // an event set when a frame is handed over and when it is done
extern char *volatile s_publishedFrontEnd;    // 1598046C0: the frontend data for the render thread, which clears it
extern char *frontEndDataOut;                 // 1486C3A78: the frontend data the main thread is filling
extern float flt_159B46820[32];               // how long the last frames waited for their jobs, in ms,
extern float flt_159B468A0;                   // their sum,
extern int dword_159B468A4;                   // and the oldest
extern double com_msecPerTick;                // 14930F080
struct dvar_t;
extern const dvar_t *unk_1486BF710;           // a latched dvar: 1 or more to draw on one thread at a time

int R_SyncRenderThread();
void sub_141DCAC80();
void sub_141DCAD40();
void R_PublishFrontEnd(char *frontEnd);       // part of it
void R_BeginFrame();                          // 141DCB3C0
void sub_1423BEC80();
void R_BeginRemoteScreenUpdate();
void R_EndRemoteScreenUpdate();

// What the workers have left to do for the frame, per kind of job
extern volatile long long qword_1431633A0, qword_1431632E0, qword_143163100, qword_143141240, qword_143141420,
	qword_143141180, qword_1431412A0, qword_1431413A0, qword_1431630A0, qword_143163340, qword_14A32C268,
	qword_143163160, qword_143163450, qword_143163280, qword_143388760, qword_143162680, qword_143162320,
	qword_143162380, qword_143141590, qword_143162620, qword_143141320, qword_1431633F0, qword_143162C20,
	qword_143163220, qword_1431631C0;
