# Vulkan

The enhanced build gets a native Vulkan renderer: the renderer's own functions calling Vulkan where the original
calls Direct3D 11. There is no translation layer (no DXVK or anything like it), no Direct3D interface implemented on
top of Vulkan, and nothing converted while the game runs. The faithful build stays Direct3D 11, as the original.

The game draws with Direct3D unless Vulkan is chosen (docs/menus.md). This page says where Vulkan goes in, what exists, what has been tested and how, and
what is left, in order.

## The seam

A Vulkan device can't sit under the original code: the Store build calls Direct3D through interface pointers, inline,
wherever it needs to. So "at the source" means the functions that make those calls are rebuilt, and the enhanced
build's versions call Vulkan instead.

**The engine already has this seam.** The PS4 builds (which have symbols) show the renderer written against a device
of Treyarch's own: a `GfxCmdBufState` draws through a `GfxDevice`, and a layer of device functions sits on it
(`R_SetShaderTexture`, `R_SetBuffer`, `R_SetConstantBuffer`, `R_SetShaderPipeline`, `R_DrawIndexedPrimitive`,
`R_DispatchComputeShader`, `R_HW_CreateBlendState`, `RB_SetRenderTarget`, ...). On PS4 that device is their class over
Sony's Gnm (`gfx_d3d/r_orbis_device.cpp`); on PC it is an `ID3D11DeviceContext` and the same functions call it
directly. The Vulkan renderer is a third device behind the same functions: `GfxDevice` in `enhanced/gfx_vk`, done
the way Treyarch did their second one.

Everything above the device layer (scene, culling, draw lists, materials, the render thread's frame) never calls
Direct3D. It only stores the pointers the device layer hands back (a texture's view, a state object) and passes them
back down. It can keep running from the exe unchanged.

### How big it is

`tools/renderer/d3d11_calls.py` finds every Direct3D and DXGI call in the Store build and the function it is in
(`analysis/BlackOps3_MSStore/renderer/`, generated; the tool's header says how objects are typed).

| | |
| --- | ---: |
| Functions that call Direct3D or DXGI | 179, and 10 the scan finds that turn out to be other things (`records/not_direct3d.tsv`) |
| Their code | 144,118 bytes |
| Calls | 907 (932 with those 10): 458 on a device context, 101 on the device, 16 on the swap chain, 357 on other objects (232 of them `Release`) |
| Rebuilt and verified so far (`--progress`) | 159 functions (88.8%), 99,977 bytes (69.4%), 674 calls (74.3%) |

The exe has 42,221 functions, 1,497 of them in the renderer's address range. So what has to be rebuilt before
Vulkan can take over is a small share of the renderer, and it is listed function by function. By what each one
calls:

- **Binding, drawing, clears and copies: 58 functions, 177 calls.** The state objects (`R_SetStateInternal`),
  shaders (`R_SetShaderPipeline`) and their arguments (`R_SetupDrawMethodArgs`), input layout and vertex streams
  (`R_UpdateVertexDecl`, `141DED680`), textures, buffers, samplers and constant buffers per stage, render targets
  (`RB_SetRenderTarget`, `RB_SetRenderTargetSlice`, `RB_SetRenderTargetCombo`, `RB_SetImageRenderTarget`,
  `R_SetPixelShaderUAVs`), viewport and scissor, and five functions that draw: `141D45910` (prepared draws, direct
  and indirect), `R_DrawTessTechnique`, `R_DrawQuadMesh`, `R_DrawBatchedQuadMesh`, and the lens flares'
  visibility queries (`DrawMesh`), all rebuilt.
- **Compute: 32 functions, 323 calls,** the largest share of the calls. Light, probe and decal culling,
  volumetrics, the vision LUT, particle compute. Each binds its inputs and outputs and dispatches.
- **Creation: 46 functions, 146 calls.** `R_CreateBufferEx`, `R_CreateTexture2DEx`, `R_CreateTexture3DEx`, views,
  render targets, the six shader kinds, the state objects (one creation function each: `141DED960` blend,
  `141DEDB30` depth-stencil, `141DEDE30` rasterizer, `141D4A500` sampler, `141DC5150` input layout), queries.
- **Swap chain and device: 13 functions, 106 calls.** Start-up, resize, present, device loss, screenshots.
- **Lifetime only: 40 functions, 180 calls,** which only `AddRef`, `Release` or query objects they hold.
- **Worker threads.** Each worker would record into its own deferred context: `FinishCommandList` in `141D4A2E0` and
  `141D903F0`, `ExecuteCommandList` on the render thread in `141D4AA40`. On PC this is switched off and unfinished (see
  "Worker threads don't record").

What the scan can't see is in the tool's header: a call the decompiler wrote in a form it doesn't parse, and methods
called on a resource held only in a local outside the renderer's range. Both show up as soon as a function is
rebuilt against the fake device in the tests, so the list is checked as it is worked through.

Other findings from it:
- **AMD multi-GPU extension.** `141DA8D60` loads `AmdDxExtCreate11` from `atidxx64.dll` and keeps three extension
  interfaces (`1486F0E68`, `1486F0E70`, `1486F0E78`); `R_CreateBufferEx` creates buffers through one of them when
  CrossFire is active. With NVIDIA's SLI calls in present (docs/presentation.md) that is all the multi-GPU code.
  None of it has a Vulkan side: alternate-frame rendering is not carried over.
- **Two that are probably not Direct3D.** `141D86830` and `141D86850` only call one object's second method with several
  arguments, which is not `AddRef`; nothing calls them directly. They are counted until that is settled.
- **Twelve constant buffer slots, three in use.** `s_constantBufferUsed` leaves only buffers 1, 3 and 8 real
  (3,024, 256 and 2,016 bytes). Every state keeps a CPU copy and a dirty byte per buffer.
- **Samplers are an indexed table,** made on first use from a fixed description per index (`141D4A500`).

## The design

`enhanced/gfx_vk` is plain Vulkan 1.3, called through its own function table (`vk_api.h`): the loader
(`vulkan-1.dll`, which the GPU driver installs) is opened by name at start-up. No SDK, no import library, nothing
added to the system.

| Direct3D 11 did it implicitly | What the Vulkan device does |
| --- | --- |
| State set piece by piece, combined by the driver at each draw | State changes only mark what changed. A draw looks up a **pipeline** by the identities of what is in force (shaders, vertex layout, blend, depth-stencil and rasterizer state objects, target formats) and builds it the first time. Viewport, scissor, stencil reference, exact topology and vertex strides stay out of the pipeline (dynamic). |
| Slots per stage: `b#`, `s#`, `t#`, `u#` | One **descriptor set per shader stage**, laid out from what that shader uses: constants at bindings 0-15, samplers at 16-31, textures and read-only buffers at 32-95, read-write at 96-103, the hidden counters of read-write buffers at 104-111. A set is written only for a stage whose bindings changed. The engine's own tables (`GfxCmdBufState` +0x23F0 and +0x31F0, by shader type and slot) are the source. |
| `Map(WRITE_DISCARD)`: the driver renames the buffer | The engine's shared constant buffers go into **per-frame upload memory**, mapped once, and are bound by offset ("The shared constants" below). It grows in 32 MB pieces. A dynamic buffer keeps **several copies**: a discard moves on to one the GPU is done with. |
| Render targets bound and left bound | **Dynamic rendering**: a pass begins at the first draw after the targets change and ends when they change, or when a clear, copy or dispatch has to happen outside it. |
| The driver tracks what each texture is being used as | **Image layouts** are tracked per image and changed where a use needs it. What shaders write is ordered by one barrier before the next work, left out between passes the engine marks as overlapping. A texture that is also a current target reads as unbound, as in Direct3D. |
| An unbound slot reads zero | An empty slot is a **null descriptor** (`VK_EXT_robustness2`, required): it reads zero whatever the shader declares there, and drops what is written. Samplers have none, so an empty one gets a default sampler. |
| The driver keeps a freed resource alive until the GPU is done | **Retire lists**: a freed buffer or image is destroyed when its frame slot comes round again, once the GPU is through that frame. |
| The driver allocates | Device memory is taken in 64 MiB blocks and cut up (first fit, merged on free); a block goes back to the driver when its last allocation does. Bytes in use and reserved are counted. What the CPU writes for each frame goes where "Resizable BAR" below says. |
| Present by window message | **Presented from the thread that finished the frame.** The back buffer is an image of our own. The frame's work goes to the GPU first; only then is the window asked for an image, the back buffer copied to it (scaled if the sizes differ) and shown. So a wait for the display holds up no drawing, and a minimised window stops nothing. V-Sync off (the game's default) asks for the immediate mode, then mailbox, then FIFO. |
| Event queries: has the GPU got this far? | One **timeline semaphore** counts what the GPU has finished; ending a query notes the count that the work recorded so far will reach. Asking about work the GPU hasn't been sent yet sends it, as Direct3D does, when the asking thread is the one recording; any other thread hears "not yet" until the frame ends. |
| A context that is always there | A frame is always open on the render thread's context: presenting ends one and begins the next. A frame can go to the GPU in several parts, with everything that was bound still bound. |
| Clip space y up, clockwise front | Kept: the viewport is flipped (negative height), so the game's geometry, winding and shaders' conventions are unchanged. |

**Resizable BAR (P0107).** A CPU can always write to a 256 MB window of a graphics card's memory, and with Resizable BAR to
all of it. Then the frame's upload memory and the dynamic buffers (constants, skinned and generated vertices, instance
data) are put in the card's own memory, so the CPU's writes land there and the GPU doesn't fetch them over the bus as it
draws. They take at most an eighth of the card's memory; past that, or if the driver refuses, they go to the computer's as
before. Without Resizable BAR nothing changes: the small window is left to the driver. The CPU never reads this memory
back, which would be slow. There is no setting: `GfxVkMemory_UploadRoom` decides from the memory the driver lists. The gain
hasn't been measured, for want of a real GPU here.

**The shared constants (P0110, B0054).** The original uploads a constant buffer whole whenever anything in it was set: 3,024 bytes
for the scene's, for nearly every draw. No shader found so far reads more than 1,488 of them, and half the vertex shaders at most 400.

- The context keeps the contents in the computer's memory and notes from where on they differ from the last copy the GPU got.
  The engine often sets a value to what it was, so there may be no difference at all.
- At the draw it looks how far the bound shaders read (`Dxbc_ConstantSizes`, from what their bytecode declares; a buffer
  indexed by a register counts as read whole). If nothing up to there has changed, the last copy serves again. Otherwise a new one
  is made, up to there.
- The place of the scene's, the generic and the post effects' constants (slots 1, 3 and 8) is a **dynamic offset** of the
  descriptor set. Before, each new copy meant a new set, with every texture and sampler of the shader written again. These are at
  most 8 to a pipeline, which every GPU allows. A set is also kept when only another stage's shader changes, or when a frame is
  sent in parts.

| | Before | Now |
| --- | --- | --- |
| Main menu, a frame (171 draws, 79 dispatches): copied | 225 KB | 51 KB |
| Copies | 129 | 115 |
| Descriptor sets | 372 | 280 |
| 3,000 dispatches with new constants each, recorded by the software driver | 9.8 ms | 0.7 ms |

The last row is a test of its own, not the game, and that driver is slow at making sets: expect less from a real one. A map would
show more than the menu does.

Engine structures don't change shape. Where the original stores an `ID3D11...` pointer (a texture's view, a state
object, the device at state +0x40B8), the Vulkan build stores its own object in the same field; only device-layer
functions look inside.

Reflex goes through `VK_NV_low_latency2`, Anti-Lag 2 through `VK_AMD_anti_lag` (docs/low-latency.md). The late latch
(docs/late-latch.md) is above the device layer; its last step runs on the GPU here (P0106).

### Shaders

The game ships only compiled Direct3D bytecode (DXBC) in the fastfiles; there is no shader source and no compiler in
the exe. As decided:

1. **First,** each shader's bytecode is converted to SPIR-V once, by a converter of our own in this repo, written to
   the binding layout above. The result is cached in the game's folder and loaded as it is. Nothing is converted
   while the game runs.
2. **Then,** shaders are decompiled to readable source one at a time, each replacing its converted version, the
   way functions are swapped in.

The converter for step 1 exists and is checked (below). The game calls it for shaders it hasn't seen; the rest come from the cache:

**What is kept on disk** (`enhanced/gfx_vk/disk_cache.cpp`), in `cache` in the game's folder. Deleting it is always safe.
- `vulkan_shaders.bin`: the converted shaders, in one file that only grows. A shader is found by its own hash and a checksum of its bytes. The
  converter's version is part of every checksum, so raising `DXBC_CONVERTER_VERSION` makes all of them again; `test_convert.py` fails when the
  converter's output changes without that. Packed (`spirv_pack.cpp`), the 1,832 shaders we have take 25.5 MB instead of 269.5.
- `vulkan_pipelines.bin`: the driver's own compiled pipelines, used only by the same GPU and driver version. Saved at most once a minute,
  when none is being made, and at the end; written under another name and then renamed.
- Whatever is damaged, cut off or from another version is made again. A second copy of the game reads the shaders and writes none.
- The thread that loads a fastfile only looks up and reads; a low-priority thread packs and writes.

In the game under Wine, a start used 1,229 shaders: about 2 s to convert, 0.4 s from the cache. Making the driver's shaders and compute
pipelines took it 25 to 46 s, which the pipeline cache is for, but the software driver has nothing to save: that gain isn't measured.

### Exclusive fullscreen

`r_fullscreen` 1 is exclusive with Vulkan too, 2 stays the borderless window. Direct3D's swap chain does two separate things for
it, which Vulkan leaves to the game:
- **The monitor's mode.** The window's thread asks Windows for the resolution chosen and the listed rate nearest to `r_refreshRate`
  (`ChangeDisplaySettingsExA` with `CDS_FULLSCREEN`), on the monitor `r_monitor` names; with a rate of 0 the fastest there is. If
  Windows refuses, the same size at any rate, and failing that the mode stays and the picture is scaled. The mode is the game's only:
  it goes back when fullscreen ends, and by itself when the process does, even in a crash.
- **The monitor to itself.** `VK_EXT_full_screen_exclusive`, controlled by the game: the swap chain is made for the monitor and takes
  it. When it is lost (Alt+Tab, something in front), the swap chain is made again and it is asked for again, then every
  100 frames. Without the extension, or where the driver says no, the frames are shown in the window over the monitor.

The rest is the engine's own: Alt+Tab turns to a window and gives the monitor back, coming back enters again, Alt+Enter switches.
In borderless and windowed mode nothing is asked of the driver.

## What exists, and how it was checked

**The boundary map** (`tools/renderer/d3d11_calls.py`, `analysis/BlackOps3_MSStore/renderer/`).

**The device-layer functions rebuilt faithfully** in `src/gfx_d3d`, `src/effectscore` and
`src/database` (the count is in the table above; helpers they call that make no Direct3D call themselves are rebuilt too and not counted):

| File | What is rebuilt |
| --- | --- |
| `r_state.cpp` | texture and buffer binding, `R_SetStateInternal`, viewport and scissor and their flush, vertex streams, the render-target setters, unordered-access views, the unbinds and resets, compute dispatch, the multi-GPU clear, `R_ClearScreenInternal`, the driver calls around overlapping compute writes, `141D45910`, which runs prepared draws, and the three state-object creators `R_HW_CreateBlendState`, `R_HW_CreateDepthStencilState`, `R_HW_CreateRasterizerState` |
| `r_shade.cpp` | `R_SetShaderPipeline`, `R_UpdateVertexDecl`, `R_SetupDrawMethodArgs` and the two setters it calls for code constants and code textures |
| `effectscore/fx_lens_flares_manager.cpp` | `DrawMesh` and `FxLensFlaresManager::KickOffVisibilityQueries`: the lens flares' occlusion queries (a compute clear, then one draw per flare counting visible pixels into two buffers) |
| `r_meshdata.cpp` | the whole file: mapping and uploading meshes, the quad meshes of the 2D passes and their two draws |
| `rb_shade.cpp` | `R_DrawTessTechnique`: the tess vertices into the dynamic vertex buffer, then the draw |
| `r_state_utils.cpp`, `r_constantbuffers.cpp`, `r_init.cpp` | constant buffers and their flush, the sampler defaults, `141D4A500`, which makes a sampler state from the game's sampler bits, `R_CreateBufferEx` (through AMD's driver extension or the device, with NVIDIA's multi-GPU hint for unordered-access buffers), and `141D7EE20`, an index buffer and a shader-read buffer with its view |
| `r_buffers.cpp` | the shaders' buffers with their read-write and shader views (`R_CreateGfxBuffer`), releasing them now or some frames later, updating and mapping them, and read-write textures (`R_CreateRWTexture`) |
| `r_image.cpp` | textures and their views: 2D and arrays (with the mip levels of the texture replaced copied over), 3D, cube and cube arrays, the fallback texture of a streamed image, an image from its fastfile pixels, and the queue that releases views once the GPU is done with them |
| `r_rendertarget_pc.cpp` | render targets: a colour's or depth's texture with all its views, the back buffer, sharing a texture between targets, releasing one |
| `r_cmdbuf.cpp` | getting a render state ready, for the render thread (`141DF0CF0`) and for a worker with a command list of its own (`141DF13F0`), running what a worker recorded (`141D4AA40`), copying one target over another (`141D457F0`) |
| `r_init.cpp`, `r_image.cpp` | the monitor `r_monitor` names and its size, entering exclusive fullscreen on it, the monitor's gamma curve, sharing a texture between images |
| `r_code_image.cpp`, `r_fence.cpp` | releasing the images code makes once they go unused; the queries that tell how far the GPU has got |
| `r_material.cpp` | `Load_BuildVertexDecl`: a vertex declaration's input layout for each of the twelve vertex types; releasing the device objects of materials, technique sets and compute shaders |
| `database/db_load.cpp` | the seven shader program loaders: each reads a program from the fastfile and makes its device shader (vertex, pixel, tessellated vertex, hull, domain, geometry, compute) when it is for the device's constants variant |
| `rb_query.cpp` | `RB_DrawOcclusionQuerySprite`: how much of a light can be seen, by counting the pixels of a small square that pass the depth test |
| `r_state.cpp`, `r_code_image.cpp` | `141D45D40`, which picks the technique for a run of prepared draws and puts images of their own in place of the material's; `R_CodeImage_Create`, images the code makes while the game runs |
| `r_image.cpp`, `r_stream_wrapper.cpp` | cube arrays, images, buffers and textures whose data is streamed as a whole: made when it arrives, let go of when it leaves; a streamed mesh's buffers |
| `r_startup.cpp` | the end of what the start makes: the lighting's textures, the frontend's buffers, the scene's buffers and meshes |
| `database/db_load.cpp`, `cinematic/cinematic_mp4.cpp` | a material's constants; a film's textures and copying its frames to them |
| `rb_postfx.cpp` | `141D5E360`: what the post-effect shaders read for a view (its light buffers, code textures and code buffers, two fixed samplers on every stage) |

- Each passes its differential test against the Store exe (`tests/differential/test_r_device_layer.py`, `test_r_resources.py`, `test_r_rendertarget.py`): the
  same Direct3D calls on the same objects with the same arguments in the same order, and the same bytes left in the
  state, in the exe's globals and in what was uploaded. For the functions that draw, every function they call is
  replaced by a recorder, so the order of the steps is compared too.
- About 580 deliberate mistakes were tried against those tests (a missing table clear, a wrong view offset, a
  swapped stage order, a device read after the flush instead of before it, a 16-bit name compare, ...). Where one
  survived, the test was given the case that catches it. Fourteen are left: eleven that no input can tell apart
  (equivalent loop conditions, a test that a binary search has already settled, two tables with the same
  contents, a product that differs only for denormals, two fields the function has just made equal, a
  truncation the shipped tables' values never reach, a check whose failing path faults in both builds, two forms of a shift that agree on every 32-bit value), and three that swap the operands of a float sum, which differ only in which of two NaNs comes out. The emulator the tests run on does not model that,
  so those sums were checked against the disassembly by hand.
- **Names.** The PS4 build's `R_DrawQuadMesh` has the exe's steps in the same order, which named this file's
  functions and, by where they are called, `R_SetStateInternal`, `R_FlushViewportAndScissorUnconditional`,
  `RB_Set2D` and `R_SetupDrawMethodArgs`; the render-target setters are named by their parameters. Confidence
  0.5-0.85 in `records/names.tsv`; the rest stay `sub_`.
- **What the rebuilt code shows for the port.** The mesh and tess uploads take one lock (critical section 0x34)
  around each use of the immediate context; the functions that draw take none themselves. Draw state is compared
  against the state's own record before each Direct3D call, so the same records can drive Vulkan binds. The whole
  exe draws with two calls only, `DrawIndexedInstanced` (five sites, four rebuilt) and
  `DrawIndexedInstancedIndirect` (one site, rebuilt; 20-byte arguments), always with 16-bit indices in the rebuilt
  ones, and dispatches with `Dispatch` and `DispatchIndirect`.
- Twenty-four things worth fixing are in the ledger, B0053-B0076. The ones the Vulkan device removes by how it is
  built: six binds per constant buffer (B0055), three
  lock round trips and two buffer maps per 2D quad (B0063). The ones to fix on the way: the dynamic vertex buffer
  filled without a check that the vertices fit (B0065), a geometry shader that stays bound (B0060),
  `R_BeginUpdateBatchedQuadMesh` returning a value it never set (B0062), 64-entry state arrays with no bound
  check (B0068; the Vulkan pipeline cache has no such limit).

**The game's render-state bits,** as the three creators read them (`GfxStateMap` in `include/gfx_d3d/r_state.h`).
This is what the Vulkan pipeline state is made from: the same bits, no Direct3D object in between.

| Field | Bits | Meaning |
| --- | --- | --- |
| `blend[target]` | 2-5, 6-8, 9-12 | colour: source factor, operation, destination factor |
| | 13-16, 17-19, 20-23 | alpha: the same three |
| | 24-27 | write mask (R, G, B, A) |
| `depth` | 0 | depth write |
| | 1-3 | depth test: 0 off, 1 always, 2 greater, 3 equal, 4 greater-equal, 5 less |
| `stencilFront`, `stencilBack` | 0 | stencil on (either face turns it on for both) |
| | 1-3, 4-6, 7-9 | pass, fail and depth-fail operations |
| | 10-12 | stencil test |
| | 13-20 | a mask the device state ignores: read and write masks are always 0xFF |
| `flags` | 0 | a blend state per target (otherwise `blend[0]` for all) |
| | 1-2 | culling: 0 none, 1 back, 2 front |
| | 3-4 | depth bias: 0-2 give bias 250, slope 2 and clamp 0.000001 a step; 3 gives -4, -4, -0.1 |
| | 5 | wireframe |

- Blend factors: 0 and 1 zero, 2 one, 3 source colour, 4 inverse source colour, 5 source alpha, 6 inverse source
  alpha, 7 destination alpha, 8 inverse destination alpha, 9 destination colour, 10 inverse destination colour,
  11 inverse second-source alpha. Operations are Direct3D's numbers (1 add, 2 subtract, 3 reverse subtract, 4 min,
  5 max); 0 is "off".
- Blending is enabled when either operation is on. The one that is off then keeps what the target has (factor
  zero for the source, one for the destination), it does not write the source.
- Stencil operations and tests are Direct3D's numbers less one (0 keep ... 7 decrement; 0 never ... 7 always).
- **Sampler bits** (a u16 per material sampler): bits 0-2 the filter (0-1 point, 2 linear, 3-6 anisotropic, 7 a
  linear comparison for shadow maps; anisotropy from `r_texFilterQuality` up to 16), bit 4 linear between mips,
  bits 3-4 mips allowed at all, bits 5-6, 7-8 and 9-10 the U, V, W address modes (wrap, clamp, border, mirror),
  bit 11 a white border instead of black. Comparisons are "greater". A Vulkan sampler is made from the same bits.
- **Vertex input:** every input layout begins with a per-instance `uint` at stream 15 (TEXCOORD15), then the
  declaration's inputs looked up in a fixed table per vertex type (12 types, up to 9 inputs; streams 0-2). The
  Vulkan pipeline's vertex input state comes from the same tables.
- **Buffer creation has vendor paths** the Vulkan device does not need: AMD's driver extension (a multi-GPU
  transfer mode per buffer) and NVIDIA's per-resource multi-GPU hint. Vulkan has no such split; one device
  allocator replaces both.
- **Shaders are made while the fastfile loads**, one device object per program, and only for the constants
  variant the device was made for; programs for other variants are loaded and kept as bytecode. A Vulkan device
  makes its shader modules at the same point, from the SPIR-V the converter produces for that bytecode.
- **Code textures** (what the engine binds by name rather than through a material: the scene depth, the
  volumetric-lights alpha, ...) are three arrays of 101 in the state: an image, a texture, or a render target
  (a part of the target's current surface, or one slice of it), tried in that order. The Vulkan device sees the
  same three cases.
- Front faces are clockwise, the scissor test is always on, and depth clipping is the caller's choice per draw.
- The depth tests on offer are always, greater, equal, greater-equal and less, with no less-equal: what a
  reversed depth buffer needs. Which the game's materials use is not confirmed yet.

**The game's shaders** (`tools/shaders/extract.py`): every shader in the fastfiles we have, read out of them into
`.work/shaders` (never committed) and listed in `analysis/BlackOps3_MSStore/renderer/shaders.tsv`, with what they
use in `shader_features.tsv`. 11,955 shaders, 1,832 of them different: 1,106 pixel, 225 vertex, 500 compute, 1
geometry. No hull or domain shader is among them. The fastfiles we don't have (`mp_patch.ff`, `en_mp_patch.ff`, the
maps) can hold more; the tool is run again when they are here.

**The shader converter** (`enhanced/gfx_vk/dxbc_convert.cpp`): Direct3D bytecode in, SPIR-V 1.6 out, with the list of
bindings `GfxVkShader_Create` takes. It has no dependencies and handles vertex, pixel, geometry and compute shaders (not hull or domain);
anything it doesn't know it refuses with a reason, it never guesses. All 1,832 take about 1.4 seconds.
- **Every index into an array stays inside it,** as Direct3D keeps it: temporaries, constant tables, and a compute group's shared
  memory. The last was missing at first. No Vulkan feature protects that memory, so a bad index could write over
  anything; with random data eight of the game's compute shaders crashed the software driver that way. The reference below has the
  same hole, so the comparison limits its indices too.
- **Every one converts, and passes `spirv-val`** for Vulkan 1.3.
- **Compared with a second translator.** `tests/vulkan/compare.py` runs a shader through ours and through
  vkd3d-shader (a test-only reference, nothing of it ships) with the same random textures, buffers, constants and
  inputs, and compares everything written. All 1,106 pixel, 225 vertex and 500 compute
  shaders give the same results, within a small tolerance for rounding. Vertex shaders are rewritten as pixel shaders for
  this, so that part checks their instructions; what only a vertex shader has is in the tests below.
- **Tests with known answers** (`tests/vulkan/test_convert.py`, in CI): small shaders put together in the test, run on
  the renderer's own device under the validation layer. They cover what Direct3D defines and Vulkan leaves open (NaN and
  infinity, division by zero, shifts past 31, conversions out of range), flow, indexing past the end, atomics and
  counters, mip levels, gradients, offsets, gathers, sizes, derivatives, and a draw with a converted vertex and pixel
  shader (position, vertex ids with a base vertex, integer attributes, front faces, `noperspective`).
- **48 deliberate mistakes** were put into the converter; 43 are caught. The first round caught fewer: the game's shaders
  often use trivial values (level 0, no bias), which hid mistakes in mip levels, gradients and texture sizes, so tests
  with known answers were added for those. The five left can't be seen on this driver: fine against coarse derivatives, centroid without multisampling,
  the invariant mark on positions, fused against separate multiply-add (Direct3D allows either), and how far a memory
  barrier reaches.
- **Not covered:** the geometry shader is only validated, never run. Loops are cut to 256 iterations in the comparison,
  because random data gives them random lengths. Nothing here has run on a real GPU's driver.

**The Vulkan device** (`enhanced/gfx_vk`): loader and function table, instance and device, memory, frames and
the timelines that tell how far the GPU is, upload memory, loading of resources' first contents, retire lists, the swap chain, shaders with their set layouts, state objects, the pipeline
cache, and `GfxDevice` (targets, clears, viewport, scissor, state, shaders, vertex and index buffers, constants,
samplers, textures, buffers, typed buffers, counters, draws direct and indirect, dispatch).
- It is built into the enhanced DLL by the normal build, so it compiles in the game's build environment and
  resolves everything it needs through the exe's imports.
- It runs in `tests/vulkan` on a real Vulkan implementation (Mesa's software driver in CI), under the Khronos
  validation layer. A compute dispatch fills a texture and a buffer; three draws with different constants, depth and
  blend states sample that texture; the frame is read back and compared pixel for pixel. That covers the Direct3D
  conventions (y up, clockwise front), state taken from what is bound at the draw, no new pipeline on later frames,
  upload memory growing, and freed memory coming back only after the frames that could use it. A second
  test shows frames in a window (a headless surface), sent whole and in parts, and changes its size and V-Sync.
- Eight deliberate mistakes were tried (no viewport flip, swapped front face, a skipped layout change, an ignored
  state change, resources never retired, ...); all eight fail the run, two of them through validation messages
  alone.
- All the Vulkan tests run with the validation layer's synchronization checks, because a software driver hides a missing
  wait. They found two: a swap chain image changed layout before the display was done with it (and was presented without
  waiting for the change back), and the wait after
  filling a counter named only clears. Both are fixed; layer 1.4.341 no longer reports either (1.3.275 does), and it
  does report the counter's wait when it is left out altogether. The checks don't
  see what shaders do to buffers here, so the tests count those barriers instead.
- CI's validation layer is newer than the one the tests were written under, and it found a real fault on the first
  run: the semaphore a present waits on was kept per frame, and the presentation engine can hold it until that
  image is acquired again. It is per swap chain image now.

**The device-layer functions on Vulkan** (`enhanced/gfx_vk/layer_*.cpp`): 149 of the engine's functions have a version that
calls the Vulkan device. They are the ones a draw goes through: textures, buffers, constants, samplers, render states,
shaders and their arguments, vertex streams, render targets, clears, viewport and scissor, compute dispatch, meshes and
four of the five draw functions (not the lens flares' queries), the loaders of shaders and vertex layouts, and everything in
`src/` that makes a buffer, a texture or a render target: 2D, arrays, 3D, cubes, streamed images and their fallbacks, images
from the fastfiles' pixels, read-write textures, targets with all their views, and the back buffer. And the frame around them:
getting a render state ready, the queries, copying targets, presenting, and following the window's size (`layer_frame.cpp`).
And the start (`layer_startup.cpp`): the device, the monitors and their display modes, the window's swap chain, and everything
made before the first frame. And the window from then on (`layer_window.cpp`): fullscreen, changes of the video mode, the
window's messages, and the renderer's end. And the 2D that menus and the HUD are made of (`layer_backend.cpp`): every 2D command's
triangles, text, the parts of a menu that go to a texture first, its masks, and the end of a frame. And the first of what only 3D
scenes and films use: occlusion queries, draws with images of their own, streamed cube arrays, images the code makes, materials'
constants and films' textures. And a 3D scene itself (`layer_draw3d.cpp`): the function that draws one from start to end, with its
volumetric lights, and the first passes it needs (`layer_postfx.cpp`): finding which lights reach which part of the screen, the lights' constants, the
exposure and the kept sun shadow map. And what lights the scene from that (`layer_lighting.cpp`): sorting the screen's tiles by what is in
them, the lighting itself, which starts as many groups as a shader counted (`GfxContext::DispatchIndirect`), and the table that grades
the colours. And what comes after it (`layer_effects.cpp`): both kinds of anti-aliasing, the particles that compute shaders draw, and
order-independent transparency; those particles' passes wait for each other here, unlike the original (B0133, B0134). And the lens flares' visibility queries (`layer_flares.cpp`). And what goes the other way or happens rarely (`layer_capture.cpp`): pictures read
back for screenshots and clips (`GfxReadBackObject`: the recording thread copies and sends at once, any thread may wait), thumbnails
from JPEG and PNG files, settings that wait for a restart of the renderer, glass, and models players made.
- **How they replace the originals.** Each has the engine function's name inside `namespace gfxvk` (`layer.h`). The
  build puts them in a second table, `t7_vulkan_redirects`, beside `t7_redirects`: the exe's address and our function.
  When Vulkan is chosen and has started, the loader (`runtime/loader`) writes that table first, then `t7_redirects` without the
  functions the first already replaces. Without it the game draws with Direct3D as before.
- **The engine's bookkeeping stays.** They leave the same bytes in the state, the targets and the engine's globals as the
  originals. The pointers the engine stores are our own reference-counted objects (`gfx_object.h`) whose first three
  methods work, so the 40 functions that only add or release references run as they are. Any other
  Direct3D method called on one stops the game and names the method.
- **Compared with the reconstruction.** `tests/vulkan/test_layer.py` makes 6,000 random calls (three times, with
  different seeds) through both, the reconstruction on a Direct3D that only remembers what is bound. After each call the
  engine's state, targets, globals, errors and return value must be equal, and so must everything bound.
- **Compared with known pixels.** The same test draws through the engine's functions: quads, batched quads with a
  scissor, a target read by the next pass, partial clears, slices, depth, channel masks, an empty viewport, constants that
  stay or change between frames and draws, tess vertices, prepared and indirect draws, and compute whose result a draw
  reads. Four frames each.
- **What is made is compared too.** `test_layer.py create` makes 400 random textures, buffers and targets per seed both ways,
  the reconstruction on a Direct3D that remembers every description. Each image and view Vulkan was asked for must be the
  one described: size, levels, slices, kind of view, format, what may be done with it. The memory statistics, the engine's
  own fields and the mip levels copied must match as well. Then images of every map type are made from random pixels and
  read back level by level, and streamed up and down, also while a frame is using them.
- **What reaches the window.** `test_layer.py present` puts random pictures on the back buffer, presents them, and compares what
  the window's images received, byte for byte. It covers no window yet, V-Sync on and off, the game's size and the window's
  changing separately, a window that changes while a frame is being shown or is minimised, and a lost GPU, which has to end in the
  game's own error and not in a wait without end. The queries are asked from two threads, with a GPU that is held back. The
  window-size change is compared step by step with the original's.
- **The start, both ways.** `test_layer.py start` runs it on a described Windows with three sets of monitors (one; several with a
  detached, a mirroring and a very small one; ten that say nothing), and without a monitor or a Vulkan driver, which has to end in
  the game's own error. Then the original's start and ours fill the same 9 MB of the engine's data: every word must be equal, or be
  alike objects (1,203 of them), and the 173 MB of memory asked for must hold the same. Last, three frames are presented. The
  bodies that only differ in the calls to the device are shared by both (`include/gfx_d3d/r_startup_bodies.h`).
- **Fullscreen in all its turns,** in the same run, against a Windows and a driver the test plays: started in fullscreen; the monitor lost at
  a present, lost before one, refused for longer, never available; Alt+Tab and back; another rate, a rate Windows refuses, a size
  the monitor lacks; borderless and back; another monitor, one that isn't there. Then the renderer's end, where the validation
  layer checks that nothing is left (the original leaves some buffers to the process's end; ours are found and destroyed).
- **Whole frames of 2D.** The `draw` part also runs the engine's own frame functions, from the frontend's data to the finished frame:
  letters that change every frame, overlap, are empty or reach past the cache; a part of the menu drawn to a texture with its margin
  and scissor, then shown; the filter over the frame; masks with every kind of reference. Six frames, read back. Only the commands
  themselves are the test's: the exe's own command functions, which call no Direct3D, haven't run on this yet.
- **How text gets to the GPU.** The game draws letters into a 2,048 x 2,048 picture in memory and notes which rectangles changed. The
  original copies all 4 MB of it whenever one letter is new (B0120); the Vulkan version copies the changed rectangles through the
  frame's upload memory, after joining those that overlap, since a Vulkan copy may not write a pixel twice.
- **Occlusion queries.** A square's pixels are counted between two points outside any render pass, so a query may span passes; it
  ends with its command buffer at the latest. The engine asks for the answer two frames later, when it is there without waiting.
  The `draw` part checks lights in the open, behind something, half behind it and over the screen's edge, for seven frames.
- **Films.** The original copies each frame through a staging texture. Here the pixels go through the memory loads use, ahead of the
  frame being recorded, so any thread may do it. For that, a load no longer lets other threads see the layouts a texture passes
  through on the way. Tested with pictures sent from another thread while a frame is recorded; the decoder itself (Windows'
  Media Foundation) has not been run with it.
- **A scene both ways.** The scene draw and the passes in it run against the original's code 48 times per seed, into an image and for
  the screen; at each of their 30 or so steps, what is bound for compute, the samplers, the scissor and the engine's state must be the
  same. Then the volumetric lights are drawn and blurred twice on Vulkan and read back, and so is a pass over a list of tiles.
- **9 deliberate mistakes in the compute passes' calls to Vulkan**; the one left binds a buffer that is bound already. Of 35 in the bodies they share with the original's
  version, the comparison with the exe finds 34; the other changes nothing. Its first round missed two: a case was added for
  one, and the other showed that half the cases of a test were being left out (docs/verification.md).
- **28 deliberate mistakes in queries, films, cubes and draws with their own images**; two are left: one changes nothing, the other is in
  code shared with the original's version, where the comparison with the exe catches it. The first round missed seven more, four
  of them only because of how the trial was run; the test was extended for the other three.
- **42 deliberate mistakes in the 2D part**; two are left: one only uses more memory, and the other is in code shared with the
  original's version, where the comparison with the exe catches it. The first round missed eight more, and the test was
  tightened for them.
- **43 deliberate mistakes in fullscreen and the end**; two are left: one changes nothing, one leaves pipelines behind, and this test
  makes none. The first round missed four more, and cases were added for them.
- **49 deliberate mistakes in the start**; one is left, which sets a setting to the value it has. The first round missed two more,
  and the test now begins with other values in their place.
- **46 deliberate mistakes in the frame part**; four are left, and none changes anything: two marks that later code sets
  again anyway, and two shortcuts. The first round missed five more, and cases were added for them.
- **43 deliberate mistakes in the creation part**; the one left changes nothing (it asks for one level where one was asked for).
  The first round missed seven, and cases were added for them.
- **49 deliberate mistakes in the drawing part** were tried; one is left, which binds the same targets a second time and changes nothing.
  The first round missed 17, and the comparison of what is bound and several scenes were added for them.

**Not done or not checked:**
- **No playable map has been drawn with it in the game.** The start, the films, the title screen and the main menu have, with the 3D
  scenes behind them (see "In the game"). A map needs `mp_patch.ff` and `en_mp_patch.ff`.
- **Two functions on the boundary are not rebuilt** (`141D6F610`, `141E087C0`): they only release objects, which works on ours as it is.
- **Five rebuilt functions have no Vulkan version and need none:** the workers' four (`R_DrawDepthCmd`, `R_DrawLitCmd`, `141DF13F0`, and
  `141D4AA40`, which runs what they recorded; see "Worker threads don't record") and `RB_ClearRenderTargetForMultiGpu`, which only does
  something with several GPUs.
- The Vulkan functions record on one thread, as the game does. A frame takes another descriptor pool when one is full, and the table of
  pipelines grows, so a scene with many draws loses none.
- **The immediate present mode** has not been used: the test driver's window doesn't offer it, only mailbox and FIFO.
- **Frame pacing has not run on a real display.** As with Direct3D (P0018, docs/presentation.md), a frame waits before it reads the keys and the
  mouse until no more than `r_maxFrameLatency` pictures are ahead of it (`GfxVk_WaitForDisplay`, from `R_WaitForFrameLatency`). With V-Sync
  that is when they are on screen (`VK_KHR_present_wait`), without it, or on a driver that lacks that, when the GPU has drawn them. The
  software driver lacks it, so the test answers in its place.
- **Exclusive fullscreen has not run on a real driver.** The software driver doesn't have the extension, so the tests answer in its
  place (see "Exclusive fullscreen"). The monitor's gamma curve is not carried over; the original only ever made it straight.
- **Depth on AMD.** Their GPUs have no 24-bit depth, so D24S8 becomes a 32-bit float there. A
  depth bias counts in steps of the format, so its strength could differ; not seen yet, because nothing has run on one.
- **New resources are zeroed.** Direct3D's drivers do that; Vulkan leaves whatever was in the memory, and ours is used again.
  Compressed textures aren't (Vulkan can't clear them); the engine fills those at once.
- Image layouts are kept per whole image, so reading one mip level while drawing into another reads as empty. The game's render targets all
  have one level, so it can't happen there.
- A change of constants writes a whole descriptor set. Dynamic offsets would avoid that; it matters for speed only.
- Hull and domain shaders are not converted, so tessellated draws are refused.
- The Vulkan device has only run on the software driver, never on a GPU and never on Windows (the Win32 surface
  code in `vk_platform_win32.cpp` is compiled but has not run).
- `GfxDevice` has no resolves, no multisampled targets and no reading of depth while it is the depth target. The game asks for none of
  them: every target has one sample, and it never makes a read-only depth view.
- The converter needs a GPU with the
  features listed in `CreateDevice` (`vk_device.cpp`); the device refuses to start without them.

## In the game

Turn on Options > Graphics > Advanced > Vulkan Renderer and start the game again, or start `BlackOps3.exe` with `+vulkan`
(docs/menus.md, "A choice of renderer"). Run so far under Wine on this project's test machine, with the software Vulkan driver: the start, the
loading of all the front end's fastfiles (their shaders converted as they load), the intro film, the title screen, a popup and the main
menu, up to the point where multiplayer needs the missing `en_mp_patch.ff`. The title's burning "III" and the main menu's smoke and
sparks are 3D scenes: about 120 draws and 80 compute passes each. They look as they do with Direct3D there, compared by eye. At 1280x800
a scene takes the software driver about 7 seconds, spread over its own shaders (the heaviest is the light pass, `2d7679c8...`), so to see
them, run in a small window with a low `ResolutionPercent` (`players\config.ini`). None of these times say anything about a real GPU.

What only the game showed, each fixed:
- **Calls that went round the switch.** 13 functions have two replacements, the enhanced build's Direct3D one and the Vulkan one. The
  linker tied 72 calls inside `recon.dll` to the Direct3D one, so on Vulkan nothing was ever presented. These calls now go to the exe's entry,
  where the loader has put the jump to the version in use (`through_exe_asm` in `tools/build_recon.py`). The Vulkan tests compile the
  same code as one program and could not see it.
- **Unloading a zone.** Before a fastfile's assets go, `1414E03E0` takes the shaders and the input layout off the device, by the render
  state's own global, which the scan for Direct3D calls didn't know as a context. On Vulkan it stopped the game: at the end of
  every session drawn with a shader still bound (first seen quitting from fullscreen, which lost the settings), and it would have at the
  end of every match. The scan knows that global now; this was the only function it had missed.
- **Memory.** With no frame ever ending, each start on the dynamic vertex buffer (17.5 MB) took a new copy: 8 GB in half a minute. A
  consequence of the first one; copies are used again once frames end.
- **Shaders at any address.** The converter wanted a shader on a 4-byte boundary, which files have and fastfile memory doesn't. The
  test converts each shader from an odd address too now.

## Worker threads don't record

The engine has the code for worker threads that record parts of a frame into command lists, and it looked like something the Vulkan
version had to do too. The PC game never does it:

- The setting for it, `r_cmdbuf_worker` ("Process command buffer in a separate thread", `149106640`), is registered as off. The code that
  uses it (`141D717A0`, `141DCB3C0`, `141DE1E70`, `141DE2790`) only reads it, and nothing in the exe turns it on.
- Nothing makes the contexts to record into. There is no `CreateDeferredContext` call on the game's device, and the workers' contexts are
  only ever marked as not the immediate one (`141D4A4F0`); their Direct3D pointer stays null. Turning the setting on would use it (B0128).

So one recording thread loses nothing against the original. Recording on several would be a new feature, for speed: a command pool,
upload memory and descriptors per list, and the image layouts each list expects and leaves, joined when the lists are run.

## The work, in order

1. **Rebuild the rest of the boundary in `src/`,** verified function by function, starting with what every draw
   goes through. Done: shaders and their arguments, input layout and vertex streams, render targets, viewport and
   scissor, four of the five draw functions, the three state-object creators, all five draw functions, the code-constant and code-texture
   setters, the sampler and input-layout creators, the post effects' per-view set-up, the shader loaders, buffers and textures with
   their views. render targets and their clears. Done too: the render states' set-up, the workers' command lists, the queries, the start. The window procedure, mode changes,
   shutdown, the 2D, films and occlusion queries too. The 3D scenes' draw loop, their volumetric lights and the workers' recording too. The lighting, anti-aliasing, particles, transparency and
   captures as well. **Done:** 177 of the 179; the other two only release objects.
2. **Shaders out of the fastfiles,** then the DXBC to SPIR-V converter. **Done** for the fastfiles we have, and the cache.
3. **The enhanced versions of the device-layer functions,** each calling `GfxDevice`, and what `GfxDevice` still
   lacks for them. **Done:** 149, everything a draw goes through, everything that is made, the frame, the start, fullscreen, the end and the 2D.
   A frame with only 2D in it now reaches no function that still needs Direct3D, by following the calls from the render thread's
   loop and from each of the 2D commands (calls through function pointers aren't seen that way). 3D scenes too.
4. **Switch-over,** behind a setting until it matches: start-up makes the Vulkan device in place of the Direct3D
   one (`+vulkan`). The main menu works; next is a map.
5. **What Vulkan is for:** Reflex, the late latch on the GPU side, refresh rates and the menu options
   (docs/menus.md).
