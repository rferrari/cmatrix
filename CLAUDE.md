# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build & run

```sh
autoreconf -i && ./configure   # once (or: mkdir build && cd build && cmake ..)
make                           # also: make build
make start                     # build and run ./cmatrix from the tree
./cmatrix --setup              # interactive theme/config setup
```

Needs ncurses headers. There is no test suite; CI (`.travis.yml`) only checks that both the autotools and CMake builds compile with gcc and clang. Keep `Makefile.am` and `CMakeLists.txt` in sync when adding sources or targets.

## Architecture

Everything lives in `cmatrix.c` (single translation unit). Upstream is abishekvashok/cmatrix; the TOML config, themes and `--setup` are local additions on top of it (see `git log`).

- **Themes**: the static `themes[]` table (name, description, color, bold, classic, rainbow, lambda, update_delay). `NUM_THEMES` is derived from it, so adding a row is all a new theme needs.
- **Config**: `~/.config/cmatrix/cmatrix.toml`, read by a small built-in TOML parser (`toml_parse`), with fallback to the legacy `cmatrix.conf` key=value file. `config_load`, then `config_apply` sets the global flags. CLI options parsed afterwards override the config.
- **Startup flow in `main`**: load config → getopt → `--setup` runs `setup_interactive()` and exits → if no config file exists, setup runs automatically (first run) and exits → otherwise print a reminder and enter curses.
- **Two output modes**: `setup_interactive()` and the usage text use plain `printf`/`fgets` *before* `initscr()`. Everything after uses curses (`nonl()`, `cbreak()`/`raw()` on Windows, `noecho()`). Output written before curses relies on the tty already being sane. A previous run that died without `finish()`/`endwin()` leaves `-onlcr -echo -icanon`, which turns the setup output into a staircase.
- **Main loop**: polls keys with `timeout(0)`. Signals set `signal_status` and are handled in the loop: SIGWINCH calls `resize_screen()`, SIGINT/SIGQUIT call `finish()`.
- **Adaptive mode** (`adaptive`, on by default, `-A` turns it off): `load_sample()` reads `/proc/stat` and `/proc/meminfo` at most once a second (Linux only). `load_cpu_factor()` stretches the `napms()` frame delay, and `load_spawn_ok()` decides whether a column may start a new stream. Build with `-DADAPT_FAKE_AVAIL=0.05` to simulate low memory when testing.
- Setup output is expected to stay readable in small terminals (about 10 rows × 80 cols). Check line count and width when changing prompts.
