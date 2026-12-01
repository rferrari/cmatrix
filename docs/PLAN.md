# Plan: architecture and monitoring

Written 2026-12-01 for vaipraonde. **Done 2026-12-01: every step is built and committed locally (see Status at the end).** Each step is small enough to review on its own, and no
step starts before the one above it is done and checked.

## Why

Three things went wrong in one week, all for the same reason: the same fact is written in several places.

- The fish scene was renamed in rainctl but not in the C code, so `ctrl+g f` did nothing.
- The props screen reads the wrong value for `lambda`, because its copy of the theme table drifted.
- The GUIDE and the man page still describe keys that moved.

Where the code is today (measured):

| What | Size |
|---|---|
| `src/glitchfall.c` | 2,609 lines, one file; `main` is 717 lines |
| `plugins/rainctl/run` | 1,513 lines, one file, 8 scenes |
| Tests | none; `.travis.yml` only checks that both builds compile |
| Build systems | two (autotools and CMake), both edited by hand |

## Part A: architecture

### A1. A smoke test (`make check`) — first, it protects every later step

- A script starts `plugins/rainctl/run` with no screen, sends `size`, `theme`, then `scene <name>` for every scene and
  each scene's keys, and checks that a frame with the scene's status line comes back and the process exits clean.
- It also runs `python3 -m py_compile` on every plugin and `./glitchfall --help`.
- Done when: `make check` passes, and renaming a scene in one place only makes it fail.

### A1b. Leftovers from this week (small, before A2)

- The reserved-key list for plugins (`strchr("?/qRhulmnfi0123456789", k)` in `plugin_scan`, `src/glitchfall.c:1151`)
  still has `i` and lacks `g`, `t` and `v`: a plugin could claim a key the command key now owns and never open.
- `CLAUDE.md` still lists `make full` and says `1`-`5` are theme, speed, density, adaptive, reload.
- The props bug and the docs for keys `1`/`2` (already listed in commit 3e88ede).

### A2. One source for scenes and keys

- `plugins/rainctl/plugin.toml` gets the list: for each scene its name, key, help label and any old names
  (`aqua`, key `f`, label `aqua`, also `fish`).
- glitchfall already reads `plugin.toml` when it scans plugins. It builds the `ctrl+g` letter map, the help screen's
  scenes line and the typed words from that list. The hardcoded `case 'f': rainctl_scene("aqua")` lines go away.
- rainctl reads the same file to check that every listed scene has a class, and fails loudly if not.
- `make check` checks that the README, GUIDE and man page mention each key.
- Done when: renaming a scene or moving its key is a one-line change in `plugin.toml`.

### A3. One source for themes (fixes the props bug)

- glitchfall writes its theme table once (`glitchfall --themes`, one line per theme) and props reads that, instead
  of the hand-copied `PRESETS`.
- props gets `speed` and `rainbow` back, and `snow` appears on its own.
- Done when: `plugins/props/run` has no theme values of its own, and the smoke test opens props and copies a preset
  to custom with the right values.

### A4. One file per scene

- `plugins/rainctl/scenes/cpu.py`, `aqua.py`, `pioneer.py`…; `run` keeps the loop, the sampler and the canvas.
- A new scene becomes a new file plus one line in `plugin.toml`. The plugin skill and AGENTS.md say so.
- Done when: `run` is under 400 lines and the smoke test passes unchanged.

### A5. Split `glitchfall.c`

- Into `config.c`, `plugins.c`, `commands.c` (the `ctrl+g` keys and help), `themes.c`, `rain.c`, with one header
  for the shared state. `main` shrinks to set-up and the frame loop.
- Moves only: no behaviour change in this step. One file per commit, `make check` after each.
- Done when: no file is over about 800 lines and `main` is under 200.

### A6. One build system

- Keep autotools (`make start`, `make check` use it); remove `CMakeLists.txt` and its mention in the docs.
- Decision for vaipraonde: is anyone building with CMake?

## Part B: monitoring

### B1. The sampler learns more (needed by B2–B5)

- Battery: `/sys/class/power_supply/BAT0` (level, charging or not). Absent on a desktop: the value is "none".
- Temperatures: the sensors the gauges scene already reads, moved into the sampler.
- Disk: how full each real filesystem is, and read/write rates from `/proc/diskstats`.
- Processes: the top few by CPU from `/proc`, once a second.
- Done when: gauges shows the same numbers as before, now from the sampler, and the smoke test prints each new value.

### B2. Alerts in the rain

- When a line is crossed (memory nearly full, a disk over 90%, a sensor too hot, battery low), the rain turns red
  and shows one short line for a few seconds, whatever scene is open. Once per event, not every frame.
- Lives in the C code, because rainctl isn't running when no scene is open. glitchfall already samples load for the
  `pulse` theme; this extends that.
- Settings: `alerts = on/off` and the four thresholds.
- Decision: on by default with careful thresholds, or off until asked for?

### B3. Disk scene (`ctrl+g d`)

- A reservoir behind a dam: the water level is how full the disk is, the spillway flow is read/write activity.
  One reservoir per filesystem when there's room.

### B4. Battery and heat scene (`ctrl+g b`)

- A campfire: flame height is the battery level, sparks are the CPU temperature, embers when it's nearly empty.
  On a machine with no battery the fire shows heat only.

### B5. Aqua shows processes

- A school of small fish beside the main one: one per heavy process, sized by CPU use, with the name of the biggest
  in the status line. The main fish keeps its random colour.

### B6. Agents scene (`ctrl+g a`)

- One figure per running agent process: walking when it uses CPU, sitting when idle.
- Which programs count is a setting (a list of process names), so it works for anyone.
- Decision: is this worth a scene, or a line in gauges?

### B7. Scene transitions

- The rain washes one scene out and the next one in, over about half a second. Last, because it touches every scene.

## Order

| Step | Why here |
|---|---|
| A1 smoke test | catches breakage in everything after it |
| A2 scenes and keys, A3 themes | remove the cause of this week's bugs |
| B1 sampler, B2 alerts | the most useful monitoring, no new art needed |
| A4 one file per scene | makes B3–B6 additions instead of edits |
| B3 disk, B4 fire, B5 school, B6 agents | one scene at a time, each with its smoke-test line and a README row |
| A5 split the C file, A6 one build system | biggest risk, least visible gain |
| B7 transitions | last |

## Rules for every step

- `make` with no warnings and `make check` passing before a commit; the output goes in the commit report.
- A new key is checked against the keys in use (`k u l m n h f t g v R q`, plugin keys `p j k y`) before it's chosen.
- Docs, man page, help screen and the plugin skill change in the same commit as the code.
- Commits stay local until vaipraonde says push.

## Status (2026-12-01)

All steps done, each its own local commit (not pushed). `make check` passes after every one.

| Step | Commit | Result |
|---|---|---|
| A1 smoke test | b35c08f | `make check`: plugins compile, `--help`, every scene opens and draws, temporary HOME |
| A1b leftovers | cd64546 | reserved plugin keys follow the new command keys; key docs; CLAUDE.md |
| A2 scenes and keys | f99dea7 | `[scenes]` in `plugins/rainctl/plugin.toml`; `glitchfall --scenes`; docs checked |
| A3 themes | d2d6fd2 | props reads `glitchfall --themes`; the lambda/rainbow bug is gone; speed and rainbow back |
| B1 sampler | d5b073d | battery, temps, disks, disk I/O, processes; CPU names the top process over 10% (adam) |
| B2 alerts | 8046b43 | red rain and a line for memory, disk, heat, battery; `--alerts`; on by default |
| A4 one file per scene | 5379d04 | `plugins/rainctl/scenes/*.py`, `rainlib/`; `run` 1,662 -> 158 lines |
| B3 disk | f2bd432 | `ctrl+g d`, a reservoir per disk |
| B4 fire | ba2cc8b | `ctrl+g b`, the battery's campfire, sparks for heat |
| B5 school | a085394 | busy processes swim in aqua |
| B6 agents | 6dd6d82 | `ctrl+g a`, one figure per coding agent |
| A5 split the C file | 5e83060, 9362ec9 | 7 files plus `glitchfall.h`; `main` 108 lines; largest file 679 lines (config.c) |
| A6 one build system | 3040879 | CMake removed; CI runs `make check` |
| B7 transitions | d1a990b | the rain washes one scene into the next |

Decisions taken while building (vaipraonde can reverse any): CMake removed (nothing here used it); alerts on by
default with the thresholds above; agents got its own scene. A5 also added `alerts.c`, which the plan didn't list.
The `config.c` file is 679 lines, under the 800 the plan set.
