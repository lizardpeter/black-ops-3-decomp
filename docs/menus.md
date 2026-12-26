# Menus and settings

How the Store build (`BlackOps3_MSStore`) builds its menus and keeps its settings, and how the enhanced build can add
its own options (the late latch's `r_lateLatch`, Reflex later) to the graphics menu. Addresses are the Store build's.

## The menus are Lua

The whole UI is LUI: Lua scripts run in Havok Script (HKS), Treyarch's Lua 5.1 VM. The scripts are `luafile` assets
in the fastfiles (`zone/`, not in this repo). None of the UI is in the exe; the exe only provides the VM and the
`Engine.*` calls the scripts make.

- **Start-up.** `UI_CoD_Init` (14202BDB0) sets up the UI's Lua state (the primary VM, 149AD3B28, made by
  `Lua_CoD_GenerateLuaState_Internal` 142017E60). It then `require`s `ui.T6.CoDRoot`, which loads the rest.
- **The VM's entry points**, all identified: `hksi_hksL_loadbuffer` (141E52BB0) compiles a chunk, `hksi_lua_pcall`
  (141E54EF0) runs it, `hksL_loadfile` (141E52AC0).
- **`Engine.*` functions** are C functions registered into the VM. Their names are known by matching against the
  Steam build (`Lua_CoD_LuaCall_*`, about 1,400 of them), for example `SetDvar` (1420FA710), `DvarInt` (1420FA9B0),
  `SetHardwareProfileValue` (1420E6E30). P0010's refresh-rate list is one of them (`GetAvailableRefreshRates`,
  docs/refresh-rate.md).

## The version number in the corner

The small version number in the top right of every menu ("33.1.9.1"-style) is not Lua: it is drawn by the exe.
`UI_Refresh` (142364430) calls `UI_DrawBuildNumber` (142363C10, faithful in `src/ui/ui_main.cpp`) every frame
while the client has a menu up. It takes `Live_SystemInfo` kind 0 (`SYSINFO_VERSION_NUMBER`, the same string the
Options > Network page shows as "Version"), or "TIMEWARP: <time> - <version>" when `live_timewarp` is set, and draws it
at (-10, 10) from the top right at 0.2 × the HUD scale squared.

The PS4 builds gate it with `ui_drawBuildNumber` in `UI_Refresh`. The Store build still registers that dvar (default
true, and the error cleanup at 142210320 sets it back to true), but nothing reads it: the draw is gated instead by an
unnamed bool (hash 0x7C93E5BA, default false, cleared by `UI_CoD_Init`) that hides it when true.

The enhanced build (P0052) draws it only with `ui_showBuildNumber` set (default off), like BO2's P0017 and MW3's
P0019. The Lua scripts never draw a version in the corner; their only version is the Network page's.

## The graphics options

Each options page is a Lua *data source*: a function that returns a list of items, which the page lays out as
dropdowns, checkboxes and sliders. The PC video page is `DataSources.OptionGraphicsVideo` (`"PC.OptionGraphicsVideo"`).
BOIII's `ui_scripts/graphics_settings` replaces it from the Steam build's script, so its shape is known:

```lua
{
  models = {
    label = "PLATFORM_SYNC_EVERY_FRAME",    -- localized string ref (plain text works too)
    description = "PLATFORM_VSYNC_DESC",
    profileVarName = "r_vsync",            -- the setting it reads and writes
    widgetType = "checkbox",               -- or "dropdown" (with a datasource), "slider" (lowValue/highValue)
  },
  properties = CoD.PCUtil.OptionsGenericCheckboxProperties,
}
```

**Saving and loading.** A `profileVarName` on this page is a **hardware-profile** setting. Those are the settings
kept in `players/config.ini`, as `Key = value` lines with a comment above each. The list is fixed in the exe: 58
entries of 0x18 bytes at 1433881B0 (config key, dvar name hash, comment), filled at start-up by 140080840. The
entries are `com_maxfps`, `com_drawFPS_PC`, `com_smoothFrames`, `cg_fov_default`, the mouse settings, `r_fullscreen`,
`r_mode`, `r_refreshRate`, `r_vsync`, the quality settings and so on. The values sit in 58 strings of 0x40 bytes at
159B7D390.

Five functions use that list. Each looks a dvar up by hash among the 58 entries and does nothing with one that isn't
there:

| Function | What it does |
| --- | --- |
| 1420E6D90 | `Engine.GetHardwareProfileValue(AsString)`: the stored string |
| 1420E6E30 `Lua_CoD_LuaCall_SetHardwareProfileValue` | stores a new string, marks the profile changed (159B7E211) |
| 1423BC330 | reads `players/config.ini` (`Key = value`) into the stored strings |
| 1423BC760 | applies the stored strings to the dvars |
| 1414F1A70 | reports them as a "settings" section with a disk id, on the telemetry save path (called from 1414F2250, which mentions `OnKVSFlush`) |

Settings the page doesn't know about are plain dvars: BOIII's quick settings use `CoD.OptionsUtility.CreateDvarSettings`
with `Engine.SetDvar`. Those are not saved in `config.ini`.

## Adding an option

### 1. Saving it with the game's settings (P0060, done)

The setting list and its functions are reconstructed and verified first (`src/universal/hardware_profile.cpp`, the
Lua calls in `src/ui/lua_cod_luacalls.cpp`, 12 functions; `tests/differential/test_hardware_profile.py`). Besides the
five functions above, `1423BCBB0` stores each dvar's current value, `1423BCB50` applies the values, `1423BCB10` loads
them at start-up, `1423BCCF0` syncs and writes on the way out, and three more Lua calls wrap them
(`SaveHardwareProfile`, `ApplyHardwareProfileSettings`, `SyncHardwareProfileWithDvars`). 1414F1A70 only reports the
values to telemetry, which is cut anyway, so it keeps the original list.

The enhanced build adds its own settings after the game's 58 (`enhanced/universal/hardware_profile.cpp`). Its
entries and values live in the DLL, numbered from 58, and the seven functions that walk the list go up to the end of
it. The game's 58 entries and values stay where the exe has them. So far there are four:

| Key | Dvar | Default |
| --- | --- | --- |
| `LateLatch` | `r_lateLatch` | 2: 0 off, 1 CPU, 2 GPU |
| `FieldOfViewScale` | `cg_fovUserScale` | 1.6 |
| `Vulkan` | `r_vulkan` | off |
| `LowLatency` | `r_lowLatency` | 1, the best the GPU has |

`config.ini` gets them at the end, under an "Enhanced build" heading, written the way the game writes its own:
`Key = "value" // domain`. The renderer's dvars are registered before the profile loads (the 21st and 27th calls of
the startup function), so all are applied from the file at start-up.

### 2. Putting it on the page (P0090, done)

The page's list is `DataSources.OptionGraphicsVideo`, made by `DataSourceHelpers.ListSetup("PC.OptionGraphicsVideo", listFunction, true)`; the
Store build's own script says so. The UI's Lua VM is in Havok Script's secure bytecode mode and refuses source text, so a chunk of our own
is not possible. The items are made with its C API instead (`enhanced/ui/enhanced_options.cpp`).

`sub_14202B490`, which sets up the scoreboard's models, is called by `UI_CoD_Init` after the data sources are loaded and before the
menus. The enhanced version then replaces `ListSetup` with a function that, for this page only, passes on a list function of ours. That one
calls the game's and inserts our items. Each is added in a protected call of its own: when a script isn't as expected, the page shows
the game's list.

Two items on this page: a "Late Latch" dropdown (Off, CPU, GPU; P0111) below "Sync Every Frame" and a "Field of View Scale" slider below "Field of View". The page shows 14
rows, and all are used now. "Reset To Default" resets our settings too (P0091). The labels are English only.

A new setting needs an entry in `s_enhancedProfileSettings` (`enhanced/universal/hardware_profile.cpp`) and one in `kItems`. A
dropdown's choices go in an array there; they become a data source of their own (`DataSources.EnhancedLateLatch`), made with the game's
`ListSetup` when the page opens, each choice `{models = {value = , valueDisplay = }}` as in the game's own.

Checked in the game (Wine, Vulkan): the items show, their values are applied, saved in `config.ini`, loaded at the next start and reset. Not
checked: Windows, Direct3D, and the menu that opens during a match.

### 3. A choice of renderer (P0092, done)

"Vulkan Renderer" is on the Advanced tab (`PC.OptionGraphicsAdvanced`; the Video tab has no row left) and took its
last row. "Low Latency Mode" (P0103) below it takes the place of the empty row over "Anti-Aliasing" (`takesSpacer`). The Game tab has rows left, but
doesn't handle a click on a checkbox. It is the
`Vulkan` setting of `config.ini` (dvar `r_vulkan`, off by default) and counts from the next start.

The two renderers are two sets of redirects, and one of them is written before the game runs. So the loader asks
`T7EnhancedChooseRenderer` in `recon.dll` first (`enhanced/gfx_vk/renderer_choice.cpp`), once the save folder is known:

1. `+direct3d` on the command line is Direct3D and `+vulkan` is Vulkan. Without either, the setting is read from
   `save\players\config.ini`.
2. Vulkan is started then and there. The renderer goes on with that device. When it can't start (no driver, no suitable GPU, something the
   shaders need missing), everything made is destroyed and the Direct3D set is written.
3. A start that came from the setting leaves `cache\vulkan_starting` until 100 frames have been presented. When the file is still
   there at the next start, that one uses Direct3D and removes it: a driver that takes the game down can't lock the player out of the menu.
   The setting stays on, so the start after that tries Vulkan again.

`t7_enhanced.log` has a `renderer:` line with the choice and the reason.

Checked in the game (Wine, software Vulkan): chosen in `config.ini`, turned off in the menu, no driver, a start that was killed and the
two after it. `tests/vulkan/test_choice.py` makes each step of the Vulkan start fail. Not checked: Windows and a real GPU. A window or
swap chain that fails after the device started still ends the game with its message; the next start is on Direct3D.
