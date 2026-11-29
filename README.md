# glitchfall (Dev)

**glitchfall** is a fork of [abishekvashok/cmatrix](https://github.com/abishekvashok/cmatrix) (GPL-3.0). The original README follows below, unchanged.

## What we built

- **Themes**: `matrix` (green katakana, the film look), `hacker` (bold green hex, fast), `neon`, `retro`, `ghost`, `fire`, `ice`, `pulse`, `cycle`, `custom`. Preset themes always use their own speed and density; saved values only apply to `custom`.
  - **pulse** follows system load. It changes only after the new state has held for about 3 seconds:
    - Idle (CPU under 10%): ghost. White, sparse, 200 ms per frame.
    - Light (10–40%): matrix, 140 ms.
    - Busy (40–75%): fire. Red, dense, 120 ms.
    - Freezing (CPU over 75%, or under 10% RAM free): ice. Blue, very sparse, 250 ms, so it stays out of the way.
  - **cycle**: each time you close a plugin, the rain comes back in the next theme. A config that still says `japan` loads as `matrix`.
- **`glitchfall --setup`**: interactive theme picker plus custom settings. It runs automatically on first launch and is laid out for small terminals (10 rows × 80 columns). Before prompting, it resets a terminal left broken by a crashed run.
- **Config file**: `~/.config/glitchfall/glitchfall.toml`, under `[general]`. On first start, an existing `~/.config/cmatrix/` config (TOML or old `cmatrix.conf`) is copied over. Command-line flags override the file.
- **Enter** no longer quits; use `q` or Ctrl+C.
- **Inline band**: in a terminal taller than `max_rows` (default 10), glitchfall draws in a band of that many rows under your prompt, like `fzf --height`. Your scrollback stays visible above it, and quitting clears the band. Set `max_rows` in the config file (0 = always full screen), or use `-R`/`--rows` for one run. Setup doesn't ask about it.
- **Command key** (default `ctrl+g`): press it, then a second key. Left hand for the command key, right hand for what follows: `?` shows the command list, `/` lists plugins, `q` quits, Esc cancels. `1` next theme, `2` speed, `3` density, `4` adaptive on/off, `5` or `R` (shift+r) reloads the config. `6`-`0` open plugins 1-5 of the list, and each plugin has its own right-hand letter.
  - `k` → rainctl **CPU** scene
  - `u` → rainctl **GPU** scene
  - `l` → rainctl **TRAFFIC** scene
  - `m` → rainctl **MEMORY** scene
  - `n` → rainctl **GAUGES** scene
  - `h` → rainctl **ALL** scenes stacked
  - `f` → rainctl **FISH** scene (typing `fish` and Enter opens it too)

  Scenes switch only with these letters: digits keep their glitchfall jobs and never switch scenes.
  Pick your own key in `--setup` by pressing it. Setup refuses keys that are already taken (terminal keys like `ctrl+c`, `ctrl+z` or `ctrl+s`, or glitchfall's own keys) and says what each one does. If nothing arrives, something outside glitchfall, like herdr, tmux or kitty, is catching the key. Saved as `command_key = "ctrl+g"`.
- **Keypad overlay**: type printable keys (letters, numbers, symbols) to see them highlighted in QWERTY positions on screen for 10 seconds. Press **Enter** to trigger a rain animation from the typed keyword:
  - `fish`: opens rainctl's **FISH** scene
  - `wave`: a sine wave in the rain
  - `enter`: a burst down
  - `stop`, `start`, `rain`: back to plain rain; `clear` also clears the screen
  - `animation` or any other word: a random effect
  Press `ctrl+g` then any key to clear the keypad early.
- **Plugins**: separate programs in any language that draw into glitchfall, in the theme's colours and characters. See [docs/PLUGINS.md](docs/PLUGINS.md).
  - **props** (`ctrl+g`, `p`): settings over the rain. `j`/`k` pick a setting, `h`/`l` change it, and it applies at once. Changing a look setting (speed, colour, characters…) on a preset theme switches to `custom`, starting from that preset. `s` saves the settings as a profile in `~/.config/glitchfall/profiles/`, `[`/`]` swipe between profiles. The first change or swipe saves what you had as `autosave`.
  - **sysmon** (`ctrl+g`, `j`): bars for CPU, memory, swap, disk, GPU, CPU temperature and SSD temperature. The GPU bar reads the kernel's per-process GPU statistics, so it needs neither root nor `nvidia-smi`. Bars grow row by row like falling rain, or appear at once with `morph = "instant"`.
  - **rainctl** (`ctrl+g`, `k`): scenes drawn over the rain in the theme's own glyphs, which keep cycling like the rain, from live data. **CPU** (`k`): a 2.5D skyline of solid buildings, one per CPU core (grouped when they don't fit): lit windows on the front = its load, a receding side face, and a rooftop that turns yellow then red as the core gets busy. The sky is opaque, a night sky with a few stars; `r` lets the rain back in. **GPU** (`u`): the same skyline with cyan windows, one building per GPU engine, named on the street: the kernel's per-process engine counters (Intel, AMD) plus NVIDIA through `nvidia-smi`, asked only while that GPU is awake, so the scene never wakes a sleeping laptop GPU. **TRAFFIC** (`l`): network traffic, outbound cars drive right, inbound left, road edges flow with the traffic. **MEMORY** (`m`): a box that fills with used memory and cache; page allocations rain in from above, freed pages float out; space freezes the box while the rain continues. **GAUGES** (`n`): sysmon's bars (CPU, memory, swap, disk, GPU, temperatures) as glyph columns that grow row by row over the rain. **ALL** (`h`): every data scene stacked. **FISH** (`f`): a clownfish swims to its anemone and back over dark water, drawn in the theme's glyphs: heavy glyphs fill its body and light ones its see-through fins, so it has volume; it turns by narrowing head-on; the tentacles sway and bubbles rise. The rain stays off here (`r` brings it back). Space freezes the scene (except MEMORY where space freezes only the box).
  - `ctrl+g`, `/` lists installed plugins. `plugins/_template` is a starting point for your own.
- **Adaptive mode** (on by default, Linux only):
  - Once a second it reads system CPU usage from `/proc/stat` and available memory from `/proc/meminfo`.
  - **CPU**: full speed while all CPUs together are at most 10% busy. Above that the frame delay grows steadily, up to 4× slower at 100%.
  - **Memory**: all characters while at least 25% of RAM is available. Below that, fewer new streams start, down to 30% of the usual number at 5% available or less. Streams already falling finish normally, so the screen thins out gradually.
  - To turn it off: `-A`, the `A` key while running, or `adaptive = 0` in the config.

## Resource usage

glitchfall is meant as a light system monitor: calm by default, and cheap on CPU and GPU.

**GPU:** glitchfall itself never uses the GPU. It is an ncurses program that writes text. Your terminal draws that text, and kitty draws on the GPU, redrawing the window only when its content changes. So kitty's GPU use follows how many frames per second glitchfall sends, about 0.11% of the Intel GPU per frame/s in a 110×32 window. The preset themes therefore run at 5–8 frames per second instead of upstream cmatrix's 25.

kitty GPU and CPU use while showing glitchfall, 110×32 window, Intel Arrow Lake graphics, measured from the kernel's per-process GPU statistics (`/proc/<pid>/fdinfo`):

| What's on screen | Frame time | kitty GPU | kitty CPU |
|---|---|---|---|
| Idle shell (baseline) | – | 0.00% | 0.0% |
| Upstream cmatrix speed (`-u 4`) | 40 ms | 2.65% | 8.5% |
| `-u 10` | 100 ms | 1.11% | 1.7% |
| `matrix` theme | 140 ms | 0.80% | 2.1% |
| `hacker` theme | 120 ms | 0.91% | 2.1% |
| `pulse` theme, idle machine | 200 ms | 0.49–0.59% | 0.7–0.9% |
| sysmon plugin | redraws ~1×/s | 0.08% | 0.0% |

A larger window costs proportionally more per frame. If you need less, use a slower theme (`ghost`, `retro`, `pulse`) or `-u 20`.

glitchfall's own process uses 1–5% of one CPU core and 3–6 MiB of RAM, depending on window size. Its memory is fixed by the window size. Drawing fewer characters cuts CPU and GPU work, but it barely changes glitchfall's RAM.

Adaptive mode, 50×200 window, upstream speed:

| Condition | Output to terminal |
|---|---|
| Idle machine | 117 KiB/s |
| All CPUs busy | 35 KiB/s (115 KiB/s with `-A`) |
| 5% RAM available (simulated) | about 40% of the normal number of characters |

## Build

```sh
autoreconf -i && ./configure
make
make start        # run ./glitchfall from the source tree
./glitchfall --setup
```

---

# Original README

<h1 align="center">CMatrix</h1>

<h3 align="center"> Matrix like effect in your terminal </h3>

</p>
<p align="center">
  <a href="https://travis-ci.org/abishekvashok/cmatrix">
    <img src="https://travis-ci.org/abishekvashok/cmatrix.svg?branch=master">
  </a>
  <a href="./COPYING">
    <img src="https://img.shields.io/github/license/abishekvashok/cmatrix?color=blue">
  </a>
  <img src="https://img.shields.io/badge/contributions-welcome-orange">
  <a href="https://github.com/abishekvashok/cmatrix/stargazers">
    <img src="https://img.shields.io/github/stars/abishekvashok/cmatrix">
  </a>
  <a href="https://github.com/abishekvashok/cmatrix/network">
    <img src="https://img.shields.io/github/forks/abishekvashok/cmatrix">
  </a>
</p>


![-----------------------------------------------------](https://raw.githubusercontent.com/andreasbm/readme/master/assets/lines/rainbow.png)

## Contents
- [Overview](#overview)
- [Build Dependencies](#build-dependencies)
- [Building and Installation](#building-and-installing-cmatrix)
    - [Using configure (recommended)](#using-configure-(recommended-for-most-linux%2Fmingw-users))
    - [Using CMake](#using-cmake)
- [Usage](#usage)
- [Captures](#captures)
    - [Screenshots](#screenshots)
    - [Screencasts](#screencasts)
- [Maintainer](#maintainers)
    - [Contributors](#our-contributors)
- [Contribution Guide](#contribution-guide)
- [License](#license)

![-----------------------------------------------------](https://raw.githubusercontent.com/andreasbm/readme/master/assets/lines/rainbow.png)

## :cloud: Overview

CMatrix is based on the screensaver from The Matrix website. It shows text
flying in and out in a terminal like as seen in "The Matrix" movie. It can
scroll lines all at the same rate or asynchronously and at a user-defined
speed.

CMAtrix is inspired from 'The Matrix' movie. If you haven’t seen this movie and you are a fan of computers or sci-fi in general, go see this movie!!!

> :grey_exclamation:`Disclaimer` : We are in no way affiliated in any way with the movie "The Matrix", "Warner Bros" nor
any of its affiliates in any way, just fans.

![-----------------------------------------------------](https://raw.githubusercontent.com/andreasbm/readme/master/assets/lines/rainbow.png)

## :open_file_folder: Build Dependencies
You'll probably need a decent ncurses library to get this to work. On Windows, using mingw-w64-ncurses is recommended (PDCurses will also work, but it does not support colors or bold text).
<br>
##### :small_blue_diamond: For Linux<br>
Run this command to check the version of ncurses.
```
ldconfig -p | grep ncurses
```
If you get no output then you need to install ncurses. Click below to install ncurses in Linux.
- [ncurses](https://www.cyberciti.biz/faq/linux-install-ncurses-library-headers-on-debian-ubuntu-centos-fedora/)

![-----------------------------------------------------](https://raw.githubusercontent.com/andreasbm/readme/master/assets/lines/rainbow.png)

## :floppy_disk: Building and installing cmatrix
To install cmatrix, Clone this repo in your local system and use either of the following methods from within the cmatrix directory.

#### :small_blue_diamond: Using `configure` (recommended for most linux/mingw users)
```sh
autoreconf -i  # skip if using released tarball
./configure
make
make install
```

#### :small_blue_diamond: Using CMake
Here we also show an out-of-source build in the sub directory "build".
(Doesn't work on Windows, for now).
```sh
mkdir -p build
cd build
# to install to "/usr/local"
cmake ..
# OR 
# to install to "/usr"
#cmake -DCMAKE_INSTALL_PREFIX=/usr ..
make
make install
```

![-----------------------------------------------------](https://raw.githubusercontent.com/andreasbm/readme/master/assets/lines/rainbow.png)

## :bookmark_tabs: Usage

After you have installed **cmatrix** just type the command `cmatrix` to run it :)
```sh
cmatrix
```
Run with different arguments to get different effects.
```sh
cmatrix [-abBflohnsmVx] [-u update] [-C color]
```
Example:
```sh
cmatrix -ba -u 2 -C red
```

For more options and **help** run `cmatrix -h` <br>OR<br> Read Manual Page by running command `man cmatrix`

_To get the program to look most like the movie, use `cmatrix -lba`_
_To get the program to look most like the Win/Mac screensaver, use `cmatrix -ol`_

> :round_pushpin: _Note: cmatrix is probably not particularly portable or efficient, but it won't hog
**too** much CPU time._

![-----------------------------------------------------](https://raw.githubusercontent.com/andreasbm/readme/master/assets/lines/rainbow.png)

## :camera: Captures

#### :small_blue_diamond: Screenshots

<!-- ![Special Font & bold](data/img/capture_bold_font.png?raw=true "cmatrix -bx") -->
<p align="center">
<img src="./data/img/capture_bold_font.png" alt="cmatrix screenshot">
</p>

#### :small_blue_diamond: Screencasts

<!-- ![Movie-Like Cast](data/img/capture_orig.gif?raw=true "cmatrix -xba") -->
<p align="center">
<img src="./data/img/capture_orig.gif" alt="cmatrix screencast">
</p>

![-----------------------------------------------------](https://raw.githubusercontent.com/andreasbm/readme/master/assets/lines/rainbow.png)

## :zap: Maintainers
- ➤ **Abishek V Ashok** [Core] - <abishekvashok@gmail.com><br> 
<p align="center">
  <a href="https://twitter.com/abishekvashok">
    <img src="https://img.shields.io/badge/Twitter-1DA1F2?style=for-the-badge&logo=twitter&logoColor=white">
  </a>
  <a href="https://github.com/abishekvashok">
    <img src="https://img.shields.io/badge/GitHub-100000?style=for-the-badge&logo=github&logoColor=white">
  </a>
</p>


## :busts_in_silhouette: Our Contributors
#### :small_orange_diamond: Thanks to
- ➤ **Chris Allegretta** <chrisa@asty.org> for writing cmatrix up in a fortnight and giving us
  the responsibility to further improve it.
- ➤ **Krisjon Hanson** and **Bjoern Ganslandt** for helping with bold support and
  Bjoern again for the cursor removal code, helping with the `-u` and `-l`
  modes/flags, and Makefile improvements.
- ➤ **Adam Gurno** for multi-color support.
- ➤ **Garrick West** for debian consolefont dir support.
- ➤ **Nemo** for design thoughts and continuous help and support.
- ➤ **John Donahue** for helping with transparent term support
- ➤ **Ben Esacove** for Redhat 6 compatibility w/matrix.psf.gz
- ➤ **jwz** for the xmatrix module to xscreensaver at http://www.jwz.org/xscreensaver.
- Chris Allegretta's girlfriend **Amy** for not killing him when he stayed up till 3 AM
  writing code.
- ➤ **Sumit Kumar Soni** for beautifying the README.
- The makers of the Matrix for one kickass movie!
- ➤ Everyone who has sent (and who will send) us and Chris mails regarding
  bugs, comments, patches or just a simple hello.
- ➤ Everyone who has contributed to the project by opening issues and PRs on the github repository.

![-----------------------------------------------------](https://raw.githubusercontent.com/andreasbm/readme/master/assets/lines/rainbow.png)

## :book: Contribution Guide
If you have any suggestions/flames/patches to send, please feel free to:
- Open issues and if possible label them, so that it is easy to categorise features, bugs etc.
- If you solved some problems or made some valuable changes, Please open a Pull Request on Github.
- See [contributing.md](./CONTRIBUTING.md) for more details.

![-----------------------------------------------------](https://raw.githubusercontent.com/andreasbm/readme/master/assets/lines/rainbow.png)

## :page_facing_up: License
This software is provided under the GNU GPL v3. [View License](./COPYING)

