<h1 align="center">Black Ops III · T7 PC Decompilation</h1>

<p align="center">
  <b>Faithful C++ reconstruction</b> · <b>Enhanced PC runtime</b> · <b>Native Vulkan</b>
</p>

<p align="center">
  <a href="#current-status"><b>Status</b></a> ·
  <a href="#enhanced-build"><b>Enhancements</b></a> ·
  <a href="#renderers"><b>Rendering</b></a> ·
  <a href="#cpu-simd"><b>CPU &amp; SIMD</b></a> ·
  <a href="#performance"><b>Performance</b></a> ·
  <a href="#patch-catalog"><b>All patches</b></a> ·
  <a href="#security"><b>Security</b></a> ·
  <a href="#roadmap"><b>Roadmap</b></a> ·
  <a href="#build-and-test"><b>Build</b></a>
</p>

We're reconstructing **Call of Duty: Black Ops III** (T7, PC x64) in C++ and using that work to improve how it
plays on modern PCs. The primary enhanced runtime target is the **Microsoft Store release**. Steam and
symbol-rich PS4 reference builds contribute to the analysis; their function inventories are tracked separately.

| Build | What it does |
| --- | --- |
| [**Faithful**](src/) | Reproduces original behavior, including bugs. Original and reconstructed functions are compared with identical inputs. |
| [**Enhanced**](enhanced/) | Replaces selected functions with deliberate fixes and modernizations. Each recorded patch has a scope and test record in the [patch ledger](records/patches.tsv). |

Both still use the original executable for functions not reconstructed yet. You need your own legitimate matching
game installation; original executables and game assets are not distributed in this repository.

> [!IMPORTANT]
> **Front-end validation, not a playable release.** The enhanced Store runtime reaches the online main menu with
> DX11 and native Vulkan under Wine. No multiplayer, Zombies or campaign map has yet been validated;
> the matching Store content is required. Native Windows, physical GPU performance, and real-driver latency validation
> are outstanding.

## Current status

Snapshot of the [generated reconstruction status](STATUS.md) on 30 December 2026, covering the Store target.
The generated ledger is authoritative; these numbers are not a claim of a standalone executable or byte-identical rebuild.

| Metric | Store x64 |
| --- | ---: |
| Known functions | 42,236 |
| Reconstructed (compiles or better) | 2,529 |
| Recorded matches | 2,297 |
| Other identified upstream-library functions | 1,415 |
| Total identified source (reconstructed + other library functions) | 3,944 (9.3% of known functions) |
| Enhanced patch records | 111 (P0001–P0111) |

The latest faithful reconstruction batches include substantial engine work across animation, audio and graphics:

- **Animation:** DObj hierarchy and base poses, weighted/additive pose blending, packed animation channels,
  root motion, sparse key searches, tree allocation and goal weights, and the animation free list.
- **Rendering:** scene model LOD, BSP camera and sun-shadow worker submission, surface sorting and G-buffer, lit,
  sonar, transparency/OIT passes, SSAO and water simulation.
- **Audio:** FLAC decoder, streamed read and completion paths, voice allocation, mixer blocks, sound command queues,
  listener and entity updates, playback timing, and shutdown.
- **UI and input:** UI model hunk, subscriptions, Lua callbacks, controller hotplug, trigger/analog scaling and button translation.

These are faithful-source reconstruction and verification milestones, not claims that every recovered function
has already replaced the retail executable's version in gameplay. See [verification](docs/verification.md) and
[generated subsystem counts](STATUS.md).

## Enhanced build

| Feature | Stock | Enhanced |
| --- | --- | --- |
| Rendering | Direct3D 11 | Enhanced DX11 or [native Vulkan](docs/vulkan.md), selectable at startup |
| Mouse | Game-specific sensitivity, affected by zoom/FOV and optional filtering | Raw input, MW2019 sensitivity units, double-precision view accumulation |
| Keys | Frame-based timing | Millisecond key timing, input sampled after the frame's wait |
| Frame pacing | Integer-millisecond cap | Precise performance-counter limiter, high-resolution wait and short spin |
| Refresh rate | Dvar limited to 240 Hz | No upper refresh-rate dvar limit; choose any available monitor mode |
| Presentation | Original DXGI swapchain and window-thread handoff | DXGI flip model, tearing and render-thread presentation; native Vulkan swapchain |
| Latency | Original queue and input path | Late latch Off/CPU/GPU, waitable frame-latency control, Vulkan Reflex and Anti-Lag 2 |
| CPU | Original scalar/packed routines | Targeted AVX2 and SSE2 animation, visibility and physics kernels |
| Graphics uploads | Full shared constant buffer on changes | Vulkan shader-aware constant upload and descriptor reuse; Resizable BAR uploads |
| FOV and settings | Original limits and hardware presets | Wider FOV, persistent scale, modern native-resolution defaults, motion blur off |
| Audio | WASAPI with approximately 25 ms of queued sound | IAudioClient3 shorter period, adaptive queue, Pro Audio scheduling and safer shutdown |
| Console | Mod required | Developer console on `~`, known dvar names and command completion |
| Profiles | Official platform services | Local profile, saves, settings and in-process Demonware service |
| Libraries | Older bundled library versions | Updated compression, image, audio, hashing, crypto and JSON libraries |
| Security | Original validation behavior | Expanded parser, bounds, sender and file validation; review remains incomplete |

### Modern defaults and input

- [**Mouse sensitivity**](docs/input-sensitivity.md): P0011 uses `m_mouseSensitivity × 0.0066°` per relative mouse
  count, including ADS, at any FOV/speed. Default sensitivity is 1.5. P0012 keeps pitch and yaw in double precision
  across frames to avoid accumulating float rounding errors.
- [**Input timing**](docs/input.md): event-driven raw input and window threads (P0013, P0014), keys and mouse
  button events processed after the frame-latency wait (P0020), key durations tracked to the millisecond (P0105).
- [**FOV**](docs/fov.md): `cg_fov_default` 60–120, corrected hip-fire lens FOV and persistent
  `cg_fovUserScale` (0.2–2, default 1.6). Fresh profile uses 81 × 1.6, approximately 119.7° horizontal at 16:9
  (P0015, P0016, P0051, P0102).
- [**Defaults**](docs/defaults.md): first-run native resolution, highest available refresh in exclusive fullscreen,
  240 FPS cap or higher refresh where supported, V-Sync and motion blur off, full render resolution and best
  stock preset on GPUs with about 6 GB or more. Existing saved preferences take precedence.
- [**Refresh rate**](docs/refresh-rate.md): P0009 removes the original 240 Hz upper bound entirely; P0010 lists
  refresh rates across the complete monitor-mode inventory. **Display refresh is separate from rendering FPS**:
  P0034 still waits for the millisecond clock to advance, so true submillisecond gameplay frames remain future work.
- [**Console and menu settings**](docs/menus.md): `~` opens the console without a mod (P0101), with completion for
  commands and 2,303 identified dvar names; settings persist in `players/config.ini`, reset with the stock graphics
  settings, and the build-number overlay is off by default.

## Renderers

The enhanced DLL contains **two rendering backends**, not a DX11 translation layer. Vulkan is a native
implementation of the game's graphics device layer, built around Vulkan 1.3 and the original T7 engine's
graphics semantics. The choice occurs at startup. **A native DX12 backend is on the roadmap, not implemented
on main.** See [renderer design](docs/vulkan.md) and [renderer selection](docs/menus.md).

| Capability | Enhanced DX11 | Native Vulkan |
| --- | --- | --- |
| Store front end | Validated in Wine | Validated in Wine |
| Default | Yes | Selectable |
| Graphics device | Direct3D 11 | Native Vulkan 1.3 |
| Shaders | Original compiled DXBC | In-house DXBC → SPIR-V converter |
| Presentation | DXGI flip/tearing where supported | Native Vulkan swapchain, exclusive mode implemented |
| Frame queue | DXGI waitable object where supported | Frame synchronization and latency pacing |
| Late latch | Off or CPU | Off, CPU or GPU |
| NVIDIA Reflex / Boost, AMD Anti-Lag 2 | — | Implemented where extensions are available |
| Resizable BAR upload memory | — | Automatic when supported |
| Shader-aware constant uploads | — | P0110 |
| Disk shader and pipeline cache | — | Vulkan-specific caches |
| HDR10 / native DX12 | Not implemented | Not implemented |

Choose **Options > Graphics > Advanced > Vulkan Renderer**, restart, or launch with `+vulkan`.
`+direct3d` explicitly selects DX11. The startup selector (P0092) also handles failed Vulkan initialization
and a previous launch that ended before displaying 100 frames. Real Windows GPU parity remains unverified.

### Vulkan architecture

- Native resource creation, allocation and retirement, dynamic rendering, descriptor sets, pipeline caching,
  draw and compute command recording, image layouts and synchronization, and swapchain/presentation.
- Pipeline identities combine shaders, vertex layout, target formats and rendering state. Dirty-state tracking
  avoids unnecessary operations; descriptors are rebuilt only when needed.
- **P0107:** if the driver exposes suitable device-local host-visible memory, frame constants and dynamic
  vertices/instance data can be uploaded straight into GPU memory through Resizable BAR, capped at one eighth
  of VRAM. Other devices retain the host-memory path.
- **P0110:** the renderer reads each shader's declared constant-buffer ranges, uploads only changed data it
  actually consumes and reuses existing descriptor sets via dynamic offsets. No degradation of image quality is
  intended; native in-map performance is not measured yet.
- Converted SPIR-V shaders and driver-compatible compiled pipeline data are cached in the game's `cache/`
  folder. Cache versions and checksums control invalidation; the renderer does not require a runtime D3D translation layer.

### Shader validation

The available fastfiles contain 11,955 shader entries representing **1,832 unique shaders**:
1,106 pixel, 225 vertex, 500 compute and one geometry shader. All 1,832 convert and pass SPIR-V validation.
Pixel, vertex-instruction and compute comparisons against the independent vkd3d-shader reference agree
within floating-point tolerances. The geometry shader was validated but not executed; vertex-instruction
tests do not replace complete rasterization tests. Hull/domain shaders and missing map-zone shaders are not
covered. See [full converter and device test boundaries](docs/vulkan.md#what-exists-and-how-it-was-checked).

### Presentation and late input

- **P0017, P0018, P0019, P0020:** DXGI flip discard, tearing support, render-thread presentation,
  single-frame queue target (with capability/AFR exceptions), and waiting before the main thread samples input.
- **P0034:** high-resolution QPC frame deadlines, waitable timers plus a short final spin; no rounded integer
  FPS cap error or catch-up burst. Gameplay still advances on the original millisecond clock.
- **P0021, P0106, P0111:** [late latch](docs/late-latch.md) turns the view using raw mouse reports that arrived
  after the initial frame sample. Off/CPU/GPU are selectable; GPU is the default with Vulkan and falls back to CPU
  with Direct3D 11. Eligible views have an expanded culling margin, motion-vector/reprojection corrections and
  preserved weapon-view behavior. Scripted views and other restricted camera paths are excluded.
- **P0103:** [Vulkan low-latency modes](docs/low-latency.md) implement NVIDIA Reflex/Boost, AMD Anti-Lag 2
  and built-in CPU/GPU pacing. The automatic mode selects supported extensions or the built-in path.
  Intel XeLL would require a DX12 backend. These modes have not been exercised on the vendors' actual GPUs.
- **P0104:** fixes monitor enumeration, white level, focus/priority, DPI awareness and Vulkan fullscreen monitor changes.

## CPU SIMD

[CPU math implementation and tests](docs/cpu-simd.md) · **P0061–P0065: seven Store CPU routines**.
These optimizations operate independently of the selected graphics API.

| Patch | Hot path | Implementation |
| --- | --- | --- |
| P0061 | Weighted quaternion/translation accumulation | Eight-wide AVX2 dense batches, preserving arithmetic order, sparse masks and overlap |
| P0062 | Box visibility | Four planes per SSE2 group, exact rejection rule and scalar early tails |
| P0063 | Additive skeletal animation | AVX2 pose composition; preserve delta writes, normalization, mask order and partial overlap |
| P0064 | Effect segment visibility | SSE2 plane batches with scalar early rejects |
| P0065 | Physics force and torque | Packed XYZ, consecutive-body reuse; preserve original queue order |

BO3 currently probes AVX2 and OS YMM support once and uses cached dispatch for dense pose batches;
scalar/short/sparse and overlap paths remain, and visibility/forces still use SSE2. **This is not yet BO2's
mandatory AVX2-only runtime model.** Wider SIMD and elimination of avoidable per-call ISA dispatch belong on the
roadmap rather than being counted as complete.

The native CPU harness checks 6,000 weighted-pose cases, 6,000 additive cases, 16,000 box tests, 16,000 segment
tests and 2,000 physics queues in both dispatched and scalar-animation builds, with separate Win64 differential
tests against the original. These are verification workloads, not measured game FPS.

```sh
python3 tests/cpu/run.py --bench
python3 tests/cpu/run.py --sanitize
T7_ORIGINALS=.work/originals python3 tests/enhanced/run.py -k cpu_
```

## Audio and local services

### Sound

[Sound output](docs/sound.md): BO3's original game audio already uses WASAPI. P0108 modernizes it using
IAudioClient3's shortest workable shared-mode period, an adaptive buffering margin and the Windows Pro Audio
thread class. The game still mixes blocks of 256 frames at 48 kHz. P0109 waits for the mixer and streaming threads
to shut down (including when no audio device exists), rather than leaving them active during teardown.

P0057 leaves system microphone levels and mute settings untouched; P0058 applies mute to the game's voice queue.
The local GameChat2 stand-in does not carry voice. BO2's Opus transport and 64-frame mixer are **not** BO3 features yet.

### Profiles and offline services

The [local Demonware service](docs/demonware.md) operates in-process, with local profile identity and saves.
The [local runtime](docs/local-runtime.md) stores `players/profile.json`, first creating a persistent local ID and
default name; settings live in `players/config.ini`. The original Store executable is unchanged on disk.

P0022, P0025, P0027 and P0028 include a separate authenticated direct-UDP transport experiment and replay defense.
That is **not** an integrated public matchmaking service or validated multiplayer network implementation; the
normal offline package is local-only. BO2's online server, accounts, friends and leaderboards are not present in BO3.

## Performance

### Measured development improvements

The following figures are from the documented Wine/software-driver experiments, not a physical Windows GPU
benchmark. Each comparison uses its own test workload.

| Measurement | Before | Enhanced |
| --- | ---: | ---: |
| Main-menu shared constant bytes uploaded (171 draws, 79 dispatches, P0110) | 225 KB | 51 KB |
| Constant-buffer copies | 129 | 115 |
| Descriptor sets | 372 | 280 |
| Record 3,000 dispatches with new constants (software-driver microbenchmark) | 9.8 ms | 0.7 ms |
| 1,832 cached shaders (unpacked vs packed) | 269.5 MB | 25.5 MB |
| Startup shader conversion vs cached load (1,229 shaders) | ~2 s | ~0.4 s |
| Mean observed sound-server queue (Wine/PulseAudio, 50 readings each) | 18.6 ms | 9.7 ms |

[P0110 and shader-cache measurements](docs/vulkan.md#the-design) · [Audio measurement and queue model](docs/sound.md#what-was-tested)

The dispatch result is a synthetic software-driver test; the audio measurement is queue duration, **not** total
input-to-speaker latency. Neither proves a similar improvement in game FPS or click-to-photon latency.

### Native Windows benchmarks

| Metric | Stock DX11 | Enhanced DX11 | Enhanced Vulkan |
| --- | ---: | ---: | ---: |
| Average FPS | Pending | Pending | Pending |
| 1% low FPS | Pending | Pending | Pending |
| p99 frame time | Pending | Pending | Pending |
| CPU time at matched FPS cap | Pending | Pending | Pending |
| Click-to-photon latency | Pending | Pending | Pending |
| Cold/warm map loading and VRAM usage | Pending | Pending | Pending |

First obtain matching Store map content and validate both native paths. Compare the same fixed route, resolution,
quality, display mode, FOV and V-Sync/queue policy on a physical GPU; record driver, build and frame captures.
Run uncapped for throughput and at a shared sustainable cap for latency and CPU usage. Optical latency needs a
hardware sensor or high-speed camera, not just a Present call timestamp.

## Patch catalog

The [complete ledger](records/patches.tsv) contains **111 records**, P0001 through P0111. The grouped index below
covers every record, including isolated experiments, and links to the corresponding technical documentation or tests.
A recorded patch is not the same as native hardware/gameplay validation.

<details>
<summary><b>Input, presentation, display and settings</b></summary>

| Patches | What changed |
| --- | --- |
| P0009, P0010 | Remove refresh-rate dvar cap and enumerate modes at the selected resolution. |
| P0011, P0012, P0013, P0014 | MW2019 sensitivity units, double-precision mouse accumulation, event-driven mouse and window processing. |
| P0015, P0016, P0051 | Wider FOV, lens correction and persistent FOV scaling. |
| P0017, P0018, P0019, P0020 | Flip presentation, waitable latency queue, render-thread present and late input sampling. |
| P0021, P0106, P0111 | CPU/GPU late latch, view/motion-vector correction and selectable three-mode setting. |
| P0033, P0034 | Default V-Sync off; exact frame deadlines. |
| P0052, P0060, P0090, P0091 | Clean build overlay, persistent enhanced settings, native menu rows and reset support. |
| P0092 | Startup DX11/Vulkan selection and recovery. |
| P0101, P0102 | Developer console/completion and modern first-run graphics/input defaults. |
| P0103, P0104, P0105 | Vulkan low-latency integrations, monitor/focus/white-level repairs, millisecond key durations. |

[Input](docs/input.md) · [presentation](docs/presentation.md) · [refresh rate](docs/refresh-rate.md) · [menus](docs/menus.md)

</details>

<details>
<summary><b>CPU and renderer optimizations, rendering fixes</b></summary>

| Patches | What changed |
| --- | --- |
| P0061, P0062, P0063, P0064, P0065 | SIMD pose blend, box and effect clipping, additive animation and physics accumulation. |
| P0069, P0070, P0071 | Correct stale geometry shader, dynamic tess vertex buffer bounds and state-object creation. |
| P0073, P0074 | Check constant-buffer mappings; clamp sampler quality indices. |
| P0076, P0077 | Bounds-checked render-state tables and missing material texture/sampler handling. |
| P0078, P0079 | Validate user model/thumbnail files and safely replace resources when dimensions differ. |
| P0080, P0081, P0082 | Correct capture texture lifetime, sample edges and clip screenshots to the backbuffer. |
| P0083, P0084, P0085, P0086 | Glass vertex allocation, compute sampler tracking, current-frame clear colour and fully initialized saturation matrix. |
| P0087, P0088, P0089 | Correct pass overlap synchronization and malformed picture loading. |
| P0107, P0110 | Resizable BAR uploads and shader-aware constant buffer/descriptor reuse. |

[CPU math](docs/cpu-simd.md) · [Vulkan](docs/vulkan.md) · [enhanced tests](tests/enhanced/)

</details>

<details>
<summary><b>Local startup, profiles, services and voice</b></summary>

| Patches | What changed |
| --- | --- |
| P0001, P0002, P0003 | Offline startup boundaries, local runtime initialization and disabled external crash reporting. |
| P0004, P0005, P0006, P0007 | Local-only service transport and fail-closed external requests in the offline package. |
| P0008, P0032 | Disable external debug-server and development key-server communication. |
| P0022, P0025, P0027, P0028 | Separate authenticated UDP test transport, directional tags, loopback defaults and replay defense; integration pending. |
| P0023, P0054, P0055, P0056 | In-process Demonware HTTP and locally issued service responses, scoped to local data. |
| P0029, P0030, P0031 | Save folder, debug log forwarding, validated app-local loader. |
| P0053, P0059 | Demonware debug logging and persistent local profile/name. |
| P0057, P0058 | Preserve system microphone settings and mute the game's own voice queue. |
| P0108, P0109 | Low-latency WASAPI queue/period and sound shutdown fixes. |

[Enhanced package](docs/enhanced-build.md) · [local runtime](docs/local-runtime.md) · [Demonware](docs/demonware.md)

</details>

<details>
<summary><b>Modernized external libraries</b></summary>

| Patch | Enhanced dependency |
| --- | --- |
| P0093 | zlib 1.4 |
| P0094 | LZ4 1.11.1 |
| P0095 | FLAC 1.5.0 |
| P0096 | 7-Zip LZMA 26.06 |
| P0097 | xxHash 0.8.4 |
| P0098 | libjpeg-turbo 3.2.2 |
| P0099 | LibTomCrypt 1.18.2 / LibTomMath 1.3.0 |
| P0100 | jansson 2.15.1 |

The [external library notes](docs/external-libraries.md) distinguish recovered source, updated implementations,
format/ABI compatibility tests and integration boundaries. Dependency reuse is not counted as newly decompiled game code.

</details>

## Security

The [security review](docs/security.md), [bug records](records/bugs.tsv) and [audit](docs/t7-security-audit.md)
document corrected and outstanding areas. The faithful build deliberately preserves original behavior;
the enhanced build applies validation and safe rejection in the affected code.

| Patches | Area |
| --- | --- |
| P0024, P0026 | Bound string handling and wildcard matching. |
| P0035, P0036, P0037, P0038, P0039, P0040 | Validate party/lobby counts, lists, server info, heartbeat, vote and settings messages. |
| P0041, P0042, P0043, P0044, P0045, P0046 | Block unauthorized remote commands/joins and validate menu, probe and instant message handling. |
| P0047, P0048, P0049, P0050 | Validate mod names, packet bounds, sender identity and compressed-message format. |
| P0066, P0067, P0068 | Validate compressed server messages, stats transfers and gamestate items. |
| P0072, P0075 | Restrict LAN server-list responses to active refreshes and suppress duplicate sender inserts (partial mitigation, not authenticated discovery). |
| P0078, P0079, P0093, P0095, P0098, P0099, P0100 | Harden file/image parsing and replace older compression, audio, JPEG, cryptographic and JSON dependencies. |

**Play only with people you trust.** Network parsing coverage is incomplete, and isolated transport testing does not
establish security for the original game's entire network surface.

## Roadmap

The [full roadmap](docs/roadmap.md) tracks BO3's parity against
[BO2](https://github.com/lizardpeter/black-ops-2-decomp) and [MW3](https://github.com/lizardpeter/modern-warfare-3-decomp).
The following are outstanding work, not implemented features.

| Priority | Work | Next milestone |
| --- | --- | --- |
| **Blocker** | Matching Store mode content | Obtain the legitimate Store `mp_patch.ff` and `en_mp_patch.ff` plus required mode/map content; validate loading, gameplay, shutdown. |
| **Validation** | Native Windows DX11/Vulkan | Test actual GPUs, fullscreen, frame pacing, late latch, Reflex/Anti-Lag 2 and audio. |
| **Performance** | GPU pass timestamps, profiling and visibility | Measure the bottlenecks before further GPU-driven draw submission, shared geometry and compute skinning. |
| **CPU** | AVX2 coverage | Extend measured hot paths; evaluate compile-time AVX2 runtime selection and startup requirement rather than repeated hot-path ISA dispatch. |
| **Timing** | Fixed-step movement and exact animation | Validate high-FPS physics, weapon timing, effects, and true >1,000 FPS rendering; currently the frame loop still has a millisecond gate. |
| **Graphics** | Native DX12 and HDR | Separate native DX12 device/presentation path, Intel XeLL, HDR output and testing. |
| **Visual quality** | Texture filtering, LOD, bloom and fonts | Determine where BO3's existing behavior needs modernization rather than directly transplanting BO2 code. |
| **Audio** | Shorter mixing blocks and device handling | Complete and verify mixer reconstruction, then reduce block length. Design voice transport for GameChat2. |
| **Local/online** | Optional online services and network security | Complete engine integration, transport/security verification, matchmaking, profiles, friends and leaderboards. |
| **Long term** | Modding, asset support, complete reconstruction | Preserve faithful semantics and expand verified coverage independently from enhanced features. |

BO3 already contains Multiplayer, Zombies and Campaign in one executable. BO2-specific maps, eight-player
Zombies scripts and other content-specific enhancements are not directly portable.

## Build and test

[Canonical enhanced package](docs/enhanced-build.md) · [verification](docs/verification.md)

Use the repository's Clang/LLVM/lld-link/pefile toolchain and a legitimate Store executable matching
[target.toml](target.toml). From the repository root:

```sh
export T7_ORIGINALS=.work/originals
python3 tools/build_recon.py --build BlackOps3_MSStore --enhanced
python3 tools/enhanced/build.py --original .work/originals/BlackOps3_MSStore.exe \
    --recon build/BlackOps3_MSStore/enhanced/recon.dll \
    --out build/BlackOps3_MSStore/enhanced-package
python3 tools/enhanced/verify.py build/BlackOps3_MSStore/enhanced-package
```

The one package contains both DX11 and Vulkan; do not build a separate translation-layer package. Follow the
installation instructions and use a matching game folder. The builder checks executable identity,
redirect entries, component exports and provenance. The successful build/verify gate is distinct from native runtime validation.

<details>
<summary><b>Tests and reproducible diagnostics</b></summary>

```sh
T7_ORIGINALS=.work/originals python3 tests/enhanced/run.py
python3 tests/direct/run.py
python3 tests/cpu/run.py --bench
python3 tests/security/offline_boundary.py
```

The [isolated Wine diagnostic](docs/enhanced-build.md#isolated-wine-diagnostic) describes reproducing the
software-rendered startup run, and [content requirements](docs/content.md#in-the-game) documents the current map-load blocker.

</details>

[Contributor guide](AGENTS.md) · [Generated status](STATUS.md) · [Patch records](records/patches.tsv) ·
[Ghosts reconstruction](https://github.com/lizardpeter/ghosts-decomp) ·
[Black Ops II reconstruction](https://github.com/lizardpeter/black-ops-2-decomp)
