# glitchfall guide

Digital rain for your terminal, full screen and following the window as you resize it. It's calm and cheap on CPU, it reacts to system load,
and it draws live scenes from your machine in the rain's own glyphs.

Screenshots and demos are in the [README](../README.md).

glitchfall started from [cmatrix](https://github.com/abishekvashok/cmatrix) by Chris Allegretta and Abishek V Ashok,
and it keeps cmatrix's GPL-3.0 licence. The rain is still theirs; the band, themes, command key, plugins and scenes
were built here.

## Start

You need a C compiler, autotools and the ncurses headers (`ncurses-devel` or `libncurses-dev`).

```sh
autoreconf -i && ./configure   # once
make start                     # build and run, full screen (the default)
make band                      # a 10-row band above your prompt instead
make full                      # build and run full screen
```

The first run opens `--setup` to pick a theme. Run `./glitchfall --setup` again at any time.

## Keys

Press the command key (`ctrl+g` by default), then one more key.

| Key | What it does |
|---|---|
| `?` | Help |
| `/` | Plugin list |
| `q` | Quit |
| `Esc` or `g` | Cancel, or close the open scene or plugin: back to the rain |
| `1` `2` | Previous, next theme |
| `3` `4` | Next density; adaptive mode on/off |
| `v` | Next speed |
| `5` or `R` | Reload the config |
| `6`–`0` | Open plugins 1–5 of the list |
| `k` `u` `l` `m` `n` | Scenes: CPU (its status line names the busiest process when it uses over 10% of a core), GPU, traffic, memory, gauges |
| `d` | Disk: each disk a reservoir; reads and writes pour over the dam |
| `h` | All the data scenes, stacked |
| `f` | Aqua, the fish; busy processes (over 10% of a core) swim by as fish that grow with their CPU use |
| `t` | The pioneer trek (the mountains) |
| `b` | Fire: a campfire, the flame is the battery and the sparks the CPU's heat |
| `a` | Agents: one little monster per coding agent (colour = program, label = project), stomping while it works |
| `p` `j` | Plugins: props (settings and profiles), system monitor |

Only these letters switch scenes; the digits never do. Switching washes the old scene out: a curtain of bright rain falls
for about half a second, the new scene above it. Pick another command key in `--setup` by pressing it. Setup refuses
keys your terminal or glitchfall already use and says what each one does.

**Typing.** Type a word and it lights up on a small keyboard on screen. Press Enter:
- `aqua` (or `fish`) opens the aquarium and `pioneer` the pioneer trek, from the rain or from another scene;
- `wave` and `enter` play a rain animation, and any other word plays a random one;
- `stop`, `start` and `rain` go back to plain rain, closing any open scene, and `clear` also clears the screen.

## Scenes

Scenes are drawn in the theme's glyphs (katakana for `matrix`, hex for `hacker`, Latin otherwise), and the glyphs keep
cycling like the rain. They come from the rainctl plugin and read live data.

- **CPU** (`k`): a 2.5D skyline, one building per core (grouped when they don't fit). Lit windows are the core's load,
  and the roof turns yellow, then red, as it gets busy. The night sky is opaque; `r` lets the rain back in.
- **GPU** (`u`): the same skyline with cyan windows, one building per GPU engine, named on the street. It reads the
  kernel's engine counters (Intel, AMD) and asks `nvidia-smi` only while an NVIDIA card is already awake, so it never
  wakes a sleeping laptop GPU.
- **TRAFFIC** (`l`): network traffic as cars, outbound to the right and inbound to the left.
- **MEMORY** (`m`): a box that fills with used memory and cache. New pages rain in and freed ones float out; space
  freezes the box.
- **GAUGES** (`n`): the system monitor's bars (CPU, memory, swap, disk, GPU, temperatures) as glyph columns.
- **ALL** (`h`): every data scene stacked. It's made for full screen.
- **AQUA** (`f`): inspired by [prompt](https://github.com/bio-informatician/prompt), bio-informatician's ASCII
  clownfish. A clownfish swims to its anemone and back over dark water. Heavy glyphs fill its body and light ones
  its see-through fins, so it has volume. It follows the CPU: the idler the machine, the faster it swims; under load it
  drifts. It turns by narrowing head-on, the tentacles sway and bubbles rise. Rain is on by default; `r` toggles it.
- **PIONEER** (`i`): pioneer-cli's alpine night, ported from the intro scene Highlander wrote for
  [pioneer-cli](https://github.com/coinmastersguild/pioneer-cli) (MIT). The camera walks a trail through a
  valley of snowy peaks, past pines and a hiker, to a lake overlook under the moon, stars and a gold Bitcoin glyph, then
  starts the next trek. Brighter parts get heavier glyphs. Like the fish, it walks faster when the CPU is idle. Rain
  falls in the sky by default; `r` toggles it.

Space freezes a scene.

## Themes

`matrix` (green katakana, the film look), `hacker` (bold green hex, fast), `neon`, `retro`, `ghost`, `fire`, `ice`,
`pulse`, `cycle` and `custom`. Preset themes use their own speed and density; saved values apply only to `custom`.

- **pulse** follows the system load. It changes only after a state has held for about 3 seconds:
  - idle (CPU under 10%): `ghost`;
  - light (10–40%): `matrix`;
  - busy (40–75%): `fire`;
  - freezing (CPU over 75%, or under 10% RAM free): `ice`, sparse and slow, so it stays out of the way.
- **cycle** brings the rain back in the next theme each time you close a plugin.

**Adaptive mode** (on by default, Linux): above 10% total CPU the rain slows down, up to 4× at 100%. Under 25% free
memory fewer new streams start. Turn it off with `-A`, the `A` key, or `adaptive = 0` in the config.

## Config

`~/.config/glitchfall/glitchfall.toml`, under `[general]`. The command line overrides it.

- `command_key`, for example `"ctrl+g"`.
- `theme`, plus speed, density and colour for `custom`.
- `agents`, the programs the agents scene counts, e.g. `"claude hermes codex"` (default: claude hermes codex opencode
  gemini aider pioneer).
- `alerts` (on by default) and its lines: `alert_mem = 95` (% of memory in use), `alert_disk = 90` (% of `/` or your home
  disk), `alert_temp = 90` (CPU, °C), `alert_battery = 15` (% left while on battery). Every 5 seconds glitchfall checks
  them; when one is crossed the rain turns red for a few seconds and a line says why ("disk home 91% full"), whatever is
  open. It says it once, and again only after the value has come back down. `glitchfall --alerts` shows the readings.

An old `~/.config/cmatrix/` config is copied over on the first start.

## Plugins

Plugins are separate programs in any language that draw into glitchfall in the theme's colours and glyphs. They live
in `~/.config/glitchfall/plugins/` or in `plugins/` next to the binary.

- **props** (`p`): settings over the rain, applied at once. `j` up and `k` down (like herdr) or the arrow keys pick a
  setting, `h`/`l` or left/right change it. `s` saves a profile, `[`/`]` swipe between profiles.
- **system monitor** (`j`): bars for CPU, memory, swap, disk, GPU and temperatures. The GPU bar reads the kernel's
  per-process GPU statistics, so it needs neither root nor `nvidia-smi`.
- **rainctl** (`k`): the scenes above.

To write one, start from `plugins/_template`. The protocol is in [docs/PLUGINS.md](PLUGINS.md).

## Options

```
glitchfall -[aAbBcfhlsmVxk] [-u delay] [-C color] [-t tty] [-M message] [--setup]
 -a  asynchronous scroll             -A  adaptive mode off
 -b  bold characters on              -B  all characters bold
 -c  Japanese characters             -n  no bold (default)
 -r  rainbow                         -m  lambda mode
 -k  characters change while falling -o  old-style scrolling
 -s  screensaver: exit on a key      -L  lock mode
 -l  Linux console font              -x  X window mode (mtx.pcf)
 -f  force the linux $TERM type      -t tty  use this tty
 -u delay  0–30, x10 ms per frame (default 14)
 -C color  rain colour (default green)
 -M message  a message in the middle of the screen
 -P, --plugin name  start with a plugin open
 --scenes, --themes  list the scenes or the preset themes and exit
 --alerts  show what the alerts read now and exit
 --setup  interactive setup     -h  help     -V  version
```

The full reference is the man page, [docs/glitchfall.1](glitchfall.1).

## Resource use

glitchfall is meant as a light system monitor. The preset themes run at 5–8 frames per second, not cmatrix's 25, because
your terminal redraws on every frame. glitchfall itself never uses the GPU; kitty does, to draw the text.

kitty's GPU and CPU while showing glitchfall, 110×32 window, Intel Arrow Lake graphics, from the kernel's per-process
GPU statistics:

| What's on screen | Frame time | kitty GPU | kitty CPU |
|---|---|---|---|
| Idle shell | – | 0.00% | 0.0% |
| cmatrix speed (`-u 4`) | 40 ms | 2.65% | 8.5% |
| `matrix` theme | 140 ms | 0.80% | 2.1% |
| `hacker` theme | 120 ms | 0.91% | 2.1% |
| `pulse` theme, idle machine | 200 ms | 0.49–0.59% | 0.7–0.9% |
| system monitor plugin | ~1 redraw/s | 0.08% | 0.0% |

glitchfall's own process uses 1–5% of one CPU core and 3–6 MiB of RAM, depending on the window size. For less, pick a
slower theme (`ghost`, `retro`, `pulse`) or `-u 20`.

## Layout

| Path | What |
|---|---|
| `src/` | The program (`glitchfall.c`) |
| `plugins/` | props, system monitor, rainctl and the template |
| `docs/` | This guide, the man page, the plugin protocol, ideas (`IDEAS.md`); images for the README in `docs/img/` |

## Licence

GPL-3.0, see [COPYING](../COPYING). glitchfall started from cmatrix, © Chris Allegretta and Abishek V Ashok; their notices
are kept in the source.
