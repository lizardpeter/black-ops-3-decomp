# Refresh rate

How the Store build (`BlackOps3_MSStore`) chooses the display's refresh rate, why it cannot go above 240 Hz, and what
the enhanced build changes. Addresses are the Store build's; names in `records/names.tsv`.

## How the rate is chosen

BO3 asks for a rate; it does not take the desktop's.

- **`r_refreshRate`** is a latched float dvar, registered by `R_RegisterDvars7` (141D976E0) next to `r_monitor` and
  `r_mode`: default 60, **domain [1, 240]**.
- **First run.** The hardware detection (141DA9620, reached from 141DA9940 when the config is new) sets `r_mode` to
  the largest enumerated mode and `r_refreshRate` to that mode's rate, and `com_maxfps` to the rate rounded.
- **The menu.** `GetAvailableRefreshRates(width, height, monitor)` (1420E7490) lists the rates of the monitor's modes
  at that size as strings ("143.998"); the chosen one is written to `r_refreshRate`.
- **The swap chain.** 141DABB90 collects `r_fullscreen`, `r_monitor`, `r_mode`, `r_refreshRate` into the window
  parameters, and `sub_141DA7A00` (141DA7A00) builds the `DXGI_SWAP_CHAIN_DESC`. In exclusive fullscreen
  (`r_fullscreen 1`) it copies the enumerated `DXGI_MODE_DESC` of that size whose rate is **closest** to
  `r_refreshRate`; DXGI then switches the display to exactly that mode (`ResizeTarget`, swap chain vtable +0x70).
  Windowed and borderless (`r_fullscreen 0` / `2`) never request a mode: the desktop's own rate applies.
- **Display modes** (141DAA790): per DXGI output of the adapter, `GetDisplayModeList(R8G8B8A8_UNORM,
  DXGI_ENUM_MODES_SCALING)`; modes under 800x600 dropped, the rest sorted by size then rate (`sub_141DAA730`) and
  duplicates merged. Nothing here limits the rate.

Why a chosen value rather than the current one: exclusive fullscreen needs a complete display mode (size *and*
rate), and DXGI's own choice for a zero rate is up to the driver; the game makes the rate a setting and matches it
against the modes the monitor reports. Games that follow the desktop either run borderless (the desktop mode is used
as is) or fill the fullscreen mode from the output's current mode instead of a dvar.

## The 240 Hz cap (B0012)

`Dvar_SetVariant` (1423A21C0) checks every new value with `Dvar_ValueInDomain` (14239D330); outside the domain it
prints "'%s' is not a valid value for dvar '%s'" and keeps the old value. With the domain ending at 240:

- on a 360 Hz monitor the first-run detection's `r_refreshRate 360` is refused, so a fresh config sits at **60 Hz**;
- picking 360 in the menu, or `r_refreshRate 360` in the console, is refused the same way;
- the swap chain can then only pick the mode closest to at most 240.

`com_maxfps` (int, 0..1000) is not involved: the frame cap already goes past 240.

A second, smaller limit (B0013): `GetAvailableRefreshRates` only scans the first 128 entries of the monitor's mode
list. That list is sorted smallest first, so on a monitor reporting more than 128 modes the largest sizes, usually
the native one, show no rates at all.

## Enhanced build

- **P0009** (`enhanced/gfx_d3d/r_dvars.cpp`): `r_refreshRate` has no upper limit any more. It was 1,000
  at first, but monitors are past that, and no number is needed: the game uses the monitor's mode nearest to the setting.
  Detection, the menu and the console can set any rate the monitor reports, and `sub_141DA7A00` selects it.
- **P0010** (`enhanced/ui/lua_cod_luacalls.cpp`): the menu lists rates from the whole mode list (still highest first,
  at most 128), so the native resolution's rates are offered.

Both are tested in `tests/enhanced/test_refresh_rate.py` against the faithful functions, which pass their
differential tests (`tests/differential/test_r_dvars.py`, `test_r_init.py`, `test_lua_cod_luacalls.py`).

These take effect once the reconstruction is hosted in the running game (docs/native-launch.md); until then they are
verified in the emulator only. A config written by the original keeps whatever `r_refreshRate` it saved (60 after a
refused detection): set it once in the menu, or with `r_refreshRate <rate>` in the console (it is latched: the video-mode check, 141DAC790, applies it).

- **P0102** (`enhanced/gfx_d3d/r_autodetect.cpp`): the first start takes the monitor's native size at its highest rate, not the
  largest mode listed (docs/defaults.md).

## Other display fixes (P0104)

- **No usable mode (B0117).** A monitor whose modes are all under 800 x 600, or can't be read, crashed the start. It now gets one: the
  desktop's size and rate. (`R_NoModes`, `enhanced/gfx_d3d/r_device.cpp`; the Vulkan version always had this.)
- **White (B0116).** The gamma curve given to the monitor in exclusive fullscreen ended at (n - 1) / n; it ends at 1.
- **Out of the focus (B0119).** The game went to Windows' idle priority class, so anything busy on another monitor took the
  processor from it, loading screens included. Its priority stays (`enhanced/win32/win_wndproc.cpp`).
- **Scaling per monitor (B0158).** The game asked for the system's scaling only. The loader asks for each monitor's own before the
  game makes a window (`SeeMonitorsAsTheyAre`, `runtime/loader/xinput_proxy.c`). Not tried on a PC with two monitors.
- **Another monitor in fullscreen (B0118).** The original sleeps a second in between. With Vulkan it doesn't; with Direct3D the
  wait stays, since what it waits for can't be seen here.

## Not done yet

- **Follow the desktop.** A "0 = use the monitor's current or highest rate" setting would need the present path
  first: on AMD with vsync on, during a loading screen, 141D46720 sleeps `1000 / r_refreshRate - 2` ms before each
  present (B0015, docs/presentation.md), which would be undefined for 0; the enhanced flip-model path drops it (P0019).
- The comparator that never returns 0 (B0014).

## Monitors above 1,000 Hz

The refresh rate has no limit, but the game still draws at most 1,000 frames a second (B0173). Its clock counts whole milliseconds, and
`Com_Frame` waits until that clock has moved, whatever `com_maxfps` says: a frame of zero milliseconds is something the engine never had. So a
faster monitor runs at its full rate and shows some frames twice. The first start sets `com_maxfps` to 1,000 there, its highest value.

To draw more, the picture has to be made again within a millisecond, with newer mouse input and without moving the game on.
black-ops-2-decomp has that as an experiment (`com_submillisecondFrames`, its P0006), off by default and only with its fixed 5 ms movement
steps (its P0095): without them a command of zero milliseconds reaches the movement code. BO3 needs those steps first, and a map to try
it in (docs/roadmap.md).

## The frame rate limit (com_maxfps)

`com_maxfps` goes from 0 (no limit) to 1000, and the first-run hardware detection (141DA9620) sets it to the monitor's
refresh rate. A multiplayer server can lower it for its clients with `sv_clientFpsLimit` (sent in the server info,
read back per client by 14100E130; 0, the default, is no limit). There is no separate menu or loading-screen limit in
BO3 (unlike BO2's 62.5/30), and `r_lockFrameRateTo30Hz` stays off on PC unless `r_lockFrameRateTo30Hz_enable` is set.

The original wait is not exact (B0052): Com_Frame (1422174C0) waits for `1000 / limit` whole milliseconds polled with
`Sleep(1)`, so 144 gives about 166 fps and 240 gives 250. The enhanced build replaces only that wait (P0034,
enhanced/qcommon/common.cpp): a cadence of exactly `1 / limit` on the performance counter, a high-resolution waitable
timer with a short final spin, the event loop at least once a millisecond. The rest of Com_Frame is the
reconstruction (src/qcommon/common.cpp, verified against the original), which the game runs from the DLL through
`T7_REDIRECT` (tools/recon/include/t7_redirect.h).

V-Sync (`r_vsync`) is off by default in the enhanced build (P0033); the option stays in the game.
