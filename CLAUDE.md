# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build & run

```sh
autoreconf -i && ./configure   # once (or: mkdir build && cd build && cmake ..)
make                           # also: make build
make start                     # build and run ./glitchfall from the tree
make check                     # smoke test (tests/smoke.py), no screen needed
./glitchfall --setup           # interactive theme/config setup
```

Needs ncurses headers. `make check` runs `tests/smoke.py`: plugins compile, `--help` works, every rainctl scene opens and draws, all with a temporary HOME. Run it before every commit. CI (`.travis.yml`) only checks that both the autotools and CMake builds compile with gcc and clang. Keep `Makefile.am` and `CMakeLists.txt` in sync when adding sources or targets.

## Architecture

glitchfall is a fork of abishekvashok/cmatrix (GPL-3.0). Keep the upstream copyright notices and `COPYING`. Code lives in `src/` (everything in `src/glitchfall.c`, a single translation unit), docs in `docs/` (`glitchfall.1`, `PLUGINS.md`), plugins in `plugins/` next to the binary; the TOML config, themes, `--setup` and adaptive mode are local additions (see `git log`).

- **Themes**: the static `themes[]` table (name, description, color, bold, classic, rainbow, lambda, update_delay). `NUM_THEMES` is derived from it, so adding a row is all a new theme needs. Preset themes always use their own speed and density; saved values apply only to `custom`. `pulse` (`pulse_update()`) switches between presets based on load, and `cycle` moves to the next preset each time a plugin closes.
- **User-facing docs**: CLI options are listed in the usage text, in `docs/glitchfall.1` (the man page, installed through `man_MANS`) and in `docs/GUIDE.md` (the full guide). Update all three together. `README.md` is the short pitch with the demo GIFs; keep its key table in sync with new scenes.
- **Config**: `~/.config/glitchfall/glitchfall.toml`, read by a small built-in TOML parser (`toml_parse`), with fallback to the legacy `cmatrix.conf` key=value file. `config_migrate_from_cmatrix()` copies a pre-rename `~/.config/cmatrix/` config on first start. `config_load`, then `config_apply` sets the global flags. CLI options parsed afterwards override the config.
- **Startup flow in `main`**: load config → getopt → `--setup` runs `setup_interactive()` and exits → if no config file exists, setup runs automatically (first run) and exits → otherwise print a reminder and enter curses.
- **Two output modes**: `setup_interactive()` and the usage text use plain `printf`/`fgets` *before* `initscr()`. Everything after uses curses (`nonl()`, `cbreak()`/`raw()` on Windows, `noecho()`). Output written before curses relies on the tty already being sane. A previous run that died without `finish()`/`endwin()` leaves `-onlcr -echo -icanon`, which turns the setup output into a staircase.
- **Main loop**: polls keys with `timeout(0)`. Signals set `signal_status` and are handled in the loop: SIGWINCH calls `resize_screen()`, SIGINT/SIGQUIT call `finish()`.
- **Adaptive mode** (`adaptive`, on by default, `-A` turns it off): `load_sample()` reads `/proc/stat` and `/proc/meminfo` at most once a second (Linux only). `load_cpu_factor()` stretches the `napms()` frame delay, and `load_spawn_ok()` decides whether a column may start a new stream. Build with `-DADAPT_FAKE_AVAIL=0.05` to simulate low memory when testing.
- **Command key** (`command_key`, default ctrl+g): `command_run()` dispatches the second key: left hand for glitchfall (`1`/`2` previous/next theme, `3` density, `4` adaptive, `5`/`R` `config_reload()`, `v` speed, `g` or Esc back to the rain), right hand for plugins (`6`-`0` are slots for plugins 1-5 in name order, letters are plugin keys), plus `?` help, `/` list, `q` quit. `command_draw()` draws the hint and help box over the rain each frame. `setup_command_key()` reads the key raw and rejects anything `cmdkey_in_use()` reports: the tty's own control characters plus glitchfall's single-key bindings. When you add a single-key binding to the main `switch (keypress)`, add it to `cmdkey_in_use()` too. Helpers are prefixed `cmdkey_` because ncurses already defines `key_name`.
- **Plugins** (`docs/PLUGINS.md`): `plugin_scan()` finds `plugins/*/run` in `~/.config/glitchfall/plugins` and next to the binary. `plugin_start()` forks the plugin with pipes on its stdin and stdout. Each frame, `plugin_poll()` reads lines without blocking and `plugin_line()` parses them; nothing is shown until an `end` line completes the frame. Bars mode: while a plugin runs, the main loop `goto frame_done`s past the rain and `plugin_draw()` draws the bars with `put_glyph()`. Canvas mode (the frame has `row` lines, stored in `pl_canvas`): the rain runs as normal and `plugin_overlay()` draws the rows on top. The rain only repaints even columns, so the overlay tracks the cells it covered and blanks odd ones itself. While a plugin is open, the main loop forwards keys to it with `plugin_send_key()` instead of the rain's `switch (keypress)`; only Esc, `q`/Enter and the command key stay with glitchfall. `finish()` calls `plugin_stop()` so no plugin is left running. Plugin code is POSIX-only; there are stubs under `_WIN32`. `plugin_scan()` sorts plugins by name (the list numbers and slots follow it) and rejects plugin keys listed in its `strchr("?/qRgvhulmnft0123456789", k)` check. A plugin's `reload` line calls `config_reload()`; `plugins/props` uses it after rewriting the config, and its `PRESETS` table copies `themes[]`, so keep the two in sync. When you add a case to `command_run()`, add its letter to that string, `command_help()`, and the reserved-key sentence in `docs/PLUGINS.md`. Any change to the line protocol also goes in `docs/PLUGINS.md` and `plugins/_template/run`.
- Config strings: `toml_trim()` returns the trimmed pointer. Before it did, every quoted TOML value (theme, message) silently failed to load.
- Setup output is expected to stay readable in small terminals (about 10 rows × 80 cols). Check line count and width when changing prompts.
