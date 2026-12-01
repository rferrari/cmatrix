#!/usr/bin/env python3
"""glitchfall smoke test (`make check`).

Runs without a screen and never touches your config: every process gets a temporary HOME.

- Every plugin compiles (python3 -m py_compile).
- `glitchfall --help` and `--version` exit 0.
- rainctl: every scene in its SCENES opens with `scene <name>`, takes its keys (space, r, c) and sends a frame whose
  status line names the scene; `scene <old name>` reaches the renamed scene too.
- props and sysmon start and send a frame.

Exit 0 when everything passes; otherwise each failure is printed and the exit code is 1.
"""

import importlib.machinery
import importlib.util
import os
import py_compile
import re
import select
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

sys.dont_write_bytecode = True  # importing the plugins must not leave __pycache__ in plugins/

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PLUGINS = os.path.join(ROOT, "plugins")
BINARY = os.environ.get("GLITCHFALL", os.path.join(ROOT, "glitchfall"))
HOME = tempfile.mkdtemp(prefix="glitchfall-check-")
ENV = dict(os.environ, HOME=HOME, GLITCHFALL_ROWS="30", GLITCHFALL_COLS="100", GLITCHFALL_THEME="matrix")
failures = []


def fail(msg):
    failures.append(msg)
    print(f"FAIL {msg}")


def ok(msg):
    print(f"ok   {msg}")


def load(path, name):
    """Import a plugin script (no .py suffix) without running its main()"""
    loader = importlib.machinery.SourceFileLoader(name, path)
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    try:
        loader.exec_module(mod)
    except SystemExit as e:  # rainctl exits when plugin.toml and its scenes differ
        raise RuntimeError(str(e.code)) from None
    return mod


def talk(run, lines, seconds=2.0, delay=0.5):
    """Start a plugin, send `lines` (a list, or a list of lists sent `delay` apart), return (stdout text, exit code)"""
    p = subprocess.Popen([run], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=ENV,
                         cwd=os.path.dirname(run))
    groups = lines if lines and isinstance(lines[0], list) else [lines]
    out, end = b"", time.time() + seconds
    try:
        for i, group in enumerate(groups):
            p.stdin.write("".join(l + "\n" for l in group).encode())
            p.stdin.flush()
            stop = time.time() + (delay if i < len(groups) - 1 else 0)
            while time.time() < stop:
                r, _, _ = select.select([p.stdout], [], [], 0.05)
                if r:
                    out += os.read(p.stdout.fileno(), 1 << 16)
        while time.time() < end:
            r, _, _ = select.select([p.stdout], [], [], 0.05)
            if r:
                chunk = os.read(p.stdout.fileno(), 1 << 16)
                if not chunk:
                    break
                out += chunk
        p.stdin.write(b"quit\n")
        p.stdin.flush()
    except BrokenPipeError:
        pass
    try:
        rest, err = p.communicate(timeout=3)
        out += rest
    except subprocess.TimeoutExpired:
        p.kill()
        rest, err = p.communicate()
        out += rest
        return out.decode("utf-8", "replace"), "killed (did not quit)", err.decode("utf-8", "replace")
    return out.decode("utf-8", "replace"), p.returncode, err.decode("utf-8", "replace")


def check_compile():
    for name in sorted(os.listdir(PLUGINS)):
        run = os.path.join(PLUGINS, name, "run")
        if not os.path.isfile(run):
            continue
        try:
            with open(run) as f:
                first = f.readline()
            if "python" not in first:
                ok(f"{name}: not Python, compile skipped")
                continue
            py_compile.compile(run, cfile=os.path.join(HOME, f"{name}.pyc"), doraise=True)
            ok(f"{name}: compiles")
        except py_compile.PyCompileError as e:
            fail(f"{name}: does not compile: {e.msg.strip()}")


def check_binary():
    if not os.access(BINARY, os.X_OK):
        fail(f"{BINARY} not built (run make)")
        return
    for flag in ("--help", "-V"):
        r = subprocess.run([BINARY, flag], env=ENV, stdin=subprocess.DEVNULL, capture_output=True, timeout=10)
        if r.returncode == 0:
            ok(f"glitchfall {flag} exits 0")
        else:
            fail(f"glitchfall {flag} exits {r.returncode}")
    if os.path.exists(os.path.join(HOME, ".config", "glitchfall", "glitchfall.toml")):
        fail("glitchfall --help wrote a config")


def scene_check(run, scene, alias=None):
    """Open a scene (by `alias` if given), press its keys, expect frames naming it and a clean exit"""
    want = f"[{scene.name.upper()}]"
    out, code, err = talk(run, [["size 30 100", "theme matrix", f"scene {alias or scene.name}"],
                                ["key space", "key space", "key r", "key c"]], seconds=1.5, delay=1.0)
    label = f"rainctl {alias + ' -> ' if alias else ''}{scene.name}"
    if want not in out:
        return False, f"{label}: no frame with {want} (stderr: {err.strip()[-200:] or 'empty'})"
    if out.count("\nend") + out.startswith("end") < 2:
        return False, f"{label}: fewer than 2 frames"
    if code != 0:
        return False, f"{label}: exit {code} (stderr: {err.strip()[-200:]})"
    return True, f"{label}: opens, takes keys, draws {want}"


def check_rainctl():
    run = os.path.join(PLUGINS, "rainctl", "run")
    mod = load(run, "rainctl")
    scenes = list(mod.SCENES)
    jobs = [(s, None) for s in scenes]
    for old, new in getattr(mod, "OLD_NAMES", {"fish": "aqua"}).items():
        target = next((s for s in scenes if s.name == new), None)
        if target is None:
            fail(f"rainctl: old name {old} points to {new}, which is not a scene")
        else:
            jobs.append((target, old))
    with ThreadPoolExecutor(max_workers=4) as pool:
        for good, msg in pool.map(lambda j: scene_check(run, *j), jobs):
            (ok if good else fail)(msg)
    return mod


def check_plugin(name, lines, expect):
    run = os.path.join(PLUGINS, name, "run")
    if not os.path.isfile(run):
        fail(f"{name}: missing")
        return
    out, code, err = talk(run, lines, seconds=2.0)
    if expect not in out:
        fail(f"{name}: no {expect!r} in its output (stderr: {err.strip()[-200:] or 'empty'})")
    elif code != 0:
        fail(f"{name}: exit {code} (stderr: {err.strip()[-200:]})")
    else:
        ok(f"{name}: starts and sends a frame")


def main():
    print(f"glitchfall smoke test, HOME={HOME}")
    check_compile()
    check_binary()
    try:
        check_rainctl()
    except RuntimeError as e:
        fail(f"rainctl does not start: {e}")
        print(f"\nFAILED: {len(failures)} failure(s)")
        shutil.rmtree(HOME, ignore_errors=True)
        return 1
    check_plugin("props", ["size 30 100", "theme matrix"], "end")
    check_plugin("sysmon", ["size 30 100", "theme matrix"], "end")
    for extra in CHECKS:
        extra()
    print(f"\n{'FAILED' if failures else 'passed'}: {len(failures)} failure(s)")
    shutil.rmtree(HOME, ignore_errors=True)
    return 1 if failures else 0


def check_scene_table():
    """glitchfall and rainctl read the same [scenes] table, and every scene key is in the README, GUIDE and man page"""
    mod = load(os.path.join(PLUGINS, "rainctl", "run"), "rainctl_table")
    table = mod.SCENE_TABLE
    r = subprocess.run([BINARY, "--scenes"], env=ENV, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=10)
    seen = {}
    for line in r.stdout.splitlines():
        f = line.split()
        seen[f[0]] = (f[1], f[2], f[3:])
    if seen != table:
        fail(f"glitchfall --scenes differs from rainctl's table: {seen} vs {table}")
    else:
        ok(f"glitchfall and rainctl read the same {len(table)} scenes")
    docs = {name: open(os.path.join(ROOT, name), encoding="utf-8").read()
            for name in ("README.md", "docs/GUIDE.md", "docs/glitchfall.1")}
    for scene, (key, label, words) in table.items():
        missing = [n for n, text in docs.items()
                   if (f'.I "{key}"' if n.endswith(".1") else f"`{key}`") not in text]
        if missing:
            fail(f"scene {scene}: key {key} missing from {', '.join(missing)}")
    ok("every scene key is in the README, GUIDE and man page") if not any(
        f.startswith("scene ") for f in failures) else None


def check_props_presets():
    """props takes its presets from glitchfall --themes (no copy of its own), and copying a preset to custom keeps
    every value of it"""
    run = os.path.join(PLUGINS, "props", "run")
    src = open(run, encoding="utf-8").read()
    if "PRESETS = {" in src:
        fail("props keeps its own PRESETS table; it should read glitchfall --themes")
    r = subprocess.run([BINARY, "--themes"], env=ENV, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=10)
    themes = {f[0]: [int(v) for v in f[1:]] for f in (l.split() for l in r.stdout.splitlines()) if len(f) == 8}
    if "neon" not in themes:
        fail("glitchfall --themes has no neon")
        return
    cfg_dir = os.path.join(HOME, ".config", "glitchfall")
    os.makedirs(cfg_dir, exist_ok=True)
    cfg = os.path.join(cfg_dir, "glitchfall.toml")
    with open(cfg, "w") as f:
        f.write('[general]\ntheme = "neon"\n')
    env = dict(ENV, GLITCHFALL_EXE=BINARY)
    p = subprocess.Popen([run], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, env=env)
    try:  # down to "speed", then one step up: props switches to custom, starting from neon's look
        p.communicate(b"size 30 100\ntheme neon\nkey k\nkey l\nquit\n", timeout=10)
    except subprocess.TimeoutExpired:
        p.kill()
        fail("props did not quit")
        return
    got = dict(re.findall(r'^(\w+) = "?([^"\n]*)"?$', open(cfg).read(), re.M))
    color, bold, classic, rainbow, lam, delay, _ = themes["neon"]
    want = {"theme": "custom", "color": str(color), "bold": str(bold), "classic": str(classic),
            "rainbow": str(rainbow), "lambda": str(lam), "update_delay": str(delay + 2)}
    wrong = {k: (got.get(k), v) for k, v in want.items() if got.get(k) != v}
    if wrong:
        fail(f"props: neon copied to custom wrong (got, want): {wrong}")
    else:
        ok("props: presets come from glitchfall, and neon copies to custom with every value")


def check_sampler():
    """rainctl's Sampler reads battery, temperatures, disks, disk I/O and processes, and stays cheap"""
    mod = load(os.path.join(PLUGINS, "rainctl", "run"), "rainctl_sampler")
    d = mod.Sampler()
    time.sleep(1.05)
    t = time.time()
    d.sample()
    took = time.time() - t
    shown = (f"battery {d.battery}, temps {sorted(d.temps)}, {len(d.disks)} disk(s), "
             f"io {d.disk_read:.0f}/{d.disk_write:.0f} B/s, {len(d.procs)} busy process(es), top {d.top_process()}")
    bad = []
    if d.battery is not None and not (0 <= d.battery[0] <= 100):
        bad.append("battery percent")
    if not d.disks:
        bad.append("no disk found")
    if any(u > t for _, u, t in d.disks):
        bad.append("disk used > total")
    if d.procs and d.procs != sorted(d.procs, reverse=True):
        bad.append("processes not busiest first")
    if took > 0.25:
        bad.append(f"one sample took {took:.2f} s")
    if bad:
        fail(f"sampler: {', '.join(bad)} ({shown})")
    else:
        ok(f"sampler: {shown}, {took * 1000:.0f} ms")


def check_alerts():
    """glitchfall --alerts reads memory, disk, heat and battery; a line set low in the config makes it fire once"""
    def run_alerts(cfg_text):
        home = tempfile.mkdtemp(prefix="glitchfall-alerts-", dir=HOME)
        if cfg_text:
            os.makedirs(os.path.join(home, ".config", "glitchfall"))
            with open(os.path.join(home, ".config", "glitchfall", "glitchfall.toml"), "w") as f:
                f.write(cfg_text)
        r = subprocess.run([BINARY, "--alerts"], env=dict(ENV, HOME=home), stdin=subprocess.DEVNULL,
                           capture_output=True, text=True, timeout=10)
        return r.returncode, {l.split()[0]: l.split()[1:] for l in r.stdout.splitlines() if l.strip()}
    code, got = run_alerts(None)
    if code != 0 or not {"memory", "disk", "temp", "battery"} <= set(got):
        fail(f"glitchfall --alerts: exit {code}, lines {sorted(got)}")
        return
    if got["disk"][2] == "ALERT" or got["memory"][2] == "ALERT":
        print(f"note glitchfall --alerts fires with the default lines on this machine: {got}")
    ok(f"alerts read: memory {got['memory'][0]}%, disk {got['disk'][0]}%, cpu {got['temp'][0]}C, battery {got['battery'][0]}")
    code, got = run_alerts('[general]\ntheme = "matrix"\nalert_disk = 1\n')
    if got.get("disk", ["", "", ""])[2] != "ALERT" or "line" not in got or got["line"][0] != "disk":
        fail(f"alert_disk = 1 does not fire the disk alert: {got}")
    else:
        ok(f"alert_disk = 1 fires: {' '.join(got['line'])}")
    code, got = run_alerts('[general]\ntheme = "matrix"\nalerts = false\nalert_disk = 1\n')
    if got.get("alerts") != ["off"]:
        fail(f"alerts = false is not read: {got.get('alerts')}")
    else:
        ok("alerts = false turns them off")


def check_wash():
    """Changing scene washes the old one out: the frames speed up and a frame shows the new status above old rows"""
    run = os.path.join(PLUGINS, "rainctl", "run")
    out, code, err = talk(run, [["size 20 80", "theme matrix", "scene cpu"], ["scene memory"]], seconds=2.4, delay=1.2)
    frames = [f for f in out.split("\nend") if "row " in f]
    curtain = re.compile(r"^row \^W[^ ^]{60,}$", re.M)  # a full row of bright rain heads
    mixed = [f for f in frames if "[MEMORY]" in f and curtain.search(f)]
    after = [f for f in frames if "[MEMORY]" in f]
    if code != 0:
        fail(f"wash: rainctl exit {code} ({err.strip()[-200:]})")
    elif len(after) < 8:
        fail(f"wash: only {len(after)} frames in 1.2 s after the change (expected the faster wash frames)")
    elif not mixed:
        fail("wash: no frame with the curtain while the scene changed")
    else:
        ok(f"wash: the change sends {len(after)} frames in 1.2 s, {len(mixed)} with the curtain")


CHECKS = [check_scene_table, check_props_presets, check_sampler, check_alerts, check_wash]

if __name__ == "__main__":
    sys.exit(main())
