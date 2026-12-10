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

void R_SyncRenderThread();
void sub_1423BEC80();
void R_BeginRemoteScreenUpdate();
void R_EndRemoteScreenUpdate();
