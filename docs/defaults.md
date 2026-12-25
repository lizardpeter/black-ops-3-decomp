# What a new player starts with

The first start, without a `config.ini` (or when the graphics card changed), calls 141DA9620 to choose the settings
(`src/gfx_d3d/r_autodetect.cpp`). Everything else starts at its dvar's default. A saved `config.ini` always wins, so nothing here touches
the settings of someone who has played already.

| Setting | Original | Enhanced | |
|---|---|---|---|
| Resolution | the largest mode listed | the monitor's native size | P0102, B0154 |
| Refresh rate | that mode's, at most 240 | the highest at that size | P0102, P0009 |
| Fullscreen | exclusive | exclusive | |
| Frame limit (`com_maxfps`) | the refresh rate | 240, or the refresh rate when higher | P0102, B0156 |
| V-Sync | on | off | P0033 |
| Render resolution, quality | by a list of 2015's cards: 60% at 4K on an RTX | 100% and the best on cards with 6 GB or more, the original's choice below | P0102, B0155 |
| Motion blur | automatic | off | P0102 |
| Field of view | 80 | 81 × 1.6: 119.7° at 16:9 | P0102, P0051, docs/fov.md |
| Mouse sensitivity | 2, in the game's own unit | 1.5 in MW2019's: 29 cm for a full turn at 3200 DPI | P0011, docs/input-sensitivity.md |
| Mouse filter, acceleration | off | off | |
| Late latch, low latency mode | | on (with Vulkan on the GPU too), the best the GPU has | P0021, P0106, P0103 |
| Sound waiting for the device | 25 ms | as little as the device allows | P0108 |

- **Native size:** what the monitor's own data prefers (`DisplayConfigGetDeviceInfo`), if Windows lists a mode of that size; else the
  desktop's size; else the original's choice.
- **240 with V-Sync off** is above most monitors' rate on purpose: a newer picture is shown sooner. The limiter is exact (P0034).
- **6 GB** counts as 5,500 MB or more, since cards report a little less than their name says. The best settings are the ones of the game's own
  highest preset; order-independent transparency and volumetric light included.

Checked in the game (Wine, Vulkan, a 1280x800 screen): started without `config.ini` and quit, it saved 1280x800, 60 Hz, fullscreen 1, 240, 81,
1.6, 1.5, V-Sync 0, 100%, motion blur off. `tests/enhanced/test_defaults.py` has the other monitors and cards.
