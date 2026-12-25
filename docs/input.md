# Input

How the Store build (`BlackOps3_MSStore`) gets the mouse and keyboard to the game, what is wrong with it, and what
the enhanced build changes. Addresses are the Store build's; names and evidence in `records/names.tsv`. Ghosts'
version of this work is `ghosts-decomp` docs/input.md (P0001, P0009 there); BO3 starts from a different place.

## Threads

BO3 runs input on two threads of its own, both started by the window setup (141DAB970) with Sys_CreateThread
(142253520):

- **The window thread** (`sub_1423F49B0`, index 0x15) creates the game window ("CoDBlackOps", `win_hWnd`) and runs
  its message loop: `PeekMessageA(hWnd, PM_REMOVE | PM_NOYIELD)`, `TranslateMessage`, `DispatchMessageA` for everything
  waiting, then **`Sleep(1)`**, then the cursor's show count, then again. The window procedure (1423F3CE0) therefore
  runs here: keys, mouse buttons and the wheel are turned into events (Sys_QueEvent 1423BF210, a 256-entry ring under
  lock 0x31) that the main thread's Com_EventLoop (142212190, through Sys_GetEvent 1423BF460) hands to the client.
  The renderer's messages run here too: the render thread `SendMessageA`s the window 0x8042 (create the swap chain),
  0x8043 (Present) and 0x8044 (fullscreen state), and a sent message waits until this thread next looks at its queue.
- **The raw input thread** (`sub_1423F4B70`, index 0x16) creates a message-only window ("CoDBlackOpsInputs",
  `win_hRawInputWnd`). The window setup (141DAB250) registers the mouse (usage page 1, usage 2) to it with
  `RIDEV_INPUTSINK`, so raw reports arrive whichever window is in front. The thread reads every waiting report with
  `GetRawInputBuffer`, adds `lLastX`/`lLastY` to two 32-bit counters (`win_rawMouseDx`/`Dy`, lock cmpxchg), then
  **`Sleep(1)`**, then again.

`timeBeginPeriod(1)` is called at start-up (1423BF710), so each `Sleep(1)` is about a millisecond.

## The mouse

BO3 already aims with raw device counts: no Windows pointer speed or acceleration, nothing lost between frames (the
Ghosts problem P0001 fixed there does not exist here). Once a frame, IN_Frame (1423BDB70) calls IN_MouseMove
(1423BD4C0), which:

1. returns at once if the system is suspended (`win_inSizeMove`, WM_POWERBROADCAST) or another window is in front;
2. in exclusive fullscreen (`r_fullscreen 1`) moves the cursor back inside the window if it left it;
3. takes both counters with `xchg`;
4. if there was movement, switches the client's input device to keyboard and mouse (with a 200 ms hysteresis and a
   notification, 1422081C0 / 141720810);
5. calls CL_MouseEvent (1413AC9E0) with the cursor position in the window and the counts, and recentres the cursor if
   the game took the movement.

Then CL_GetMouseMovement (1413ACBD0), the sensitivity scaling (1413ACDF0) and CL_MouseMove (1413AE730) turn the counts
into view angles (sensitivity work, not covered here).

What's wrong:

- **B0040** Movement made while the game is not in front is counted and lands on the view when it comes back.
  `RIDEV_INPUTSINK` keeps the raw input thread counting in the background, IN_MouseMove returns without taking the
  counts while another window is in front, and IN_Frame does not call it at all while the window is inactive; the
  first frame back takes everything at once.
- **B0041** The raw input thread polls: a report waits up to about a millisecond (one `Sleep(1)`) before it is
  counted, so a frame can read the mouse as it was up to a millisecond earlier.
- **B0042** Absolute reports (`MOUSE_MOVE_ABSOLUTE`: tablets, remote desktop, some virtual machines) are added as if
  they were movement: their `lLastX`/`lLastY` are screen positions (0-65535), so the view spins.
- The counters are 32-bit and wrap (not a practical problem at frame rates; the enhanced build uses 64 bits anyway).

## Keys and buttons

- **B0043** The window thread polls too: a key or button press waits up to about a millisecond before the window
  procedure queues it, and every message the render thread sends (each Present) waits for the window thread to wake
  from its `Sleep(1)` before it can run. That adds up to a millisecond to every Present and makes the render thread's
  frame time uneven.

### When a key counts (B0157)

A movement key gives the part of the last frame it was down: `CL_KeyState` (141397820) returns the button's milliseconds over
`cls_frametime`, and the key movement (1413AC5D0) multiplies that by 127. The bindings (1413C0020, 141397550) note when a button went down
and up, but as `com_frameTime`, the start of the frame that hands the event out. `CL_KeyState` runs in that same frame and measures up to
the same moment. So a key pressed since the last frame has been down for 0 ms, and the player starts to move one whole frame
late; one let go of counts for the whole frame, so he stops one frame late. The event has a time of its own, which `Com_EventLoop`
(142212190) passes to `CL_KeyEvent` and nothing uses for this: Windows' message time, in steps of 15.6 ms, on another clock.

**P0105** (`enhanced/client/cl_keytime.cpp`, `enhanced/win32/win_input.cpp`):
- an event is timed when the window's thread takes it, which since P0043's wait is as soon as it arrives, on the game's
  clock to the millisecond;
- after `CL_KeyEvent` has run a key's bindings, the buttons that went down or up with it get that time;
- what happens after the frame's start (while the main thread waits for the display or in a low latency mode) counts for the next
  frame.

A key held for 23 ms now moves the player for 23 ms, from the frame that follows the press. `tests/enhanced/test_key_time.py` plays presses of
all lengths at 30 to 250 frames a second through both ways.

## Enhanced build

- **P0013** (`enhanced/win32/win_input.cpp`, B0040-B0042): the raw input thread waits for raw input
  (`MsgWaitForMultipleObjectsEx(QS_RAWINPUT, MWMO_INPUTAVAILABLE)`, 10 ms timeout only for the shutdown handshake)
  and reads each report as soon as Windows has it; it counts relative mouse reports only, in 64-bit counters, and only
  while the game window is in front. IN_MouseMove takes the counts every frame (clamped to int) and throws them away
  when the game isn't in front or its window is being moved or sized; otherwise it is the original, call for call.
- **P0014** (`enhanced/win32/win_input.cpp`, B0043): the window thread waits for messages
  (`MsgWaitForMultipleObjectsEx(QS_ALLINPUT)`, 1 ms timeout, so the cursor and quit checks keep the original's
  cadence): input and the renderer's sent messages are handled as soon as they arrive. Otherwise it is the original,
  call for call.

`MsgWaitForMultipleObjectsEx` is not imported by the exe; each thread looks it up in user32 when it starts and falls
back to the original `Sleep(1)` without it. Tests: `tests/enhanced/test_raw_input.py`; the faithful functions'
differential tests are `tests/differential/test_win_input.py`.

These take effect once the reconstruction is hosted in the running game (docs/native-launch.md).

## Keys after the frame wait (P0020)

Ghosts' P0009 hands keys and mouse buttons pressed during the frame wait to the same frame's usercmd by draining the
event queue again after the wait, with a filter for which keys are safe mid-frame. BO3 doesn't need the filter: the
wait can simply come before the event loop that already feeds the frame's commands.

**The frame** (Com_Frame, 1422174C0):

1. `Com_EventLoop` (142212190) at 1422175C8;
2. the client frame 141402E70 at 142217CE3 (it calls `IN_Frame` only when the command path below didn't last frame:
   flag 149BB4724);
3. `sub_1413ED0D0` at 142217CE8 (writes changed key bindings);
4. `Com_EventLoop` again at 142217CEF: key and button events (type 1) into `CL_KeyEvent` (1413EFC50), which runs the
   bindings through `CL_ExecBinding` (1413C0020: kbutton down/up for held bindings; the table of binding names is at
   142EC40F0) or puts "+cmd" strings into the command buffer; characters (type 2) by key catcher; console text (3);
5. the command buffer per local client (142205310) and the command step 141403040 (commands built with
   `1413BBF50` and sent);
6. `SCR_UpdateScreen` (14148CF00): in game the cgame's draw calls 1413BFDE0, which sets 149BB4724, runs `IN_Frame`
   (the mouse) and `1413BBF50`, so the command the frame is drawn from is built at draw time.

Keys are therefore taken at step 4 and the mouse at step 6, with no wait between them in the original. The
frame-latency wait (P0018) as first ported sat in `IN_Frame` (step 6): the mouse came right after it, keys pressed
during it a frame later. **P0020 moves the wait to the start of `sub_1413ED0D0` (step 3)**, so keys and mouse are both
taken after it, by the original's own code in its own order; nothing runs mid-frame that the original doesn't run
there. The mouse is now read after steps 4-6's start instead of straight after the wait; that time (the event loop,
the command buffer, building and sending the commands, the start of the draw) is not measured yet.

The event queue (`Sys_QueEvent` 1423BF210 / `Sys_GetEvent` 1423BF460, 256 entries at 149331810) is filled by the
window thread as messages arrive (P0014: without delay) under critical section 0x31; `Sys_QueEvent` increments the
head before writing the entry, so the queue can only be read under that lock.

Tests: tests/differential/test_cl_keys.py (`sub_1413ED0D0`), tests/enhanced/test_present.py (`test_frame_wait` on
`sub_1413ED0D0`, `test_in_frame_is_the_original`).
