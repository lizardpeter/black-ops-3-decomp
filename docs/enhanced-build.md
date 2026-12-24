# Canonical enhanced BO3 build

The project has **one enhanced package build path** on main:

`tools/enhanced/build.py`

It does **not** modify the faithful `src/` reconstruction. Modernizations and
security corrections belong in `enhanced/`, with entries in
`records/patches.tsv`. Original game files are never committed or
distributed.

## How it gets in

Everything goes in the game folder, beside `BlackOps3.exe`. Nothing is installed in `system32` or anywhere else,
no Windows setting is changed, and the exe stays byte-identical; deleting the added files restores the game.

| File in the game folder | What it is |
|---|---|
| `XINPUT9_1_0.dll` | the loader (`runtime/loader`). The exe imports `XInputGetState`/`XInputSetState` from it, and Windows looks in the game folder first. It forwards all four of xinput9_1_0's exports to the system DLL, so controllers work as before. With `+vulkan` on the command line it also installs the Vulkan renderer (docs/vulkan.md); without it the game draws with Direct3D 11. |
| `xgameruntime.dll` | the offline GDK runtime (`enhanced/offline/xgameruntime_stub.cpp`): one local player, signed in, from the game folder's `players\profile.json` (made on the first start as "Unknown Soldier"; `+direct_player <id> <name>` takes precedence; docs/local-runtime.md) (`gdk_local_user.cpp`), with the task queue and async plumbing its operations complete through (`gdk_local_queue.cpp`, both from the MW3 repo, which uses the same GDK interface versions), and the certificate-pin query for the local Demonware service's hosts (docs/demonware.md); no Xbox account, licence, entitlement, cloud save or service |
| `recon.dll` | the enhanced build (`tools/build_recon.py --enhanced`) with its redirect table, `t7_redirects` (`tools/runtime_link.py`) |
| `winhttp.dll` | the local Demonware HTTP service (`enhanced/offline/winhttp_stub.cpp`): asynchronous WinHTTP for the Demonware auth, login-queue and Umbrella hosts only, answered in process, plus the in-process lobby (`demonware_lobby.cpp`) and datagram network with its NAT/IP discovery servers (`demonware_datagram.cpp`) (docs/demonware.md); no sockets, every other host unreachable |
| `xcurl.dll`, `libScePad.dll` | fail-closed stand-ins for the other vendor DLLs the exe imports |
| `gamechat2.dll` | an offline GameChat2: a chat manager with users but no voice, no packets and no relationships (`enhanced/offline/gamechat2_stub.cpp`). It has to succeed: the exe follows every GameChat2 call with `GameChatFailFastWithInform` and an `int3` when it fails |

What happens at startup:

1. **Before any game code** (the loader's `DllMain`, as a static import of the exe): it checks the exe (PE
   timestamp `0x67363F2A`, image size `0x1A53F000`; another `BlackOps3.exe` stops, any other program only gets
   forwarding), opens `t7_enhanced.log` in the game folder, and loads the game folder's `xgameruntime.dll` by full
   path. The exe later asks for `xgameruntime.dll` with `LoadLibraryExA(..., LOAD_LIBRARY_SEARCH_SYSTEM32)`
   (14291FC80); a module of that name is already loaded, so the loader hands back this one and the system's Xbox
   runtime is never loaded (Windows' rule for already-loaded modules; confirmed under Wine with no `xgameruntime`
   anywhere but the game folder). Then it loads `recon.dll` and checks its redirect table: the exe identity, the
   table's length, and every replaced function's first 16 bytes. Nothing is written yet.
2. **WinMain's GDK initialization** (`InitializeApiImpl` in the offline runtime, after the exe's TLS callbacks and
   before the game initializes): the game's save folder is set to `<game folder>\save` (P0029), then the loader
   chooses the renderer, Direct3D or Vulkan (docs/menus.md, P0092), and writes the redirects
   (`T7LoaderInstallRedirects`): a 14-byte `jmp [rip]` at each replaced function's entry.
3. From then on the game runs its own code except the replaced functions. In `recon.dll` a function `src/`
   reconstructs and the exe has runs the **exe's** copy (exe first); only the `enhanced/` replacements run from
   the DLL, and they reach the exe through the hybrid link's exe-return thunks (docs/obfuscation.md).

Any failure (unknown exe, missing or wrong DLL, a replaced function that changed) ends the process with
`ERROR_DLL_INIT_FAILED` and says why in `t7_enhanced.log`.

Checks before anything ships (the build fails otherwise): each replaced function is long enough for the jump
(`.pdata`, or a leaf function and its int3 padding), no branch in the exe lands inside its first 14 bytes, nothing
reachable from a replacement is a trap (an exe function or datum the build doesn't identify yet), and the package's
table matches the pinned exe (`tools/enhanced/build.py` `check_redirects`, again in `verify.py`).
`tests/direct/loader.py` checks the loader's exports, imports and exe identity.

**Anti-tamper.** A modified exe on disk faults in the Store build's TLS callback (docs/native-launch.md, run 2). The
loader changes nothing on disk, and the in-memory jumps are written after the TLS callbacks have run; a test that
patched an unused function before them (from the loader's `DllMain`) did not trip it either. The Store build does
have run-time anti-debugging (a thread that tests `ThreadHideFromDebugger`); see docs/native-launch.md.

## Build

Install the repository's existing Clang/LLVM/lld-link/pefile toolchain and
provide a legitimate original Store executable matching `target.toml`.
First create the enhanced hybrid reconstruction:

```sh
T7_ORIGINALS=.work/originals python3 tools/build_recon.py \
    --build BlackOps3_MSStore --enhanced
T7_ORIGINALS=.work/originals python3 tests/enhanced/run.py
python3 tests/direct/run.py
python3 tests/security/offline_boundary.py
```

Then build **one** component-audited package:

```sh
python3 tools/enhanced/build.py \
    --original .work/originals/BlackOps3_MSStore.exe \
    --recon build/BlackOps3_MSStore/enhanced/recon.dll \
    --out build/BlackOps3_MSStore/enhanced-package

python3 tools/enhanced/verify.py \
    build/BlackOps3_MSStore/enhanced-package
```

The builder refuses unknown EXEs, missing reconstruction or source-link
tables, unreviewed component dependencies, pre-existing output directories,
and unresolved expected shim exports. It records SHA-256 and byte lengths
for every packaged binary and source provenance table. It records hybrid
unresolved-symbol counts without hiding them. A successful build is
**not** evidence that game hooks are installed.

No original executable is added to GitHub releases or published CI artifacts.

For component-only CI checks without game assets:

```sh
python3 tools/enhanced/build.py --components-only --out /tmp/t7-components
python3 tools/enhanced/verify.py /tmp/t7-components
```

## Isolated Wine diagnostic

Stage the startup assets beside the exe in the package (`tools/enhanced/fetch_startup.py`, then
`tools/enhanced/stage_assets.py`) and run the package folder as the game folder:

```sh
python3 tools/enhanced/run_wine.py \
    --package build/BlackOps3_MSStore/enhanced-package \
    --game build/BlackOps3_MSStore/enhanced-package \
    --prefix .work/t7-private-wine \
    --out .work/t7-enhanced-run \
    --seconds 120 --player-name LocalPlayer
```

The launcher verifies the package, refuses a prefix whose `system32` holds an `xgameruntime.dll`, and launches through
`tools/offline/wine_run.py`, whose inherited seccomp policy refuses IPv4, IPv6 and packet sockets (AF_UNIX and netlink
stay: Wine's own IPC and its interface list, which the game's local host lookup at startup needs; without netlink
that lookup never returns). Under Wine the loader and `winhttp.dll` need `xinput9_1_0=n,b;winhttp=n,b`, because Wine
prefers its own builtin copies; Windows doesn't.

The console goes to the debugger output (P0030): `+debugstr` in the Wine log shows the whole startup.

Two more things the Wine host needs, both because the game uses them at startup: its own host name must resolve
locally (`/etc/hosts`; the sandbox refuses DNS), and Wine's Media Foundation needs GStreamer's H.264 decoder
(`gstreamer1.0-libav`) for the intro video, or startup waits after FS_Startup. The CI probe
(`.github/workflows/bo3-startup-smoke.yml`) sets up both and fails unless the redirects are written, the save
folder is set and the core fastfiles load.

This is a **diagnostic** on a software GPU, not a validated playable release.

## Where it stands

Measured under Wine (local runs and the CI probe), with the loader and the 60 redirects active:

- the GDK fatal gate, the save-folder error and the old "pre-fastfile stall" are gone. That stall had two causes:
  the save-folder error's dialog (P0029), and the CI sandbox refusing netlink, which hung Wine's `gethostbyname`;
- every startup fastfile loads, sound banks included: `core_pre_gfx`, `core_patch`, `core_gfx`, `core_post_gfx`,
  `core_ui`, `core_common`, `core_specialists`, `core_frontend_patch` and `core_frontend` (each with its `en_` zone);
- then the front end starts (`core_frontend`), its local server and client connect, and the title screen draws:
  the build number, "Press ENTER to Start" and the copyright. Pressing Enter shows the loading spinner, which stays
  (what it waits for is the next thing to find);
- the 3D scene behind the title stays black under Wine on a software GPU: Wine's Direct3D-to-OpenGL layer can't compile
  many of the game's shaders on llvmpipe (`textureLod` on a `samplerCubeArrayShadow`). The 2D interface draws.

The title screen needs the texture packs and the logo video, which aren't in the startup set (`zone/base.xpak`
15.5 GB, `zone/initial.xpak` 8.9 GB, `zone/core_specialists.xpak` 7.5 GB, `video/BO3_Global_Logo_LogoSequence.mkv`):
too big for the CI runner, so the probe stops at the front end's start.

Four things stopped startup before this, all fixed:

- the hybrid link emitted the exe-first thunks after the thread-local block without switching back to `.text`, so
  91 of them sat in a non-executable data section and the first call into one faulted (fixed in
  `tools/build_recon.py`, which now also refuses a build where any hybrid function is outside executable code);
- the GameChat2 stand-in failed `ChatManagerInitialize`, and the exe fail-fasts on that;
- P0049's `CL_ConnectionlessPacket` handed the game's dispatcher the sender through a copy aligned to 8, where the
  Win64 ABI wants 16 and the game's code loads it with `movaps` (1413F8BDA): an access violation, then a stack
  overflow in the exception handlers. The copy is now aligned (`tests/enhanced/test_cl_connectionless.py`);
- with no signed-in user, the player's id was 0 and the session "anonymous": the front end's server opened its netchan
  channel to the client under the anonymous id (DEADFA11), the client acknowledged under its own id (0), the server
  never matched the acknowledgement of its first reliable message (the game state), and with that message still
  pending (`client->pending`, its event never set) it sent no snapshot: EXE_ERR_SERVER_TIMEOUT after about 150 s, then
  the front end restarted, in a loop. The offline runtime now signs in the local profile, so both ends use its id.

The startup assets are pinned in `records/bo3-startup-r2.tsv` (54 files, about 3.8 GB). Running locally under Ubuntu's
Wine 9.0 also needs `/run/user/<uid>` to exist: without it, its wineserver aborts at start (`free(): invalid
pointer`).

Wine 12 (WineHQ's `winehq-devel` for Ubuntu 24.04, run with `--wine /opt/wine-devel/bin/wine` and a fresh prefix):

- it starts every process through its i386 preloader, which opens its wineserver socket with `socketcall`, whose
  family a seccomp filter can't read. `tools/offline/wine_run.py` now puts the game in a network namespace of its own
  (no reachable address at all) and only there lets i386 `socketcall(SYS_SOCKET)` through; its explicit two-ABI filter
  keeps every other rule (no IPv4/IPv6/packet sockets, no io_uring, no x32) and `--self-test` checks the namespace;
- it relocates the exe (ASLR), which found `T7ExeCall`'s hard-coded return gadget (docs/hybrid-link.md, "Checks");
- its OpenGL backend fails the same shaders (148 here): wined3d's GLSL backend packs a cube-array shadow sample's
  reference into the coordinate (`textureLod(samplerCubeArrayShadow, vec4(coord.xyzw, ref), 0)`, five components),
  where GLSL takes it as a separate argument. A one-function patch to wined3d (`sample_c`/`sample_c_lz` on
  `TEXTURE_CUBEARRAY`: `texture(s, P, ref)`, or `textureLod(s, P, ref, 0.0)` with EXT_texture_shadow_lod), built as
  just `wined3d.dll` from the 12.0-rc2 source, compiles all of them. With it, on llvmpipe, the title screen and its
  3D scene render fully (after several minutes), and so do the menus' dialogs. The game then needs more than the
  VM's 8 GB: a swap file. The Vulkan backend on lavapipe is slower still.

Still open: the menu on screen, native Windows, engine hosting for local play, and the security parity work in
docs/security.md.

## Source-linked in-process bridge

The private-Wine GDK shim now **attempts to load** the packaged `recon.dll`
from the executable directory, validates a fixed `T7EnhancedReconProbe`,
and forwards GDK dispatch observations to the reconstructed
`T7EnhancedObserveGdkDispatch` source. This creates a concrete, read-only
in-process execution path from original GDK calls to enhanced source.
The diagnostics distinguish `RECON_IN_PROCESS`, probe success and actual
callback execution. Neither a module-load success nor a callback proves
the renderer, menus, gameplay, native Windows startup, or other
engine entrypoints have been overridden.
