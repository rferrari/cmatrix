"""rainctl scene: the coding agents at work.

One little monster per running agent session (Claude Code, Hermes, Codex, OpenCode, Gemini, aider, pioneer...): its
colour says the program and the label under it its project (the folder it runs in); it stomps while its process is
busy and sleeps when it waits. Which programs count is the `agents` setting in ~/.config/glitchfall/glitchfall.toml,
a space-separated list of program names.
"""

import os
import random
import re
import select
import shutil
import sys
import time

from rainlib.common import *  # noqa: F401,F403
from rainlib.sampler import *  # noqa: F401,F403

DEFAULT_AGENTS = "claude hermes codex opencode gemini aider pioneer"
HELPERS = ("daemon", "attach", "bg-pty-host", "bg-spare", "mcp", "--version")  # an agent's helper processes, not sessions
COLORS = "CYGMBWO"


def agent_names():
    """The program names that count as agents: the `agents` setting, else DEFAULT_AGENTS"""
    try:
        with open(os.path.expanduser("~/.config/glitchfall/glitchfall.toml")) as f:
            m = re.search(r'^\s*agents\s*=\s*"([^"]*)"', f.read(), re.M)
        if m and m.group(1).strip():
            return m.group(1).split()
    except OSError:
        pass
    return DEFAULT_AGENTS.split()


def find_agents(names):
    """[(pid, kind, project)] for each running agent session: a process whose program name (or the program its first
    argument runs, for python/node scripts) is in `names`, minus its helper processes"""
    found = []
    for pid in os.listdir("/proc"):
        if not pid.isdigit():
            continue
        try:
            with open(f"/proc/{pid}/cmdline", "rb") as f:
                argv = [a.decode("utf-8", "replace") for a in f.read().split(b"\0") if a]
            with open(f"/proc/{pid}/comm") as f:
                comm = f.read().strip()
        except OSError:
            continue
        if not argv:
            continue
        progs = [comm, os.path.basename(argv[0])] + ([os.path.basename(argv[1])] if len(argv) > 1 else [])
        if "/claude/versions/" in argv[0]:
            progs.append("claude")  # Claude Code's background sessions run the versioned binary
        kind = next((n for n in names if n in progs), None)
        if not kind or any(h in a for a in argv[1:3] for h in HELPERS):
            continue
        try:
            project = os.path.basename(os.readlink(f"/proc/{pid}/cwd")) or "/"
        except OSError:
            project = "?"
        found.append((int(pid), kind, project))
    return sorted(found)


class Agents:
    name = "agents"
    WORKING = 2.0  # % of a core: above it the agent is working

    def __init__(self, rows, cols, data):
        self.rows, self.cols, self.data = rows, cols, data
        self.tick = 0
        self.rain = True
        self.names = agent_names()
        self.agents = {}   # pid -> {kind, project, x, dir, color, busy}
        self.scan()

    def key(self, k):
        if k == "r":
            self.rain = not self.rain

    def scan(self):
        seen = find_agents(self.names)
        live = {pid for pid, _, _ in seen}
        for pid in list(self.agents):
            if pid not in live:
                del self.agents[pid]
        for i, (pid, kind, project) in enumerate(seen):
            a = self.agents.get(pid)
            if a is None:
                rng = random.Random(pid)
                a = self.agents[pid] = {"kind": kind, "project": project, "x": rng.uniform(4, max(5, self.cols - 6)),
                                        "dir": rng.choice((-1, 1)),
                                        "color": COLORS[self.names.index(kind) % len(COLORS)]}  # colour = the program
            a["cpu"] = self.data.proc_cpu.get(pid, 0.0)
            a["busy"] = a["cpu"] > self.WORKING

    def step(self):
        self.tick += 1
        if self.tick % 5 == 0:  # once a second
            self.scan()
        for a in self.agents.values():
            if a["busy"]:
                a["x"] += a["dir"] * (0.3 + min(1.0, a["cpu"] / 100))
                if a["x"] < 2 or a["x"] > self.cols - 6:
                    a["dir"] = -a["dir"]
        # one lane: nudge neighbours apart so monsters don't pile up
        order = sorted(self.agents.values(), key=lambda a: a["x"])
        gap = max(6, min(15, (self.cols - 10) // max(1, len(order) - 1)))
        for l, r in zip(order, order[1:]):
            d = r["x"] - l["x"]
            if d < gap:
                push = (gap - d) / 2
                l["x"] = max(2, l["x"] - push)
                r["x"] = min(self.cols - 6, r["x"] + push)

    def lanes(self):
        """The ground row the figures stand on: every agent on one lane"""
        return [self.rows - 3]

    def draw(self, c):
        if not self.rain:
            for y in range(1, self.rows):
                for x in range(self.cols):
                    c.put(y, x, NBSP)
        lanes = self.lanes()
        for y in lanes:
            for x in range(self.cols):
                c.glyph(y + 1, x, self.tick, "y", period=20)
        for i, (pid, a) in enumerate(sorted(self.agents.items())):
            ground = lanes[0]
            x = int(a["x"])
            if a["busy"]:  # stomping: feet swing, horns up
                feet = "d   b" if (self.tick // 2) % 2 else "  d b"
                rows = (" ^ ^ ", "(o o)", "<###>", feet)
            else:          # asleep: horns down, snoring, feet tucked
                rows = (" - - ", "(~ ~)", "<###>", "\\___/")
            for dy, line in enumerate(rows):
                for dx, ch in enumerate(line):
                    if ch != " ":
                        c.put(ground - len(rows) + dy, x + dx, ch, a["color"])
            label = a["project"][:14]
            c.text(ground - len(rows) - 1, max(0, x + 2 - len(label) // 2), label, a["color"], opaque=False)
        if not self.agents and self.rows > 4:
            msg = "no agents running (" + " ".join(self.names) + ")"
            c.text(self.rows // 2, max(0, (self.cols - len(msg)) // 2), msg[:self.cols], "t")

    def status(self):
        working = sum(1 for a in self.agents.values() if a["busy"])
        return f"[AGENTS]  {len(self.agents)} running, {working} working  [r=rain]"
