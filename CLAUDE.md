# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build & run

```sh
autoreconf -i && ./configure   # once (or: mkdir build && cd build && cmake ..)
make                           # also: make build
make start                     # build and run ./glitchfall from the tree
./glitchfall --setup           # interactive theme/config setup
```

Needs ncurses headers. There is no test suite; CI (`.travis.yml`) only checks that both the autotools and CMake builds compile with gcc and clang. Keep `Makefile.am` and `CMakeLists.txt` in sync when adding sources or targets.

## Architecture

glitchfall is a fork of abishekvashok/cmatrix (GPL-3.0). Keep the upstream copyright notices and `COPYING`. Everything lives in `glitchfall.c` (single translation unit); the TOML config, themes, `--setup` and adaptive mode are local additions (see `git log`).

- **Themes**: the static `themes[]` table (name, description, color, bold, classic, rainbow, lambda, update_delay). `NUM_THEMES` is derived from it, so adding a row is all a new theme needs.
- **Config**: `~/.config/glitchfall/glitchfall.toml`, read by a small built-in TOML parser (`toml_parse`), with fallback to the legacy `cmatrix.conf` key=value file. `config_migrate_from_cmatrix()` copies a pre-rename `~/.config/cmatrix/` config on first start. `config_load`, then `config_apply` sets the global flags. CLI options parsed afterwards override the config.
- **Startup flow in `main`**: load config → getopt → `--setup` runs `setup_interactive()` and exits → if no config file exists, setup runs automatically (first run) and exits → otherwise print a reminder and enter curses.
- **Two output modes**: `setup_interactive()` and the usage text use plain `printf`/`fgets` *before* `initscr()`. Everything after uses curses (`nonl()`, `cbreak()`/`raw()` on Windows, `noecho()`). Output written before curses relies on the tty already being sane. A previous run that died without `finish()`/`endwin()` leaves `-onlcr -echo -icanon`, which turns the setup output into a staircase.
- **Main loop**: polls keys with `timeout(0)`. Signals set `signal_status` and are handled in the loop: SIGWINCH calls `resize_screen()`, SIGINT/SIGQUIT call `finish()`.
- **Adaptive mode** (`adaptive`, on by default, `-A` turns it off): `load_sample()` reads `/proc/stat` and `/proc/meminfo` at most once a second (Linux only). `load_cpu_factor()` stretches the `napms()` frame delay, and `load_spawn_ok()` decides whether a column may start a new stream. Build with `-DADAPT_FAKE_AVAIL=0.05` to simulate low memory when testing.
- **Command key** (`command_key`, default ctrl+g): `command_run()` dispatches the second key and `command_draw()` draws the hint and help box over the rain each frame. `setup_command_key()` reads the key raw and rejects anything `cmdkey_in_use()` reports: the tty's own control characters plus glitchfall's single-key bindings. When you add a single-key binding to the main `switch (keypress)`, add it to `cmdkey_in_use()` too. Helpers are prefixed `cmdkey_` because ncurses already defines `key_name`.
- **Plugins** (`PLUGINS.md`): `plugin_scan()` finds `plugins/*/run` in `~/.config/glitchfall/plugins` and next to the binary. `plugin_start()` forks the plugin with pipes on its stdin and stdout. Each frame, `plugin_poll()` reads lines without blocking and `plugin_line()` parses them; nothing is shown until an `end` line completes the frame. While a plugin runs, the main loop `goto frame_done`s past the rain and `plugin_draw()` draws the bars with `put_glyph()`. `finish()` calls `plugin_stop()` so no plugin is left running. Plugin code is POSIX-only; there are stubs under `_WIN32`.
- **Inline band** (`max_rows`, default 10; `banner_*` functions): if the terminal is taller than `max_rows`, `banner_start()` reserves rows under the cursor, saves the band's top-left corner with DECSC, and opens ncurses with `newterm()` writing to `/dev/null`, sized through the `LINES`/`COLUMNS` environment variables. ncurses then applies tty modes to `/dev/null`, so `banner_start()` puts stdin in raw mode itself. Each frame, `banner_flush()` reads `stdscr` cells back with `mvwin_wch()` and writes only the changed ones as ANSI codes, positioned relative to DECRC. `finish()`/`c_die()` call `banner_end()`, which clears the band. Everything still draws through normal curses calls, so drawing code doesn't need to know which mode is active.
- Config strings: `toml_trim()` returns the trimmed pointer. Before it did, every quoted TOML value (theme, message) silently failed to load.
- Setup output is expected to stay readable in small terminals (about 10 rows × 80 cols). Check line count and width when changing prompts.
