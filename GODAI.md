# Godai: engine changes

Godai is Godot 4.8 with changes for one game. This file lists every change we
make, try or consider, with why and what it measured. Each change lives on its
own branch from `sidereal-4.8` (tag `4.8-stable`) until it proves itself.

Rules: a change goes in only if it beats stock Godot on measured frames or load
times, with the same image, and nothing drawn less. Keep each change small, so
rebasing on a new Godot release stays cheap. Note upstream PRs or proposals, so
we can drop our change when upstream lands one.

## In progress

- **Branding as Godai** (`sidereal-brand`). Product name, binary name, icons.
  Data and config folders keep Godot's names, so settings and game data stay
  put. Reviewed; waiting for the final icon.
- **Instance batching for MultiMesh** (`sidereal-4.8-batch`). Backport
  upstream's instance batching (master, #125808) and extend it to merge
  MultiMeshes that share a mesh and material. Forests draw 1,100-1,400 visible
  and 800-1,250 shadow draws a frame.
- **Cache far shadow cascades** (`sidereal-4.8-shadowcache`). Shadows were 3.7
  of 8.0 ms in dense forest. Near cascades render every frame (wind sway); far
  ones only when the sun turns, the camera moves enough, casters stream in or
  out, or settings change. Thresholds are settings; off unless enabled.

## Possible

- **Geomorphing between mesh LODs.** LOD switches pop because each level is a
  separate mesh. If the importer recorded, for every vertex, where it ends up in
  the next simpler level, the vertex shader could slide vertices between levels
  over a distance band: nearly free at runtime, no pop. Godot's automatic LODs
  (meshoptimizer simplification) don't keep that correspondence, so the change
  is in mesh import plus a per-vertex blend in the scene shaders. First record
  a slow flight to see which pops actually show; picture-to-model switches
  (impostors) are a cross-fade problem for the game, not this.
- **Parallel decode of large compressed resources.** A 219 MB compressed planet
  decodes 211,774 4 KiB Zstd blocks serially on the main thread; parallel
  blocks could save an estimated 0.4-0.7 s of 1.0 s. Low priority. Upstream
  issues #77820, #109408.

## Tried, not kept

- **Depth/shadow-pass flag for custom shaders** (an `IN_DEPTH_PASS` built-in),
  so cut-out foliage could skip work in the depth prepass and shadow passes.
  No measurable gain: Godot's depth variants already strip colour work, and
  shadow cost here is fill and overdraw, not shader math. Patch kept outside
  the repo. Upstream proposals #4443, #15797.
- **Faster impostor picture capture** (async viewport readback, GPU texture
  compression). Not needed: the game caches pictures on disk and will ship
  them baked.

## Not engine work

Per-tree GPU culling of MultiMesh instances (camera and per-cascade volumes)
runs from the game's own C++ extension on stock 4.8 and cut a dense-forest
frame from 8.07 to 5.55 ms. Most frame wins so far came from how the game feeds
the engine, not the engine itself.
