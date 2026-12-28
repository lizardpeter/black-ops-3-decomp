# Roadmap

The enhanced build is the faithful code plus deliberate, documented changes (AGENTS.md). This page lists what the sister decomps have
built, mainly [black-ops-2-decomp](https://github.com/lizardpeter/black-ops-2-decomp) and
[modern-warfare-3-decomp](https://github.com/lizardpeter/modern-warfare-3-decomp), with where BO3 stands on each, then what is left.
Patch ids are each repo's own: "BO2 P0002" is black-ops-2-decomp's, an id alone is this repo's (`records/patches.tsv`). Pages named in a "BO2" column are in its
repo. "To check" means
nobody has looked at BO3's side yet. Single bugs to fix are in `records/bugs.tsv`, not here.

## What is in the way

- **No map has loaded yet.** The game gets to the online main menu with either renderer. Multiplayer then needs the Store build's own
  `mp_patch.ff` and `en_mp_patch.ff` (docs/content.md). Until they are here, nothing that happens in a match can be tried in the game:
  it is tested function by function only.
- **Nothing has run on Windows or on a real graphics card.** Every run so far was under Wine with a software driver. Speed, latency,
  exclusive fullscreen, Reflex and Anti-Lag 2 still have to be seen on real hardware.

## Done here too

| Enhancement | BO3 | From |
|---|---|---|
| **Input** | | |
| Raw mouse input in MW2019's sensitivity unit, no acceleration or smoothing | P0011 | BO2 P0002, P0003 |
| View angles in double precision | P0012 | BO2 P0003 |
| Input and window threads that wait for input instead of polling | P0013, P0014 | BO2 P0002 |
| Keys counted from the millisecond they are pressed and let go | P0105 | BO2 P0004 |
| **Picture and latency** | | |
| Flip-model presentation with tearing | P0017, P0019 | BO2 P0005 |
| One frame queued at most, waited for before input is read | P0018, P0020 | BO2 P0007 |
| Exact frame limiter | P0034 | BO2 P0006 |
| Late latch: off, CPU or GPU | P0021, P0106, P0111 | BO2 P0165 |
| NVIDIA Reflex, AMD Anti-Lag 2 and a built-in mode, with Vulkan | P0103 | BO2 P0166 |
| Refresh rates without a limit, and those of every mode listed | P0009, P0010 | BO2 P0028, P0034 |
| Monitor, focus, white level and DPI repairs | P0104 | BO2 P0029, P0031, P0034 |
| **Renderer** | | |
| Native Vulkan renderer, real exclusive fullscreen included | docs/vulkan.md | BO2's |
| Direct3D or Vulkan in one DLL, chosen in the menu | P0092 | BO2 P0191 |
| Resizable BAR with Vulkan | P0107 | BO2's roadmap |
| Shaders and pipelines kept on disk with Vulkan | docs/vulkan.md | |
| Only the shader constants a draw reads are uploaded, with Vulkan | P0110 | BO2 P0206 (part) |
| **View and settings** | | |
| Wider field of view, and a scale that is kept (1.6) | P0015, P0016, P0051 | BO2 P0018, P0192 |
| Modern defaults: native size, highest refresh rate, 240 FPS, V-Sync off | P0033, P0102 | BO2 P0020 |
| Our settings saved with the game's and shown in its own options | P0060, P0090, P0091 | BO2 P0023, P0024 |
| Developer console on `~`, with completion | P0101 | BO2 P0026 |
| No version number in the menus | P0052 | BO2 P0017 |
| **Sound** | | |
| Shortest buffer the device allows (`IAudioClient3`) | P0108 | BO2 P0201 |
| Windows' recording devices left alone; mute in the game | P0057, P0058 | BO2 P0001, P0055 |
| **Offline** | | |
| Official servers, crash reports and debug servers cut | P0003 to P0008, P0032 | BO2 P0010, P0015, P0016 |
| Local Demonware service, with the player's files in the game folder | P0023, P0054 to P0056 | BO2 P0013, P0014 |
| The player's own name | P0059 | BO2 P0025, P0033, P0035 |
| Saves in the game folder | P0029 | BO2 P0010 |
| Modes and content recognised by their files | docs/content.md | BO2 P0019 |
| **Libraries** | | |
| Current zlib, LZ4, FLAC, LZMA, xxHash, libjpeg-turbo, LibTomCrypt and jansson | P0093 to P0100 | BO2 P0100, P0104, P0140, P0142, P0143 |
| **Processor** | | |
| SIMD animation blending, visibility and physics forces | P0061 to P0065 | BO2 P0070, P0072, P0211 |

## To bring over

In the order that seems best. "BO2" says what exists there; most of its newer renderer work hasn't been judged on real hardware either.

### Can be done before a map loads

| What | BO2 | What BO3 needs first |
|---|---|---|
| **Fix the logged crashes** B0170 (water) and B0172 (effects) | | The functions are rebuilt; an enhanced version of each |
| **HDR output**, off until chosen | P0194, docs/hdr.md | The end of the post effects and the swap chain's format, for both renderers |
| **GPU time by part of the frame** | P0222 | Vulkan timestamps around the passes. Do this before the renderer work below, to know what is worth it |
| **Texture filtering and quality** | P0225 | To check: what `r_texFilterQuality` and the automatic texture quality give on today's cards |
| **Separate frame limits for menus and loading** | P0021 | To check: what limits BO3's menus |
| **Sharper text** at 1440p and 4K | P0120, P0121 | To check: how BO3 makes its fonts (docs/external-libraries.md, FreeType) |
| **Shorter mixer blocks**, so less mixed sound waits | P0221 (64 samples instead of 256) | More of the mixer; B0162 (resampler) and B0163 (channel counts) belong with it |
| **Rename the player in the game** instead of in `profile.json` | P0025 | The runtime reporting a gamertag change (docs/local-runtime.md) |
| **`unlockall`** | P0134 | BO3's rank, weapon and challenge tables, and its stats writers |
| **Our own message of the day** | P0162, P0220 | The local service already serves the file; its contents |

### Needs a map to try

| What | BO2 | What BO3 needs first |
|---|---|---|
| **Late latch seen in a match** | P0165 | Nothing: it is built. Names over heads and markers are placed a frame earlier in BO2 too |
| **Same movement at any frame rate:** fixed 5 ms steps, weapon delays, kick and gun movement | P0095, P0096, P0097 | `Pmove`, `PmoveSingle` and the command maker. To check first: what depends on the frame rate in BO3 |
| **More than 1,000 frames a second,** for monitors above 1,000 Hz | P0006 (`com_submillisecondFrames`, an experiment) | The fixed 5 ms steps above, then pictures drawn within a millisecond (B0173, docs/refresh-rate.md) |
| **"Connection interrupted" by time, not by commands** | P0036 | To check: whether BO3 counts commands as BO2 does |
| **Copies of a model in one draw** | P0071, P0195 | BO3 instances some draws itself. To check: which it doesn't |
| **Shared geometry buffers and fewer binds** | P0068, P0204, P0206, P0208, P0226 | Vulkan's draw path, once P0110's gain is measured in a map |
| **Animated models bent by the GPU** | P0223, docs/gpu-skinning.md | To check: where BO3 skins its models |
| **Detail by size on the screen** | P0224 | To check: BO3 already has `r_lodThresholdPixelArea` |
| **Bloom that doesn't flicker** above 720 lines | P0124 | To check: BO3's bloom |
| **SIMD** model lighting, collision, cone tests and bone lookup | P0069, P0074, P0198, P0202, P0203, P0210 | Each function's counterpart. Only what a profile shows to matter |
| **Long Zombies matches:** script variables and the entity limit | P0048, P0089 | To check: BO3's limits |

### Large, later

| What | BO2 | Where BO3 stands |
|---|---|---|
| **Direct3D 12 renderer**, with Intel's XeLL | P0193, P0195 | Not started. The device layer Vulkan goes through (`GfxDevice`) would carry it. No more speed than Vulkan is expected; XeLL is the one thing only it can have |
| **Our own online server:** matchmaking, accounts, friends, parties, leaderboards | P0167, P0168, P0180 to P0184, P0190, docs/online-server.md | Parked with the other network work. BO3's service answers this PC only |
| **Faster host updates and one 100 Hz game tick** | P0058 to P0060, P0163, P0170, P0171 | Parked with the other network work |
| **GPU choosing what to draw** | next in BO2's roadmap | After the shared geometry buffers |
| **Mods, custom maps, theater at any frame rate, ultrawide HUD** | on BO2's roadmap, not built | Not started |

## Doesn't carry over

- **Opus voice** (BO2 P0102, P0103, P0200): BO2 and MW3 replace Speex. BO3's voice goes through Microsoft's GameChat2, which the offline
  package answers with a stand-in that carries no sound, so voice chat needs a design of its own here.
- **One program for every mode** (BO2's roadmap): BO3 already ships multiplayer, Zombies and the campaign in one exe.
- **The unreleased Zombies maps** (BO2 P0150 to P0158) and **eight-player Zombies** (P0185 to P0188): BO2's own maps and scripts.
- **libvpx, libpng, Bink and XCurl replacements** (BO2 P0101, P0141, docs/dll-reconstruction.md): docs/external-libraries.md lists what
  BO3 links. Its XCurl is a stand-in that refuses every request.
- **Multi-GPU:** the original's SLI and CrossFire code has no Vulkan side, on purpose (docs/vulkan.md).

## Parked

- **Network parsing audit** and the rest of the network work. What is fixed and what hasn't been looked at: docs/security.md and
  docs/t7-security-audit.md.
- **Who another player is:** docs/peer-identity.md has the options; the decision is open.

## Always going on

Reconstructing and verifying the Store build's functions ([STATUS.md](../STATUS.md)). Everything above starts there: an enhanced function
begins as a verified copy of the original.
