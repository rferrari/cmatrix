# glitchfall
**Your machine, drawn in digital rain.**

## Why

I've always been a cmatrix fan, but I felt it was missing something: it looked great and did nothing. So I
hacked it to show my system instead. Now it's always open in a small 10-row band at the top of my terminal, and I check
my machine in Matrix style: CPU cores as a skyline, network as traffic, memory filling a box. When I want to relax,
it's a clownfish or a night trek through the mountains.

— vaipraonde

![ALL: every live scene stacked, full screen](docs/img/demo-all.gif)

glitchfall is the Matrix rain for your terminal, turned into a live view of your computer. CPU cores become a night
skyline, network traffic becomes cars, memory fills a box, and a clownfish swims faster when your machine is idle.

It never competes with your work. Adaptive mode is on from the start (Linux): as the CPU gets busy the rain slows down, up to
4× slower at full load, and when memory runs low fewer streams start. It sits in a 10-row band above your prompt, out
of the way.



## Scenes from your machine

Press `ctrl+g`, then one letter.

| Key | Scene | What you see |
|---|---|---|
| `k` | **CPU** | a skyline, one building per core; lit windows are the load |
| `u` | **GPU** | the same skyline for your GPU's engines, without waking a sleeping laptop GPU |
| `l` | **Traffic** | network traffic as cars, in and out |
| `m` | **Memory** | a box filling with used memory; pages rain in and float out |
| `n` | **Gauges** | CPU, memory, swap, disk, GPU and temperatures as glyph columns |
| `h` | **All** | every live scene at once, made for full screen |
| `f` | **Fish** | a clownfish and its anemone; it darts when the CPU is idle and drifts under load |
| `i` | **Pioneer** | a night trek through snowy peaks to a mountain lake, after pioneer-cli's intro |

| In the 10-row band | | |
|---|---|---|
| ![The rain in its 10-row band](docs/img/band-rain.png) | ![CPU skyline: one building per core, lit windows = load](docs/img/band-cpu.png) | ![A clownfish and its anemone, in the band](docs/img/band-fish.png) |
| The rain | CPU skyline | The fish |

| Full screen (`make full`) | | |
|---|---|---|
| ![The fish scene, full screen](docs/img/full-fish.png) | ![GAUGES: system bars as glyph columns, full screen](docs/img/full-gauges.png) | ![PIONEER: the alpine trek](docs/img/demo-pioneer.gif) |
| The fish | Gauges | Pioneer |

## Why you'll keep it open

- **Light on your machine, and on your terminal.** Every rain frame makes the terminal redraw, so glitchfall draws 5–8
  frames per second instead of cmatrix's 25. In kitty, the `matrix` theme costs the terminal 2.1% CPU and 0.8% GPU,
  against 8.5% and 2.65% at cmatrix's speed: about a quarter of the CPU and a third of the GPU. glitchfall itself
  stays at 1–5% of one core and 3–6 MiB of RAM.
  [How we measured it](docs/GUIDE.md#resource-use).
- **Out of the way.** It takes a 10-row band at the top of the terminal, not the whole screen, and your prompt stays below it.
  `make full` for full screen.
- **It reacts.** The `pulse` theme changes with the load: calm `ghost` when idle, green `matrix`, then `fire`, and
  sparse, slow `ice` when the machine is overloaded.
- **Ten themes.** `matrix` katakana, `hacker` hex, `neon`, `retro`, `ghost`, `fire`, `ice`, `pulse`, `cycle`, or
  your own.
- **Type to it.** Type `fish`, `pioneer`, `wave` or `clear` and press Enter.
- **Plugins in any language.** A plugin is a small program that prints lines; glitchfall draws them in the rain. Start
  from `plugins/_template`.

## Try it

You need a C compiler, autotools and the ncurses headers (`ncurses-devel` or `libncurses-dev`).

```sh
git clone https://github.com/rferrari/cmatrix glitchfall && cd glitchfall
autoreconf -i && ./configure
make start        # the 10-row band
make full         # full screen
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
