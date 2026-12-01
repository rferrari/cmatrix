---
name: glitchfall-plugin
description: Create, edit, test and debug glitchfall plugins (the programs opened with ctrl+g then a key: props on p, sysmon on j, rainctl on k). Covers plugin.toml, the run script, bars mode, canvas mode with rain glyphs, keys, and how to test a plugin without opening glitchfall.
---

# glitchfall plugins

A plugin is a program in any language that glitchfall starts on demand. It prints lines to stdout; glitchfall draws them in the theme's colours. `PLUGINS.md` is the protocol reference and wins if this skill disagrees with it.

## Where things are

| Path | What |
|---|---|
| `plugins/<name>/` | Bundled plugins, next to the binary |
| `~/.config/glitchfall/plugins/<name>/` | User plugins. **A folder with the same name here wins over the bundled one**, so after editing `plugins/<name>/run`, check that no stale copy shadows it: `diff -r plugins/<name> ~/.config/glitchfall/plugins/<name>` |
| `plugins/_template/` | Minimal shell plugin to copy |
| `plugins/sysmon/run` | Bars mode example (Python) |
| `plugins/rainctl/run` | Canvas mode example (Python): scenes drawn in rain glyphs |
| `plugins/props/run` | Canvas UI example: a scrolling list, live config edits with `reload`, profiles |
| `~/.config/glitchfall/plugin-<name>.log` | The plugin's stderr |

Folders starting with `_` or `.` are skipped.

## Making a new plugin

```sh
cp -r plugins/_template plugins/myplugin      # bundled; or ~/.config/glitchfall/plugins/myplugin
$EDITOR plugins/myplugin/plugin.toml
$EDITOR plugins/myplugin/run
chmod +x plugins/myplugin/run
```

`plugin.toml`:

```toml
name = "myplugin"
description = "What it shows, in a few words"
key = "u"              # second key after ctrl+g, on the right hand
morph = "progressive"  # bars mode only: progressive grows bars a row per frame; instant
```

**Keys**: one character, on the right hand: `ctrl+g` is pressed with the left, so the second key goes on the right. Free: `y u i o h l n m , . [ ]` (`p` props, `j` sysmon, `k` rainctl). `?`, `/`, `q`, `R` (reload) and the digits are glitchfall's and refused (`1`-`5` system, `6`-`0` open plugins 1-5 of the name-sorted list). Check the other plugins' keys first: `grep -h '^key' plugins/*/plugin.toml ~/.config/glitchfall/plugins/*/plugin.toml`. A clash makes the plugin reachable only from the `ctrl+g`, `p` list.

New plugin folders and `plugin.toml` changes need a glitchfall restart. A changed `run` takes effect the next time the plugin is opened.

## Protocol

stdout, one command per line, a frame ends with `end` and nothing shows until then. Flush after `end`.

| Line | Meaning |
|---|---|
| `title <text>` | Heading |
| `bar <label> <value> <max> [unit]` | Bars mode. Up to 8. `label` has no spaces. `%` and `°C` units format specially |
| `text <text>` | Info line under the bars, up to 4 |
| `row <text>` | Canvas mode: one screen row, first `row` = top row |
| `msg <text>` | Message box for 4 seconds |
| `reload` | glitchfall re-reads and applies `glitchfall.toml` (after the plugin edited it) |
| `end` | Show the frame |

stdin (optional to read): `size <rows> <cols>` (at start and on resize), `theme <name>` (at start), `key <k>` (a key pressed while open: the character, or `space`/`tab`), `quit` (exit now; SIGTERM then SIGKILL follow after 200 ms). Env: `GLITCHFALL_ROWS`, `GLITCHFALL_COLS`, `GLITCHFALL_THEME`.

Keys the plugin never gets: Esc (closes it), `q`/Enter (quit glitchfall), the command key.

## Bars mode or canvas mode

- **Bars**: send `bar` lines. glitchfall replaces the rain with columns of rain glyphs and does the progressive animation itself. Simplest; see `plugins/sysmon/run`.
- **Canvas**: send a `row` line for every screen row. The rain keeps running and the rows are drawn on top:
  - space = transparent (rain shows through)
  - U+00A0 = opaque blank (solid walls, empty boxes)
  - `^r ^g ^y ^b ^m ^c ^w ^o` colours (`o` orange, yellow on 8-colour terminals), uppercase = bold, `^t` = theme colour, `^^` = literal `^`
  - Send the whole frame each time, at ~5 fps (glitchfall runs at 5-8).
  - A row is capped at 4096 bytes (`ROW_BYTES` in `src/glitchfall.c`). Half-width katakana is 3 bytes in UTF-8, so emit a colour code only when the colour changes, as `Canvas.lines()` in rainctl does.

## Drawing with rain glyphs (canvas)

Don't draw with box-drawing or ASCII lines. Draw with the theme's own characters so a scene looks like part of the rain. rainctl has the pieces to copy:

- `Glyphs.set_theme(name)`: `matrix`/`cycle` → half-width katakana U+FF66–U+FF9D, `hacker` → hex, `custom` → `classic` from `~/.config/glitchfall/glitchfall.toml`, others → ASCII 33–123. Call it with `GLITCHFALL_THEME` and again on a `theme` line.
- `Glyphs.at(x, y, tick, period)`: same hash as `put_glyph()` in `src/glitchfall.c`. A cell keeps its glyph for `period` frames, offset per cell, so the shape stays still while its letters cycle. Low period = busy/hot (period 1-2 for heads, active things), high = calm (6-10 for walls).
- `Canvas.glyph(y, x, tick, color, period, seed)`: puts one. For something that moves (a car, a drop), key the glyph to the object (`seed`, or `GLYPHS.at(obj_id * 31 + i, ...)`) so the letters ride with it instead of changing as it passes over cells.
- Rain look: a bright `W` head with a theme-coloured `t` trail.
- Progressive fill like sysmon: keep a `shown` value and move it one row per frame toward the target; draw the growing edge as `W` glyphs with period 1.
- Labels: `Canvas.text()` (spaces become opaque).

## Adding a scene to rainctl

`plugins/rainctl/run` has `SCENES = [CPU, GPU, Traffic, Memory, Gauges, All, Aqua, Pioneer]`; each scene is its own file in `plugins/rainctl/scenes/` (`aqua.py`, `pioneer.py`…), and the shared code is in `plugins/rainctl/rainlib/` (`common.py`: glyphs, `Canvas`, `Band`; `sampler.py`: the `Sampler` and hardware readers). A new scene is a new file there, an import and an entry in `SCENES` in `run`, and a line in `plugin.toml`. glitchfall opens one with `ctrl+g` and a letter, which sends `scene <name>`; digits never switch scenes; space freezes. A scene is a class with `name`, `__init__(rows, cols, data)`, `step()` (advance one frame), `draw(canvas)`, `status()` (top-left text). `data` is the shared `Sampler`, resampled once a second: CPU per core, network rates, `/proc/meminfo`, page alloc/free rates, `battery` (percent, state) or None, `temps`, `disks` (mount, used, total), `disk_read`/`disk_write` bytes/s, `procs` (cpu % of one core, name, pid; busiest first) and `top_process()`. Append the class to `SCENES` and add one line to the `[scenes]` table in `plugins/rainctl/plugin.toml` (`name = "key label [words...]"`): glitchfall takes the `ctrl+g` letter, the help line and the typed words from there, so nothing changes in the C code. Pick a free key (`glitchfall --scenes` lists the taken ones). Add the key to `README.md`, `docs/GUIDE.md` and `docs/glitchfall.1`; `make check` fails until all three have it.

## Testing without glitchfall

Pipe stdin, capture stdout, then strip colour codes to see the frame:

```sh
cd plugins/rainctl
(echo "scene pioneer"; sleep 3; echo quit) | GLITCHFALL_ROWS=10 GLITCHFALL_COLS=100 GLITCHFALL_THEME=matrix ./run > /tmp/out.txt
echo "frames: $(grep -c '^end' /tmp/out.txt)"
awk '/^title/{b=""} /^row /{sub(/^row /,""); b=b $0 "\n"} END{printf "%s", b}' /tmp/out.txt \
  | sed -E 's/\^\^/@C@/g; s/\^[a-zA-Z]//g; s/@C@/^/g; s/\xc2\xa0/./g'
```

(`.` marks opaque blanks.) Test at 10 rows: glitchfall is full screen and follows the terminal, so a small window gives plugins only about 10 rows, and a scene must still read at that height. Also try a wide terminal (e.g. 40×220) and the `hacker` theme. Then try it for real: `make start`, `ctrl+g` then the plugin's key.

## Checklist when you change a plugin

- [ ] `run` is executable and exits on `quit` and on EOF (`os.read` returning `b""`)
- [ ] Catches `BrokenPipeError`
- [ ] Reads stdin with `select` + `os.read(0, …)`, not `sys.stdin.readline()` (Python buffering hides lines from `select`)
- [ ] Works at 10 rows and at 200+ columns
- [ ] No stale copy in `~/.config/glitchfall/plugins/` shadows the bundled one
- [ ] Bundled plugin listed in `README.md` under Plugins
- [ ] Anything that edits the config: test with `HOME=<scratch dir>` so the real `~/.config/glitchfall` stays untouched
- [ ] Protocol changes (C side) also go in `docs/PLUGINS.md`, `plugins/_template/run` and `CLAUDE.md`
