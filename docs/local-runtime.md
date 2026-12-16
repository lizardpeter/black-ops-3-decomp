# BO3 offline runtime and direct-play integration

This project preserves two fundamentally different surfaces. **The retail EXE is not a custom service emulator**,
and the enhanced build must not forge Xbox users, licensing, entitlements, or vendor tokens.

## Current verified state

- The original Store EXE (SHA-256 pinned in `target.toml`) launched under isolated Wine, and a GDK replacement
  in the prefix's `system32` passed the initial Xbox runtime fatal gate without modifying the EXE.
  Startup stalled before opening `zone/*.ff`; no menu, game load, or multiplayer join has been verified.
- The old patched-PE `tools/offline/package.py` experiment fails in a TLS anti-tamper callback; it is not
  the selected launch route and **must not** be reported as a working package.
- `enhanced/offline/xgameruntime_stub.cpp` now traces at most 128 GDK query arguments and candidate caller RVAs to the debugger, never
  player names/tokens and never the IID data; it reports unavailable APIs with `E_NOTIMPL`, clearing the output
  pointer. The replacement imports reviewed Kernel32 loader/diagnostic functions and Winsock (for explicitly started private UDP); no GDK initialization socket is intentionally opened.
- `enhanced/direct/profile.cpp` and `startup.cpp` validate a local, user-generated 64-bit identity and
  name. It comes from a single `+direct_player <16hex> "<name>"` argument when there is one (the diagnostic
  launcher's). Otherwise it comes from the game folder's `players\profile.json` (`profile_file.cpp`, P0059): the
  first start makes it, with a random id and the name "Unknown Soldier", and later starts read it. This is
  independent, not an XUID or XUser.

## The player's name

The Store build takes the player's name only from the signed-in user's gamertag (`XUserGetGamertag`); it registers
no `name` dvar. So the name lives with the local runtime's user, which is the profile above. The menus' player
card, lobbies, the scoreboard and what peers are told all get it through the game's own calls, with nothing in
the game changed for it.

To rename the player, close the game and edit `"name"` in `players\profile.json`: 1 to 31 letters, digits,
spaces, `_` or `-`, not starting or ending with a space. The id must stay as it is: it is the player's identity in
sessions and the local Demonware service.

- A name that breaks those rules keeps the id, and the player is "Unknown Soldier" for that run.
- A file that isn't a profile at all means no player.
- Neither kind of file is ever rewritten, so a typo costs nothing but the name.
- An in-game way to change the name would need the runtime to report a gamertag change to the game
  (`XUserRegisterForChangeEvent`). That isn't done yet.
- `enhanced/direct/transport.cpp` is an isolated IPv4 UDP implementation with numeric endpoints, bounded
  payloads, framing, checksums, explicit peer selection, and no DNS or vendor infrastructure.
  **It has NOT yet been wired into BO3's engine packet send/receive and session admission. The Win32 transport initializes Winsock once per process (rather
than leaking per-session WSAStartup references).**
- The canonical enhanced package now bundles the verified original EXE, reconstructed enhanced DLL, offline GDK, XCurl and WinHTTP components plus source provenance. The GDK shim attempts an in-process source-linked reconstruction probe; full game-engine hooks and local matches remain unverified.

## Build and check, without game assets

```sh
python3 tests/direct/run.py
python3 tools/offline/build_gdk_stub.py --out build/BlackOps3_MSStore/gdk-stub
python3 tests/direct/gdk_stub.py --dll build/BlackOps3_MSStore/gdk-stub/xgameruntime.dll
```

The stub is only for an isolated Wine prefix, using legitimate original game files. Never install it into the
real Windows system directory. The local transport's tests exercise two real loopback UDP sockets and malformed
packets without connecting to the internet.

## Remaining critical path

1. Trace which GDK `QueryApiImpl` calls precede the first FastFile open; re-run the existing
   `tools/offline/wine_run.py` under its AF_UNIX-only seccomp sandbox with the newly built stub. Evidence must
   come from an actual run; these source changes do not show the startup stall is solved.
2. The GDK shim now attempts to load the packaged `recon.dll` and run a small source-linked GDK observation callback without changing the guarded Store PE. This is a first in-process enhanced boundary, **not** the game's packet, rendering, menu or frame-function integration.
3. Map BO3's actual multiplayer address/message layouts and exact entrypoints, then bridge the local UDP
   transport and identity into BO3's command/session flow. Do not borrow Ghosts' absolute addresses or netadr
   layout guesses. Keep original direct game UDP isolated from third-party services.
4. Validate Windows startup with legitimate complete assets, on real hardware, with outbound traffic blocked
   and controlled logs. Only then claim menu success, map load, or successful local join.

The independent profile is intentionally self-asserted. It cannot be used as proof of online authentication.

## Capturing bounded Wine startup evidence

The existing `tools/offline/wine_run.py` now includes `+debugstr` by default and prefers the
prefix-local `xgameruntime` shim. A run produces both the raw `wine.log` and a derived
`startup.json`. Only observed GDK markers appear in the derived trace; it never treats
initialization as proof of FastFile or menu progress. Stable custom player IDs and names are
redacted from `result.json` command arguments; review the **raw** Wine log before sharing.

```sh
python3 tools/offline/startup_trace.py --log path/to/wine.log
```

The reduction code is independently tested using synthetic log lines. Those tests do **not**
constitute a Wine run or native Windows test.

## Standalone XCurl boundary

A no-network `xcurl.dll` shim now exports the 17 names imported by the pinned Store
binary, without importing any vendor, Winsock or HTTP libraries. Build it with
`tools/offline/build_vendor_stubs.py`; CI audits the exports. It returns errors,
not fabricated HTTP or identity results. This applies only if staged in an isolated
runtime where the EXE actually loads it. It does not address direct WinHTTP calls,
inlined Demonware code, or native Windows GDK startup.

## One reproducible Wine diagnostic stage

For a **private initialized Wine prefix only**, `tools/offline/stage_wine.py`
verifies the exact original Store EXE hash, audits both replacement DLLs, stages
an unmodified EXE with an app-local no-network XCurl DLL in a **new output
directory**, and installs the stub GDK DLL in that prefix's `system32`.
The prefix must contain a real Wine registry and cannot contain symlinked
Windows directories. An existing different GDK DLL is never overwritten.

This older diagnostic is **not** the canonical enhanced launcher; use `tools/enhanced/run_wine.py` and the package for the source-linked reconstruction experiment. The legacy staging tool makes the prior GDK initialization
experiment repeatable without editing PE `.text` or modifying an installed
Windows runtime. Run `tools/offline/wine_run.py` with the staged EXE and the
real game's asset folder, then inspect `startup.json` and `wine.log`.

## Unified in-process enhanced-local component

The offline GDK replacement now compiles **the local profile, direct UDP,
keyed v3 directional authentication and replay-window implementation** from
`enhanced/direct/` into the DLL that the Store executable loads during GDK
initialization in a private Wine prefix. This avoids relying on an omitted
sidecar to make the enhanced local APIs available. GDK startup itself never
opens a network socket. Winsock is imported solely for explicit local UDP
operations.

`T7EnhancedCapabilities()` reports compiled local primitives; the deliberately
separate `T7EnhancedEngineIntegrated()` returns **0** until the original T7
packet send/receive, admission and menu hooks are integrated and verified.
A loaded DLL is not a playable game or whole-process vendor isolation.

## Fail-closed WinHTTP alongside XCurl

The canonical enhanced package includes an app-local `winhttp.dll` shim
covering all 16 WinHTTP imports inventoried from the pinned Store build.
It rejects sessions and requests with explicit errors and clears the documented
out-length/byte-count parameters. The shim is **not installed system-wide**;
its import/export structure is checked during packaging. The remaining
Microsoft GDK, GameChat2, native broker and inline service paths have not all
been eliminated. In particular, this is not a claim of process-wide egress
isolation, and the engine must be observed to confirm which DLLs it loads.

## Current GDK-to-reconstruction observations

The `xgameruntime.dll` shim now attempts to load the package's app-local
`recon.dll` and verify its source-linked probe. Its read-only GDK dispatch
observer forwards bounded arguments and original-image caller RVAs into
enhanced source. `tools/offline/startup_trace.py` distinguishes a loaded
reconstruction, an executed callback, and a load failure, without
misrepresenting any of those as original engine network/menu hooks.
The separate `tools/enhanced/verify.py` also audits the symbol/hybrid/patch
tables and exact package SHA-256 values. These remain startup investigation
tools, not native gameplay evidence.


## GUID-correct GDK startup triage

See [GDK startup triage](gdk-startup-triage.md). The factory arguments are COM
GUID pointers, not numeric API IDs. The single canonical enhanced Wine launcher
supports an opt-in `--local-feature-interface` for a documented, offline-safe
feature availability interface, and `--trace-files` to compare pre-menu
FastFile path mentions. Neither option proves a menu has loaded.
