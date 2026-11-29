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

Plugins are programs under `plugins/<name>/` (bundled) or `~/.config/glitchfall/plugins/<name>/` (user; **wins over a bundled one with the same name**). glitchfall opens one with `ctrl+g`, then the plugin's key: `p` props, `j` sysmon, `k` rainctl. Plugin keys go on the right hand (`y u i o h l n m , . [ ]` are free); `?`, `/`, `q`, `R` and digits belong to glitchfall.

Full how-to: `.agents/skills/glitchfall-plugin/SKILL.md`. Protocol reference: `docs/PLUGINS.md`. Short version:

1. `cp -r plugins/_template plugins/<name>`, then set `name`, `description`, `key` in `plugin.toml`. Pick a free right-hand key.
2. `run` (executable, any language) prints a frame and then `end`:
   - **bars mode**: `bar <label> <value> <max> [unit]` lines (see `plugins/sysmon/run`)
   - **canvas mode**: one `row <text>` per screen row, drawn over the rain (see `plugins/rainctl/run`). Space = transparent, U+00A0 = opaque, `^r^g^y^b^m^c^w^o^t` colours (uppercase bold).
3. Draw canvas scenes with the theme's rain glyphs (`Glyphs`/`Canvas.glyph` in rainctl), not ASCII or box lines.
4. Test by piping `key`/`quit` into `run` with `GLITCHFALL_ROWS=10` (see the skill), then `make start`.
5. New plugins and `plugin.toml` changes need a glitchfall restart.

rainctl scenes are classes in `SCENES` (city, highway, memory, gauges); the skill explains how to add one.
