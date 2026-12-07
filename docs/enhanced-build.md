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
| `XINPUT9_1_0.dll` | the loader (`runtime/loader`). The exe imports `XInputGetState`/`XInputSetState` from it, and Windows looks in the game folder first. It forwards all four of xinput9_1_0's exports to the system DLL, so controllers work as before. |
| `xgameruntime.dll` | the offline GDK runtime (`enhanced/offline/xgameruntime_stub.cpp`): no Xbox user, licence, entitlement, cloud save or service |
| `recon.dll` | the enhanced build (`tools/build_recon.py --enhanced`) with its redirect table, `t7_redirects` (`tools/runtime_link.py`) |
| `xcurl.dll`, `winhttp.dll`, `gamechat2.dll`, `libScePad.dll` | fail-closed stand-ins for the other vendor DLLs the exe imports |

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
   writes the redirects (`T7LoaderInstallRedirects`): a 14-byte `jmp [rip]` at each replaced function's entry.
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

Measured under Wine (local runs and the CI probe), with the loader and the 42 redirects active:

- the GDK fatal gate, the save-folder error and the old "pre-fastfile stall" are gone. That stall had two causes:
  the save-folder error's dialog (P0029), and the CI sandbox refusing netlink, which hung Wine's `gethostbyname`;
- FS_Startup, then `en_core_pre_gfx`, `core_pre_gfx`, `en_core_patch`, `core_patch`, `en_core_gfx`, `core_gfx`,
  `en_core_post_gfx`, `core_post_gfx`, `en_core_ui` and `core_ui` load (their sound banks too);
- startup then stops on missing files, not code: `zone/snd/en/core_post_gfx.en.sabs` and
  `zone/snd/all/core_post_gfx.all.sabs` are not in the R2 upload (`Com_ERROR: sound bank - name: core_post_gfx.en ...
  failed to load`). The menu needs the complete install's `zone/snd`.

Still open: the menu itself, native Windows, engine hosting for local play, and the security parity work in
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
