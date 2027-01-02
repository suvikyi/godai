# Godai: engine changes

Godai is Godot 4.8 with changes for one game. This file lists every change we
make, try or consider, with why and what it measured.

Branches: `master` mirrors Godot's `master` and never carries our changes.
`godai-4.8` is our engine, built on Godot's `4.8-stable` tag, and is the fork's
default branch. Each change lives on its own branch from `godai-4.8` until it
proves itself. A new Godot release gets a new branch (`godai-4.9` from
`4.9-stable`) with our changes carried across; the old one stays as it was.

Rules: a change goes in only if it beats stock Godot on measured frames or load
times, with the same image, and nothing drawn less. Keep each change small, so
rebasing on a new Godot release stays cheap. Note upstream PRs or proposals, so
we can drop our change when upstream lands one.

## In progress

Nothing right now.

## Done

- **Lock shader data when reading global-parameter shadow hooks** (2027-01-02).
  `MaterialStorage::_global_shader_parameter_moves_shadows()` and
  `material_set_param()` read `shader->data`, `uses_vertex_shader()` and
  `uses_global_parameter()` on the render thread without `shader->mutex`, while
  `shader_set_code()` may replace `shader->data` on the main thread under that
  lock. Both now take `shader->mutex` for those reads (copying results before
  callbacks/update-queue work) so separate rendering cannot race a hot shader
  reload. No lock-order reversal: callbacks and material update-list work stay
  outside the shader lock.

- **Upstream 4.9 separate render-thread fixes imported** (2027-01-02).
  Pulled from Godot master into `godai-4.8`: #125355 (queue
  `RenderingServer::tick()` and `pre_draw()` to the render thread), #126599
  (dedicated render thread loop instead of a WorkerThreadPool pump task),
  #126350 (take `RenderingDevice` ownership back after the render thread
  exits), #126477 (more culling chunks for better thread balance), #126585
  (Metal resize crash), #126573 (macOS embedded editor crash), plus #126034's
  softened warning and `ProjectSettings.xml` experimental-tag removal (its
  new-project default was intentionally not imported). No fork changes were
  reverted; `rendering_server_default.*` now matches upstream master.
  Verified: trial `prthreads` build clean; windowed `--render-thread separate`
  smoke captures (flight, sector) run, headless planet chunk test passes, and
  Sidereal's quick suite is 144/150 with the same 6 pre-existing failures on
  the stock 4.8 binary. Open Sidereal-side Separate blockers found by audit:
  `LitPen` destructor RD frees on the main thread (reproduced as leaked
  resources on flight capture exit) and `PlanetMultimeshCuller` async cleanup
  lifetime.

- **Post-opaque MRT normal-roughness pass, depth-NR front-to-back sort, and `IN_NORMAL_ROUGHNESS_PASS`** (2026-12-31).
  In Forward+ (`render_forward_clustered.*`, `scene_shader_forward_clustered.*`,
  `scene_forward_clustered*.glsl`, `effects/resolve.*`, `resolve.glsl`,
  `shader_types.cpp`, `scene_shader_forward_mobile.cpp`), split normal-roughness
  consumers into pre-opaque (SSAO, SSIL, SSR, SSCS, VoxelGI, SDFGI, compositor
  effects, debug normal view) and post-opaque (`hint_normal_roughness_texture`
  for ink lines). When only post-opaque consumers need normal-roughness, the
  depth pre-pass stays `PASS_MODE_DEPTH` (depth-only, no fragment shader on
  opaque geometry) and the opaque color pass emits `normal_roughness` as MRT
  attachment 3 (`COLOR_PASS_FLAG_NORMAL_ROUGHNESS`, resolved before the
  transparent pass via depth-aware `Resolve::resolve_normal_roughness()` under
  MSAA). Also added front-to-back `RENDER_LIST_DEPTH` sorting for pre-opaque
  depth-NR passes and exposed the `IN_NORMAL_ROUGHNESS_PASS` spatial shader
  built-in (`false` on Mobile). Verified 0/2,073,600 differing pixels vs stock
  under MSAA 2× + Ink ON; on RX 7600 in summer `taiga` (`alt=20 m`, 1080p,
  MSAA 2×, Ink ON), `Render Depth Pre-Pass` fell from 18.60 ms to 1.09 ms
  (Ink ON overhead +16.44 ms → ~0 ms).

- **Parallel Zstd/compressed block decode in `FileAccessCompressed`** (2026-12-31).
  In `core/io/file_access_compressed.{h,cpp}`, reads spanning `>= 16` compressed
  blocks on non-pool threads (`WorkerThreadPool::get_thread_index() == -1`,
  avoiding group-wait deadlock on pool threads) now bulk-read the contiguous
  compressed span and decompress full interior blocks in parallel via
  `WorkerThreadPool::add_native_group_task()` while decoding the tail block on
  the calling thread; `open_after_magic()` also reads the block-size table in
  one bulk read. Loading `world/planets/terran_1_98m.res` (471 MB compressed,
  177k blocks) dropped from 634.4 ms to 249.8 ms median (2.54× faster, identical
  content hash); 1,092/1,092 roundtrip checks passed across FASTLZ, DEFLATE,
  ZSTD, and GZIP. Upstream issues #77820, #109408.

- **Per-instance opaque stencil reference on GeometryInstance3D** (2026-12-29).
  Added `GeometryInstance3D.stencil_reference` (`0..255`, default `0`, wired through
  `RenderingServer.instance_geometry_set_stencil_reference()` and
  `RenderGeometryInstance::set_stencil_reference()`) so opaque instances can
  write a stencil tag in their existing opaque color pass without duplicating
  shared materials or issuing a second draw call (`scene/3d/visual_instance_3d.*`,
  `servers/rendering/rendering_server*`, `rendering_method.h`,
  `renderer_scene_cull.*`, `renderer_geometry_instance.*`,
  `dummy/rasterizer_scene_dummy.h`, `forward_clustered/*`, `forward_mobile/*`).
  Only applies to opaque color-pass surfaces whose shader does not declare its
  own `stencil_mode` (so transparent surfaces like glass stay untouched and
  character shaders keep their own stencil values), skipped in reflection-probe
  renders, and sets `used_opaque_stencil` so the depth pre-pass runs cleanly.
  Used by `LookInk` to mark subjects (`stencil_reference = 1`) for the
  `THICK_SUBJECTS_FAINT_REST` / `THICK_SUBJECTS_ONLY` screen-space ink pass
  while keeping shared materials intact for `LookPaint` tile swaps. On an
  RX 7600 (RADV) in `flight_test`, `THICK_SUBJECTS_FAINT_REST` adds `+0.094 ms`
  over stock faint ink (external view: 2.672 to 2.766 ms median) and
  `THICK_SUBJECTS_ONLY` is `-0.055 ms` faster (2.617 ms) via hardware stencil
  rejection.

- **Global diffuse light toning and coloured shade** (2026-12-29).
  Added `RenderingServer.diffuse_tones_set(tones, softness, shade_color, shade_tint)`
  wired into `SceneData` UBO (`diffuse_tone_params`, `diffuse_tone_shade`) and
  applied in Forward+ (and Forward Mobile) built-in diffuse lighting
  (`servers/rendering/renderer_rd/shaders/scene_forward_lights_inc.glsl`,
  `scene_forward_clustered.glsl`, `scene_forward_mobile.glsl`). Quantizes
  `diffuse_factor * shadow` into 2, 3, 4 (or up to 16) flat tones (`0` = stock)
  with screen-space normal/shadow derivative AA and fixed-disk PCF sampling when
  active so soft shadows have no stipple noise or camera-motion crawling. Local
  lamps (omni, spot, area) keep distance and cone attenuation smooth outside
  quantization and soften tone edges to avoid grazing ceiling/wall rings.
  Specular, reflections, and custom `light()` shaders are untouched; shade colour
  multiplicatively tints `ambient_light` on the unlit side so dark rooms never
  glow. On an RX 7600 (RADV), switching from `0` to `3` tones (`shade_tint = 0.45`)
  added `+0.047 ms` in `military_base_test` (5.946 to 5.993 ms median) and
  `+0.044 ms` in `flight_test` (3.049 to 3.093 ms median).

- **Branding as Godai.** Product name, `--version`, binary name
  (`godai.linuxbsd.editor.x86_64`), Linux desktop files, and the lead's komainu
  logo in the window, splash, About, project manager and editor icons; its SVG
  source is `misc/godai/icon_source.svg`. Data
  and config folders keep Godot's names (`~/.local/share/godot`, `user://`),
  so settings and game data stay put; GDExtension compatibility and every
  licence notice are unchanged; About says Godai is based on Godot Engine.

- **Cache far shadow cascades.** Setting
  `rendering/lights_and_shadows/directional_shadow/cascade_cache` (off by
  default; Forward+ only, a no-op on Mobile and Compatibility). Cascade 0
  renders every frame; farther cascades reuse their atlas until their
  texel-snapped fit no longer covers the view (re-rendered the same frame), or
  their casters, shader parameters that move vertices or cut-outs, LOD inputs,
  shadow settings or the light change (spread to one cascade a frame, at most
  2 frames late). Wind sway driven by `TIME` freezes in far cascades, by
  design. With the game's per-tree culling, dense forest GPU went 5.78 to 4.14
  ms and shadows 2.30 to 0.68 ms; walking mean 5.56 to 4.39 ms; fast turns
  cost the same as stock. Small edge speckles remain where 16-bit shadow depth
  rounds differently from stock's moving depth origin. The game grows its
  culled caster volumes by the cache margin when the setting is on.

- **Global shader parameters no longer touch every instance** (2026-12-23). The
  cascade cache had each change of a global that a caster's vertex or cut-out
  code reads notify every instance with such a material. A game that sets a few
  each frame (wind, trodden ground, what the camera sees through) paid for it on
  the CPU, cache on or off: 7.5 ms a frame with 13,000 MultiMesh instances, 0.01
  on stock. Now the change is only counted, and far cascades that are otherwise
  still good follow it 15 frames apart
  (`DIRECTIONAL_SHADOW_CACHE_GLOBALS_FRAMES`). The environment test went from
  47-95 to 105-152 fps. A material's own parameters still notify.

- **Fix audio mixer use-after-free on playback bus details** (2026-12-25).
  `AudioServer::_mix_step()` loaded `playback->bus_details` and copied the
  struct while `_cleanup_lists()` freed retired blocks after two frames without
  checking whether the audio thread was still reading them (upstream issue
  #124217). The mixer now announces its read with an atomic counter
  (`BusDetailsReadGuard`) across the load and copy (no locks or allocations on
  the audio thread), and `_cleanup_lists()` detaches newly retired blocks before
  checking that no reader is active before freeing them. Also fixed
  `SafeList::begin()` to increment `active_iterator_count` before loading
  `head`, closing a separate use-after-free window with `maybe_cleanup()`.
  Covered by C++ concurrency tests in `tests/servers/test_audio_server.cpp` and
  `tests/core/templates/test_safe_list.cpp`.

## Possible

- **Find out why "Setup Sky" got cheaper.** The engine comparison shows the
  Setup Sky step at 0.059 ms on stock Godot and 0.001 ms on Godai, and none of
  our changes touch the sky. Not counted as a gain until we know why; it could
  be a measurement or ordering difference rather than less work.

- **Geomorphing between mesh LODs.** LOD switches pop because each level is a
  separate mesh. If the importer recorded, for every vertex, where it ends up in
  the next simpler level, the vertex shader could slide vertices between levels
  over a distance band: nearly free at runtime, no pop. Godot's automatic LODs
  (meshoptimizer simplification) don't keep that correspondence, so the change
  is in mesh import plus a per-vertex blend in the scene shaders. First record
  a slow flight to see which pops actually show; picture-to-model switches
  (impostors) are a cross-fade problem for the game, not this.

## Tried, not kept

- **Depth/shadow-pass flag for custom shaders** (an `IN_DEPTH_PASS` built-in),
  so cut-out foliage could skip work in the depth prepass and shadow passes.
  No measurable gain: Godot's depth variants already strip colour work, and
  shadow cost here is fill and overdraw, not shader math. Patch:
  `misc/godai/attempts/depth_pass_flag.patch`. Upstream proposals #4443,
  #15797.
- **Instance batching for MultiMesh.** Backported upstream's instance batching
  (master, #125808; no measurable change alone, so not kept: upstream will ship
  it) and extended it to merge MultiMeshes that share a mesh and material.
  Draws fell 1,974 to 1,083 and 2,646 to 1,230 in two forest views, but GPU
  time rose 0.31 and 0.44 ms on an RX 7600 (RADV); CPU saved only 0.06-0.12
  ms, as draw submission was never the bottleneck. The cost came mostly from a
  per-vertex lookup of each instance's source; a power-of-two slot pool
  (source and index by shift and mask, no lookup buffer) might recover it, but
  would at best break even here. Moot for trees once they draw through the
  game's indirect GPU culling. Patch: `misc/godai/attempts/multimesh_batching.patch`.
- **Faster impostor picture capture** (async viewport readback, GPU texture
  compression). Not needed: the game caches pictures on disk and will ship
  them baked.

## Not engine work

Per-tree GPU culling of MultiMesh instances (camera and per-cascade volumes)
runs from the game's own C++ extension on stock 4.8: a dense-forest frame
went from 8.01 to 5.77 ms GPU, with no view slower. Most frame wins so far
came from how the game feeds the engine, not the engine itself.
