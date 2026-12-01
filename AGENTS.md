# AGENTS.md

glitchfall: a cmatrix fork (GPL-3.0) with themes, a TOML config, a command key and plugins. Everything is in `src/glitchfall.c`.

**Read `CLAUDE.md` before changing anything.** It has the build commands and the architecture, and it lists which other files to update together. Tools that load this file may skip `CLAUDE.md`, so open it yourself.

## Build

```sh
autoreconf -i && ./configure   # once
make                           # build
make start                     # build and run ./glitchfall
```

## Plugins: creating or editing one

Plugins are programs under `plugins/<name>/` (bundled) or `~/.config/glitchfall/plugins/<name>/` (user; **wins over a bundled one with the same name**). glitchfall opens one with `ctrl+g`, then the plugin's key: `p` props, `j` sysmon, `k` rainctl. Free plugin keys: `o , . [ ]` (`y` is the template's). `?`, `/`, `q`, `R`, digits and the scene letters `h u l m n f i` belong to glitchfall; `src/glitchfall.c`'s `plugin_scan()` reserved string is the truth.

Full how-to: `.agents/skills/glitchfall-plugin/SKILL.md`. Protocol reference: `docs/PLUGINS.md`. Short version:

1. `cp -r plugins/_template plugins/<name>`, then set `name`, `description`, `key` in `plugin.toml`. Pick a free right-hand key.
2. `run` (executable, any language) prints a frame and then `end`:
   - **bars mode**: `bar <label> <value> <max> [unit]` lines (see `plugins/sysmon/run`)
   - **canvas mode**: one `row <text>` per screen row, drawn over the rain (see `plugins/rainctl/run`). Space = transparent, U+00A0 = opaque, `^r^g^y^b^m^c^w^o^t` colours (uppercase bold).
3. Draw canvas scenes with the theme's rain glyphs (`Glyphs`/`Canvas.glyph` in rainctl), not ASCII or box lines.
4. Test by piping `key`/`quit` into `run` with `GLITCHFALL_ROWS=10` (see the skill), then `make start`.
5. New plugins and `plugin.toml` changes need a glitchfall restart.

rainctl scenes are classes in `SCENES` in `plugins/rainctl/run`, one file each in `plugins/rainctl/scenes/` (shared code in `plugins/rainctl/rainlib/`): cpu, gpu, traffic, memory, gauges, all, aqua, pioneer. Their keys, help labels and typed words are one table, `[scenes]` in `plugins/rainctl/plugin.toml`, read by both glitchfall and rainctl. The skill explains how to add one; `make check` checks the table, the classes and the docs agree.

## For agents: a new scene is a class, not a new program

- Start your session **in this folder** (`cd ~/projects/cmatrix`), so this file is read and `make` works.
- A new animated scene (a city walk, a forest, a dashboard) is a **class in `plugins/rainctl/run`**, added to `SCENES`.
  Read `scenes/pioneer.py` (3D: pixel grid, depth, projection) and `scenes/aqua.py` (CPU-driven pace) first and copy their shape:
  `__init__(rows, cols, data)`, `key(k)`, `step()`, `draw(c)`, `status()`.
- Never write a standalone curses program or a single file under `plugins/`: a plugin is a folder with `run` and
  `plugin.toml`, and scenes draw only through `Canvas` (`c.put`, `c.glyph`, `GLYPHS.shade`). No emoji: glyphs only.
- Wiring a scene to a key: commit `a408f2e` (the Pioneer scene) shows every file to change.
- Make the change with your edit tools, then test it headless (the skill's "Testing without glitchfall"). Don't reply
  with code for adam to paste.
