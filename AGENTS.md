# AGENTS.md: Godai

Godai is our fork of Godot 4.8, the engine of the game Sidereal (`~/Projects/sidereal`).

- **Never open an issue, pull request or comment on upstream Godot's repo.** They have an anti-AI policy and we respect it. Engine fixes stay in Godai. Reading their code and history is fine.
- **Careful with `gh`:** this is a GitHub fork, so `gh` may pick `godotengine/godot` by itself. Always pass `--repo suvikyi/godai`. Never push to the `upstream` remote.
- Read `GODAI.md` before changing the engine: it has the branches, the rules for a change and every change so far. Add yours to it.
- Build: `scons platform=linuxbsd target=editor production=yes lto=none -j6 progress=no`. The game's tools run `bin/godai.linuxbsd.editor.x86_64`, so don't replace it while other agents are using it; give trial builds an `extra_suffix=`.
- **No full rebuilds unless required.** Prefer incremental builds; note that `extra_suffix=` creates a separate object set and forces a full rebuild, so only use it when the main binary genuinely can't be replaced.
