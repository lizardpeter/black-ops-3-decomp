# Matching the Store build to its reference builds

`tools/match/match.py BlackOps3_Steam BlackOps3_MSStore` gives Store functions the identity of Steam functions,
with method, confidence and evidence per pair, in `analysis/BlackOps3_MSStore/match/functions.tsv`. Content only,
never position: the two builds use different compilers (VS2012 vs VS2019 with LTCG) and different layouts. The
matcher and its stages come from ghosts-decomp (its docs/matching.md has the method and its ground-truth
validation); the Steam build is the reference here because it has names (records/names.tsv, from the BOIII
client), not because it has symbols.

Run with the unpacked Steam image in `.work/originals/` (docs/arxan.md).

## Fix for BO3

The Steam exe has two `.text` sections (the game's and Arxan's). The matcher picked sections by name and so
disassembled Arxan's: no string or constant match on the Steam side. It now reads function bytes from the mapped
image and scans every `.rdata`/`.data` section.

## Result

After both builds were re-analysed with tools/ghidra/CreateTableFunctions.java: **12,835 of the Store build's
41,932 non-thunk functions matched** (30.6%), each to a different Steam function.

| method | pairs | first run (before table functions) |
|---|---:|---:|
| string | 2,920 | 2,911 |
| constant | 204 | 201 |
| named (registrations, data tables) | 2,394 | 1,804 |
| callee propagation | 3,478 | 3,466 |
| caller propagation | 3,839 | 3,842 |
| total | 12,835 | 12,224 |

The percentage fell because the Store build gained 5,000 functions; most of the new ones are reached only through
tables, and the named stage pairs 590 more of them.

## How good it is

There is no ground truth for this pair (neither build has symbols), so precision is unmeasured. Two checks:

- **Call-graph consistency.** For a matched pair, a matched callee on the Store side should map to a callee of
  the Steam function. It does for 77.2% of 39,732 such edges (caller 87.6%, callee 83.5%, constant 74.7%,
  string 67.9%, named 61.6%). This is a lower bound on agreement, not an error rate: LTCG inlines many callees in
  the Store build, so a correct pair can still have edges that don't line up.
- **Spot checks** of named pairs read right: Lua functions match on their registered names, `DB_LoadXFile` on its
  "Error loading fastfile" string, `ClientCommand` on its command strings.

On Ghosts, the same matcher was validated on two symbol builds (docs/matching.md there). Before relying on a
match here, check its evidence.

## Names carried to the Store build

`tools/match/carry_names.py BlackOps3_MSStore --write` turns the pairs whose Steam function has a name in
records/names.tsv into names.tsv rows for the Store build: 1,956 functions (1,623 before the table functions), each with method
`boiii-free symbols+match:<method>`, the lower of the two confidences, and evidence naming the Steam function and
the match. A Store function named by any other method keeps that name. Re-run it after re-matching or after new
Steam names.

## The PS4 symbol builds as references

The PS4 prototype ELFs (docs/builds.md) have their own symbols, so a pair with one of them names the Store function
with Treyarch's name. Both analysed configurations are references:

    python3 tools/match/match.py PS4_Beta_Ship BlackOps3_MSStore
    python3 tools/match/match.py PS4_Beta_Release BlackOps3_MSStore

with the ELFs in `.work/originals/` as `<build>.exe` (the matcher reads PE and ELF alike). Each run replaces only
its own reference's rows in `analysis/BlackOps3_MSStore/match/functions.tsv`.

| reference | pairs | name | string | constant | named | callee | caller | order |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| BlackOps3_Steam | 14,178 | | 2,920 | 204 | 2,439 | 2,716 | 3,710 | 2,189 |
| PS4_Beta_Ship | 5,022 | 58 | 1,909 | 78 | 1,297 | 652 | 660 | 368 |
| PS4_Beta_Release | 4,453 | 63 | 2,452 | 40 | 403 | 617 | 587 | 291 |

The three references together cover 13,700+ Store functions; the PS4 builds add about 880 the Steam reference
does not reach.

### What changed in the matcher for them

- **Registrations** (`named`): clang initializes `{name, function}` statics in a static constructor that loads the
  next entry's string before storing this entry's function, so pairing a string with the nearest loaded function
  was off by one entry (ProfileFloat named ProfileString's function). Pairs now come from what is passed to one
  call, or from neighbouring stores of a string and a function (to statics, or to a stack array built for one
  call), with each register's lea'd value tracked across branches until something overwrites it. Precision of
  `named` against the Store's existing names: 983 of 984.
- **Propagation across compiler families.** Clang and MSVC inline different helpers, so after the strong matches
  the leftover callee of a pair is often a different function (`I_stricmp`, inlined everywhere on the PS4,
  paired with whatever the PS4 function left over). From a reference of the other family, a propagated pair must
  be within 2x in size, have a similar number of callers, and share a constant when both use distinctive ones.
  That took callee/caller precision on the checkable pairs from about 60% to 15 of 18.
- **Seeds from authored names** (`name`): a Store function named in records/names.tsv by an authored method pairs
  with the symbol reference's function of the same name when exactly one has it, and propagation starts from
  there. Seeds skip the structural checks: the identification is the evidence (PC `Com_Frame` references a string
  the PS4 one does not).
- **Call order** (`order`, every reference): inside a matched pair, an unmatched call that sits alone between two
  matched calls (or a matched call and the start or end) on both sides pairs with its counterpart. Against the
  Store's non-PS4 names: 114 of 117 for PS4_Beta_Ship.
- **Constants on a base-0 image.** The PS4 ELFs load at 0, so "an immediate inside the image is an address"
  dropped every constant below 264 MB; there, only an immediate naming a string or function counts as an address.

### How good it is

The two kinds of reference check each other: where both name a Store function, the Steam reference's BOIII
name and the PS4 symbol agree for 1,088 of 1,120 (97%, ignoring case and `hks::` qualifiers). Most of the rest
are inlining differences: the unique string lives in a caller on one build and in the callee on the other (Ship
inlines `CG_AddPlayerWeapon_ViewModel` into `CG_AddPlayerWeapon`; Release does not). Ship and Release agree on
3,057 of 3,128 shared targets.

### Names carried

`carry_names.py` carries a symbol reference's names as `<ref> symbols+match:<method>`. An original symbol wins over
a BOIII name carried from the Steam build for the same function; between two symbol references, the higher
confidence, then the function closest in size (the same function, not the one that inlined it). Authored rows
always win. Result: **6,666 carried names; 6,782 named Store functions**, 5,083 of them with
Treyarch's own name from a PS4 symbol.

Three identifications the reconstruction calls through (`hks_obj_tonumber`, `R_StoreWindowSettings`,
`Live_GetConnectivityInformation`) were carried names that the stricter matcher no longer reproduces; their
differential tests fix them at those addresses, so they are now authored rows (method `behaviour`). The
reconstruction now resolves every symbol it uses (no traps).

Many BOIII names differ from Treyarch's: `DB_RegisterDevKeyServerDvars` is `DB_KeyFetch_Frame` in the PS4
symbols, `Dvar_RegisterBool` is `Dvar_RegisterBool_f`, Lua method names are lower camel case
(`UI_LuaCall_UIElement_setBlur`).

### Reconstructed functions renamed

Six reconstructed or called functions had placeholder names and now have Treyarch's, each checked beyond the
matcher (records/names.tsv has the evidence):

| va | was | now | how |
|---|---|---|---|
| 141405E50 | sub_141405E50 | CL_RegisterDvars (moved to `src/client/cl_main.cpp`) | 23 of its 27 dvar hashes registered by the PS4 function in the same order |
| 141410080 | sub_141410080 | CL_Project_RegisterDvars | CL_RegisterDvars' first call on both builds |
| 141D91AF0 | sub_141D91AF0 | R_RegisterDvars3 | its dvars the PS4 build has (41 of 48) are all R_RegisterDvars3's, same order |
| 141D976E0 | sub_141D976E0 | R_RegisterDvars7 | the same for R_RegisterDvars7 (15 of 23) |
| 142327140 | sub_142327140 | SV_FrameInternal | first named SV_Frame from Com_Frame's call order; corrected below |
| 141402E70 | sub_141402E70 | CL_RunOncePerClientFrame | same position and prototype |

### Com_Frame's callees, side by side with the PS4 Com_Frame

PS4_Beta_Ship's `Com_Frame` decompiles with Treyarch's names, so the Store one was read against it call by call.
What that settled (records/names.tsv has the evidence for each):

- `R_BeginRemoteScreenUpdate` / `R_EndRemoteScreenUpdate` (141DCD4D0 / 141DCD590) around
  `TaskManager2_ProcessTasks` (14238FA70), only while a client is connecting.
- `Cbuf_Execute` (142205310): called with `(c, clientGameStates[c].localClientNum == c ?
  clientGameStates[c].controllerIndex : -1)`, exactly the PS4 expression. That also showed the per-client array
  was misread: it is `ClientGameState clientGameStates[]` at 148DEE250 (flags at +0, then localClientNum and
  controllerIndex, the reverse of the old guess), with `lastInput` (LastInput_t) at +0x18. The old
  `cl_inputDevice`, `cl_localClientActive` (the same lastInput field, seen from CL_MouseMove) and
  `cl_inputDeviceController` (`primaryLocalClient`) are now one struct in `include/qcommon/com_clients.h`.
- `Demo_Frame` (1426D4810) with the unscaled and scaled msec.
- **SV_Frame was misnamed.** The Store `Com_Frame` has `SV_Frame` inline in its self-tick branch (kill-server
  check, `sv_running`, pause check, then `SV_FrameInternal(-1)`), and calls the out-of-line `SV_Frame`
  (142327390) in the lock-step branch. The matcher's caller propagation had paired the PS4 `SV_Frame` with
  142327140, which is `SV_FrameInternal`. Around it: `SV_WaitServer` (1423269F0), `Com_Shutdown` (14220FCF0),
  and the server fields `sv_allowSelfTick`, `sv_lastMainTickMS`, `sv_killServer`, `sv_killReason`
  (`server_t` fields on the PS4). The pause check (142325D00) is inline on the PS4 and stays unnamed.
- `SCR_UpdateScreen` is 14148CF00 (6,623 bytes; PS4 6,468), not 141485BF0: the strings the matcher used sit in
  141485BF0, which `SCR_UpdateScreen` calls last.
- `StatMon_Warning` (142247130; the PC one takes only the type), `ProcessInviteJoin` (141EEB3C0) and
  `Dvar_GetSessionModeSpecificDvarInternal` (142396BB0).

### Input types from the PS4 builds

`CL_GetMouseMovement` and `CL_MouseMove` read the same data on both builds, which fixed three guessed layouts:
`clientMouse_t mouseIn` (1440A88A8: `mouseDx[2]`, `mouseDy[2]`, `mouseIndex`; was three globals),
`kbutton_t playersKb[][49]` (14F2C6B20; the strafe and mouse-look flags were two loose byte arrays, and are
`playersKb[lc][8].active` and `[13].active` exactly as the PS4 `CL_MouseMove` indexes them), and `usercmd_s`, whose
PS4 layout puts `forwardmove`..`yawmove` at 0x38, `meleeChargeEnt`/`meleeChargeDist` at 0x3E/0x40 and the button
bits at 4, every offset the PC code uses. The reconstruction now uses fields instead of byte offsets there.

### playerState_s and clientActive_t

`CL_MouseMove` reads the client state and the predicted player state through raw offsets. The PS4 DWARF gives
both structures with member offsets (Ship: `universal/playerstate.h`, `client_mp/client_mp.h`), and every field
the PC code reads sits where the PS4 layout puts it, after two constant shifts:

- `playerState_s`: identical up to `linkFlags` (0x6E0); from `animMovement` on the PC is 0x30 bytes later
  (`animMovement.flags` 0x984, `meleeChargeDist`/`meleeChargeEnt` 0x994/0x99C).
- `clientActive_t`: `snap` 0x20 later (0x90, so `snap.ps` at 0xB0); `cgameMaxPitchSpeed`, `cgameMaxYawSpeed`,
  `cgameExtraButton_bits` and `viewangles` 0x778 earlier (0xB7D0, 0xB7D4, 0xB8B8, 0xB8C8).

The headers lay out only those parts, each at its PC offset (checked with `static_assert`), and the code reads
`cl->snap.ps.pm_flags`, `cl->viewangles[1]`, `ps->fWeaponPosFrac` and so on. The same comparison named the two
calls around them: `BG_GetWeaponADSTurnRateScalar` (1427D0FC0) and `BG_MeleeChargeShouldLockView` (142756F90).

Also from the side-by-side reading: `NetStats_Frame` (1422417C0, the same body as the PS4 one) and the PS4
`SCR_UpdateRumble`, which the PC `Com_Frame` has inline: per client, `GPad_UpdateRumbles` (1423BB860) when active
and unpaused, else `GPad_StopRumbles` (1423BB7E0).

Still unnamed among Com_Frame's callees: the PC-only fs_game/mod check helpers and 142218A60 (loads common fast
files for a mod; no PS4 function calls the same set), the time-scale step (142216EB0) and the initial-menu block
(1422170E0), both inline on the PS4, and the bindings writer (1413ED0D0, PC only).

The other placeholder functions in src/ are PC-only (D3D11 device and swap chain, raw input, window and monitor
handling, the crash reporter): the PS4 builds have no counterpart, so they keep their address names. The
community names on the rest of src/ (`I_*`, `Dvar_Init`, `CL_GetMouseMovement`, `CL_MouseMove`, `IN_Frame`,
`CL_RenderScene`, `R_GetCodeMatrix`, `Com_Frame`) are the PS4 names too.

### The time-scale step (Com_TimeScaleMsec, 142216EB0)

On the PC, Com_Frame calls 142216EB0 for the frame's scaled msec; on the PS4 the same steps are inline in Com_Frame,
so the PS4 symbols name every global it touches but not the function. The name is the IW engines' one for this step.
The steps: slow motion (g_slowmoCommon, after its delay) ramps com_codeTimeScale towards the end timescale; the scale
is dev_timescale * (com_timescale * com_codeTimeScale), or exactly 1; com_fixedtime, then com_fixedtime_float (with
s_fixedtime_frac carried, scaled while a demo plays back), then the scaled msec with g_acculMsec carried, give the
result, which is at least 1; com_timescaleValue gets the ratio. The demo test also named the demo globals: the int
compared with 2 at 1494B2DC8 (formerly unk_1494B2DC8) is demo.state, demoMain's state at +0x98 as on the PS4, with
playbackMode at +0x9C (include/demo/demo_common.h).

### The initial menu step (1422170E0)

The PC splits the end of the client side of Com_Frame into 1422170E0; the PS4 Com_Frame has it inline between the
client frames and SCR_UpdateScreen, and calls UI_CoD_SetInitialMenu out of line, which the PC inlines (under
ui_enabled, a PC-only dvar: with the UI off it calls UI_SetActiveMenu directly). The PS4 code named everything it
touches: s_runningUILevel (formerly byte_1548FD0EF; on the PS4 Com_Shutdown sets it, and the PC sets it just before
calling Com_Shutdown), R_Stream_GetProgress, Com_SetupInitialMode (142216610), s_uiScreen, and from
UI_CoD_SetInitialMenu s_luaInFrontend, s_rootData, s_fullscreenRootData (RootData is 0xB0 bytes on both) and the
model it notifies. CRITSECT_LUI is 0x3D on the PC (51 on the PS4; CRITSECT_D3D_CONTEXT is offset the same way). The
PC menu numbers are one higher than the PS4's (0x17/0x18 for 0x16/0x17). The lobby_beginPlay part (copy 1 or 2 to
the lobbyRoot.beginPlay model under s_globalModel, then reset the dvar) is PC only. Two dvars came from their hashes
(Dvar_GenerateHash: FNV-1a from 0x4B9ACE2F over the lowercased name and its terminating zero): 0x3DCBE2D1 is
ui_enabled and 0x924AC873 is lobby_beginPlay.

142207C30 had been named Lua_SetTableInt, carried from the Steam build's community name by call order. It takes one
int and returns clientGameStates[n].controllerIndex when that entry belongs to client n, else -1: it is
CL_ControllerIndexFromClientNum (the IW engines' name; the PS4 builds inline it). An authored row now names it.

### The pending common fastfile load (142218A60)

PC only. The PS4 Com_SwitchMode calls Com_LoadCommonFastFile(flags & 4) directly when its flags have 2; the PC one
(1422168D0) instead sets a pending byte and the flags and calls 142218A60, which Com_Frame also calls every frame, so a
load that cannot start while sub_142218640 reports zones still loading starts on a later frame. Under flag 8 it first
loads the mod's zone (allocFlags 0x40, freeFlags 0x140) when a mod is loaded and has the file, and then the common
fastfile load is fatal. Two of its callees are steps the PS4 Com_LoadCommonFastFile has inline at its start: the zone
size reset (1414A0B40, DB_ResetZoneSize in the IW engines) and the database sync with the in-use bytes cleared
(1414E0120). The PC XZoneInfo is 0x28 bytes (the PS4 one 0x18). The PC Com_LoadCommonFastFile takes fatal as its
second argument; the first is unused and its only caller does not set it.
