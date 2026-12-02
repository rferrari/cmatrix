# glitchfall
**Your machine, drawn in digital rain.**

glitchfall is the Matrix rain for your terminal, turned into a live view of your computer. CPU cores become a night
skyline, network traffic becomes cars, memory fills a box, and a clownfish swims faster when your machine is idle.

**Why??** I love cmatrix, but it looked great and did nothing. So I hacked it to show my system. Now it's always open in
a terminal next to my work, to inspect system stats, or as an animation to relax.

![ALL: every live scene stacked, full screen](docs/img/demo-all.gif)

It never competes with your work. Adaptive mode is on from the start (Linux): as the CPU gets busy the rain slows down, up to
4× slower at full load, and when memory runs low fewer streams start.

## Scenes from your machine

Press `ctrl+g`, then one letter.

| Key | Scene | What you see |
|---|---|---|
| `k` | **CPU** | a skyline, one building per core; lit windows are the load |
| `u` | **GPU** | the same skyline for your GPU's engines, without waking a sleeping laptop GPU |
| `l` | **Traffic** | network traffic as cars, in and out |
| `m` | **Memory** | a box filling with used memory; pages rain in and float out |
| `n` | **Gauges** | CPU, memory, swap, disk, GPU and temperatures as glyph columns |
| `d` | **Disk** | each disk a reservoir behind a dam: the water is how full it is, reads and writes pour over the spillway |
| `h` | **All** | every live scene at once, made for full screen |
| `f` | **Aqua** | a fish and its anemone, in seven colours (`c`); it darts when the CPU is idle and drifts under load, and every process using over 10% of a core swims by as a fish that grows with its CPU use |
| `b` | **Fire** | a campfire: the flame is your battery, sparks fly as the CPU heats up (the heat alone without a battery) |
| `a` | **Agents** | one little monster per coding agent (Claude Code, Hermes, Codex…), colour = program, label = project: stomping while it works, asleep while it waits |
| `t` | **Pioneer** | a night trek through snowy peaks to a mountain lake, after pioneer-cli's intro |

| In a small window | | |
|---|---|---|
| ![The rain in a small window](docs/img/band-rain.png) | ![CPU skyline: one building per core, lit windows = load](docs/img/band-cpu.png) | ![A clownfish and its anemone, in a small window](docs/img/band-fish.png) |
| The rain | CPU skyline | Aqua |

| Full screen (`make full`) | | |
|---|---|---|
| ![The fish scene, full screen](docs/img/full-fish.png) | ![GAUGES: system bars as glyph columns, full screen](docs/img/full-gauges.png) | ![PIONEER: the alpine trek](docs/img/demo-pioneer.gif) |
| Aqua | Gauges | Pioneer |

## Why you'll keep it open

- **Light on your machine, and on your terminal.** Every rain frame makes the terminal redraw, so glitchfall draws 5–8
  frames per second instead of cmatrix's 25. In kitty, the `matrix` theme costs the terminal 2.1% CPU and 0.8% GPU,
  against 8.5% and 2.65% at cmatrix's speed: about a quarter of the CPU and a third of the GPU. glitchfall itself
  stays at 1–5% of one core and 3–6 MiB of RAM.
  [How we measured it](docs/GUIDE.md#resource-use).
- **Fits any window.** Full screen by default, and it follows the terminal as you resize it: keep it big, or in a small
  split next to your work. Prefer a band above your prompt? `-R 10`.
- **It reacts.** The `pulse` theme changes with the load: calm `ghost` when idle, green `matrix`, then `fire`, and
  sparse, slow `ice` when the machine is overloaded.
- **Ten themes.** `matrix` katakana, `hacker` hex, `neon`, `retro`, `ghost`, `fire`, `ice`, `pulse`, `cycle`, or
  your own.
- **Type to it.** Type `aqua`, `pioneer`, `wave` or `clear` and press Enter.
- **Plugins in any language.** A plugin is a small program that prints lines; glitchfall draws them in the rain. Start
  from `plugins/_template`.

## Try it

You need a C compiler, autotools and the ncurses headers (`ncurses-devel` or `libncurses-dev`).

```sh
git clone https://github.com/rferrari/cmatrix glitchfall && cd glitchfall
autoreconf -i && ./configure
make start        # full screen, follows the window
make band         # or a 10-row band above your prompt
```

The first run asks you to pick a theme. Then press `ctrl+g` and `?` for help.

## Learn more

- [Guide](docs/GUIDE.md): keys, scenes, themes, config, options and resource use
- [Plugin protocol](docs/PLUGINS.md)
- [Man page](docs/glitchfall.1)
- [Further developments](docs/IDEAS.md): ideas, not decided yet

## Credits

glitchfall started from [cmatrix](https://github.com/abishekvashok/cmatrix) by Chris Allegretta and Abishek V Ashok.
The rain is still theirs; the band, themes, scenes and plugins were built here. The Pioneer scene is ported from the intro scene
Highlander wrote for [pioneer-cli](https://github.com/coinmastersguild/pioneer-cli) (MIT). The fish was inspired by
[prompt](https://github.com/bio-informatician/prompt), bio-informatician's ASCII clownfish and anemone. Licence: GPL-3.0, see [COPYING](COPYING).
