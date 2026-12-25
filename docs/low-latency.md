# Low latency modes: NVIDIA Reflex, AMD Anti-Lag 2, and one for every GPU

**P0103**, with the Vulkan renderer; from black-ops-2-decomp's P0166. When the GPU is the limit, frames built as fast as the CPU can wait in line
for it, with input that gets older as they wait. A low latency mode holds the game back at the start of a frame, before it
reads the keys and the mouse, just long enough that the frame doesn't wait. `r_lowLatency` (`LowLatency` in `config.ini`):

| `r_lowLatency` | Mode | Needs |
|---|---|---|
| 0 | Off | |
| 1 (default) | The best this GPU has: Reflex or Anti-Lag 2, else built-in | |
| 2 | Built-in | any GPU |
| 3, 4 | NVIDIA Reflex; Reflex + Boost, which also keeps the GPU's clocks up when the CPU is the limit | `VK_NV_low_latency2` |
| 5 | AMD Radeon Anti-Lag 2 | `VK_AMD_anti_lag` |

"Low Latency Mode" (Options > Graphics > Advanced) turns it on (1) and off; the others are chosen in `config.ini` or the console. A mode the GPU
lacks counts as 1. The debugger output says which is in use. Intel offers its own (XeLL) for Direct3D 12 alone; there 1 is the built-in mode.

It works beside what is there already: `r_maxFrameLatency` (P0018) keeps the queue to one frame, this makes that wait the right length, and the
late latch (docs/late-latch.md) covers what is left. With Direct3D nothing changes.

## In the frame

| Moment | Thread | What happens |
|---|---|---|
| `R_VkFrameStart` (`sub_1413ED0D0`, before the frame's second event loop; after the frame cap and `r_maxFrameLatency`) | main | the wait; the frame gets its number |
| `Com_EventLoop`, the command step, the draw | main | keys, mouse, prediction |
| `R_VkRenderThreadWait` (`R_SyncRenderThread`, 142253630) | main | what it waits for the render thread is left out of the frame's work |
| `R_VkFrameHandedOver` (141DCAD40, as it publishes the frontend's data) | main | the number goes with that data |
| `R_VkFrameDrawn` (the scenes, the 2D) | render | taken with it |
| `GfxVk_EndFrame` | render | submissions and present, with the number |
| `GfxVk_BeginFrame` returns | render | ready for the next frame |

- **Reflex:** `vkLatencySleepNV` and a wait on its timeline semaphore (a tenth of a second at most), markers for simulation, input, submission
  and present, the number on each submission and as the present's id. The swap chain is made for it, and a new one is put in the
  mode again.
- **Anti-Lag 2:** `vkAntiLagUpdateAMD` before the input and before the present with the same number; off once when another mode is chosen.
- **Built-in** (`enhanced/frame_pacer.h`, `enhanced/gfx_vk/r_latency.cpp`): a thread notes when the GPU is through with each frame. From that
  the pacer knows how long a frame takes on the GPU, how long on the CPU and when the GPU will be done with what it has, and starts the next
  frame so that it arrives as the GPU runs dry, less a margin that grows with how much the times vary.

**Numbers.** A present's id has to be larger than the one before. Pictures that belong to no frame of the game's (a loading screen's) are
presented in between, so frames' numbers are 256 apart and those pictures take the ones between. Numbered one by one, the main thread's next frame
would have been behind them, and after one loading screen no frame would have had its number again.

## How it is checked

- `tests/vulkan/test_latency.cpp`: the pacer against a simulation of the frame above, for loads from CPU-bound to GPU-bound, steady and uneven, with
  and without V-Sync: never more latency, never fewer frames. With 2 ms on the CPU and 8 ms on the GPU, input to finished picture goes from 16.0 to 10.2 ms;
  with V-Sync at 60 Hz from 50 to 34. Then a driver that has the vendors' extensions, played by the test: what is enabled, every call in
  order with its frame number, a new swap chain, a driver that never answers.
- `tests/vulkan/test_layer.cpp` (`LatencyTest`): the game's side with a render thread and the software driver: each frame keeps its number, loading
  screens in between, and the wait moves ahead of the frame.
- In the game (Wine, software driver): the built-in mode starts, and the menus run with it.
- **Not checked: the vendors' real drivers, or any real GPU.** The machine this was built on has none.
