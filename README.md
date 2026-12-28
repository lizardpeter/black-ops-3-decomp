# black-ops-3-decomp

We're reconstructing **Call of Duty: Black Ops III** (T7, PC x64) in C++, and using that work to improve how it plays on modern PCs. The
target is the Microsoft Store release.

**[Enhancements](#enhanced-build) · [Where it stands](#where-it-stands) · [Roadmap](docs/roadmap.md) · [Build](docs/enhanced-build.md) ·
[Security](docs/security.md) · [Progress](STATUS.md)**

| Build | What it does |
|---|---|
| **Faithful** (`src/`) | Reproduces the original, bugs included. The same inputs go through the original and the reconstructed function, and the results have to agree. |
| **Enhanced** (`enhanced/`) | Replaces chosen functions with fixes and new features. Each has a [patch record](records/patches.tsv) and [tests](tests/enhanced/). |

Both still use the original exe for everything not reconstructed yet. You need your own game files; none are in this repository.

## Where it stands

- **The enhanced build runs inside the unmodified Store exe.** Its files go in the game folder, nothing is installed anywhere else, and
  deleting them restores the game.
- **It reaches the online main menu,** with the options, the console and the local service working, on Direct3D 11 and on Vulkan.
- **No map has loaded yet.** Multiplayer stops at two files we don't have, the Store build's own `mp_patch.ff` and `en_mp_patch.ff`
  ([details](docs/content.md#in-the-game)). Changes to what happens in a match are tested function by function, not in a match.
- **It hasn't been run on Windows or on a real graphics card.** All runs so far were under Wine with a software driver.

## Enhanced build

| | Original | Enhanced |
|---|---|---|
| Mouse | The game's own unit, tied to field of view and zoom | Raw input in [MW2019's sensitivity unit](docs/input-sensitivity.md), at any field of view and speed |
| Keys | Counted by the frame | [Counted by the millisecond](docs/input.md), read after the frame's wait |
| Renderer | Direct3D 11 | Direct3D 11 with flip presentation, or a [native Vulkan renderer](docs/vulkan.md), chosen in the options |
| Latency | | [Late latch](docs/late-latch.md) on the CPU or the GPU. With Vulkan also [NVIDIA Reflex, AMD Anti-Lag 2](docs/low-latency.md) and a built-in mode |
| Frame limit | Whole milliseconds | [Exact](docs/presentation.md), 240 by default |
| Display | Refresh rates to 240 Hz | [Any the monitor has](docs/refresh-rate.md); starts at the monitor's native size and highest rate |
| Field of view | 65 to 120 | [60 to 120, times a scale](docs/fov.md) (1.6 by default) that is kept |
| Sound | About 25 ms waiting for the device | [As little as the device allows](docs/sound.md) |
| Console | Only with a mod | [On `~`](docs/console.md), with completion |
| Online | Activision's and Microsoft's servers | None of them: a [local service](docs/demonware.md) inside the game keeps the player's files in the game folder |
| Libraries | Versions from 1998 to 2015 | [Current ones](docs/external-libraries.md#current-releases-in-the-enhanced-build) of zlib, LZ4, FLAC, LZMA, xxHash, JPEG, LibTomCrypt and jansson |

It also fixes crashes and drawing mistakes of the original, and closes [security holes](docs/security.md) other players could use. That
review isn't finished, so **play only with people you trust**. New players' settings are in [docs/defaults.md](docs/defaults.md), the
added menu options in [docs/menus.md](docs/menus.md).

## Next to the other games

Most of these features came from [black-ops-2-decomp](https://github.com/lizardpeter/black-ops-2-decomp), which is further along and
playable. What it has that BO3 doesn't yet:

- HDR output, a Direct3D 12 renderer, GPU skinning, batches of the same model, and GPU timings
- Movement and weapons that behave the same at any frame rate
- Its own online server, with matchmaking, accounts, friends and leaderboards
- Faster host updates and a 100 Hz game tick
- `unlockall`, sharper text, and shorter sound mixing

The [roadmap](docs/roadmap.md) goes through all of it: what is done here too, what comes next and what each item needs first, and what
doesn't carry over.

## Build

[docs/enhanced-build.md](docs/enhanced-build.md) has the steps, the files that go in the game folder and what happens at startup. In short:

```sh
export T7_ORIGINALS=.work/originals          # your BlackOps3.exe, checked against target.toml
python3 tools/build_recon.py --build BlackOps3_MSStore --enhanced
python3 tools/enhanced/build.py --original .work/originals/BlackOps3_MSStore.exe \
    --recon build/BlackOps3_MSStore/enhanced/recon.dll --out build/BlackOps3_MSStore/enhanced-package
```

[AGENTS.md](AGENTS.md) has the rules for contributing, [docs/verification.md](docs/verification.md) how functions are checked. The method
follows [ghosts-decomp](https://github.com/lizardpeter/ghosts-decomp) and
[black-ops-1-decomp](https://github.com/lizardpeter/black-ops-1-decomp).
