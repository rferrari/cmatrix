# glitchfall plugins

A plugin is a small program, written in any language, that glitchfall starts on demand. The plugin prints lines of text to its standard output. glitchfall draws what they describe in the current theme's colours and characters, in place of the rain.

## Opening a plugin

- **Command key (default `ctrl+g`), then the plugin's key**: for example `ctrl+g`, `s` opens sysmon. The same combination closes it again.
- **`ctrl+g`, `p`**: list installed plugins. Pick one by number or by its key.
- **`ctrl+g`, `?`**: help, including every plugin and its key.
- **Esc**: close the plugin and go back to the rain.

## Where plugins live

glitchfall looks in two places, in this order:

1. `~/.config/glitchfall/plugins/<name>/`
2. `plugins/<name>/` next to the `glitchfall` binary (the bundled ones in this repo)

If both have a plugin with the same name, your copy in `~/.config` wins. Folders whose names start with `_` or `.` are skipped.

Each plugin folder contains:

| File | Purpose |
|---|---|
| `run` | The program. Must be executable (`chmod +x run`). It's started with the plugin folder as its working directory. |
| `plugin.toml` | `name`, `description`, `key` (one character), `morph` (`progressive` or `instant`) |

A plugin's key can't be `?`, `h`, `p` or `q`, and two plugins can't share a key. If that happens, the help box says why and the plugin is only reachable from the `ctrl+g`, `p` list.

## Making one

```sh
cp -r plugins/_template ~/.config/glitchfall/plugins/myplugin
$EDITOR ~/.config/glitchfall/plugins/myplugin/plugin.toml   # name, key
$EDITOR ~/.config/glitchfall/plugins/myplugin/run
```

Restart glitchfall to pick up new plugins. `plugins/sysmon/run` is a fuller example in Python.

## Protocol

### Plugin to glitchfall (stdout)

Send one command per line. A frame is every line up to `end`. glitchfall shows a frame only once its `end` arrives, so a half-written frame never appears. Flush stdout after `end`.

| Line | Meaning |
|---|---|
| `title <text>` | Heading at the top of the screen |
| `bar <label> <value> <max> [unit]` | One bar. `label` has no spaces. A `value` below 0, or a `max` of 0, shows the bar as empty with `unit` (or `n/a`) as its value. `unit` `%` shows `37%`, `°C` shows `42°C`, anything else shows `value/max unit`, shortened to fit the column. |
| `text <text>` | An info line under the bars. Up to 4 are shown, and they're dropped on small terminals. |
| `msg <text>` | A message box in the centre for 4 seconds |
| `end` | Show this frame |

Up to 8 bars are shown.

### glitchfall to plugin (stdin)

| Line | Meaning |
|---|---|
| `size <rows> <cols>` | Sent at start and whenever the terminal is resized |
| `theme <name>` | Sent at start |
| `quit` | The plugin is closing. Exit now. |

After `quit`, glitchfall closes the pipes and sends `SIGTERM`, then `SIGKILL` if the plugin is still running 200 ms later. Reading stdin is optional.

The environment also has `GLITCHFALL_ROWS`, `GLITCHFALL_COLS` and `GLITCHFALL_THEME`.

### Errors

The plugin's stderr goes to `~/.config/glitchfall/plugin-<name>.log`. If the plugin exits on its own, glitchfall returns to the rain and shows a message naming that log file.
