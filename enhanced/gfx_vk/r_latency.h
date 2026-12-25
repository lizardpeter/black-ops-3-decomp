// gfx_vk/r_latency.h: the low latency modes' place in the game's frame (P0103; docs/low-latency.md). Nothing here does
// anything with Direct3D.
#pragma once

struct dvar_t;
extern const dvar_t *r_lowLatency;

// Once the device is up, and before it goes.
void R_VkInitLatency();
void R_VkShutdownLatency();

// The main thread, before the frame reads its input: waits as r_lowLatency says.
void R_VkFrameStart();
// The main thread, around each wait for the render thread: what it waits isn't the frame's work.
void R_VkRenderThreadWait(bool over);
// The main thread, as it hands a frame to the render thread.
void R_VkFrameHandedOver(const char *frontEnd);
// The render thread, as it starts on a part of the frame.
void R_VkFrameDrawn(const char *frontEnd);
