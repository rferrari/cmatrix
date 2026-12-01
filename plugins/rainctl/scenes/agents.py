"""rainctl scene: the coding agents at work.

One figure per running agent session (Claude Code, Hermes, Codex, OpenCode, Gemini, aider, pioneer...): it walks while
its process is busy and sits when it waits, with its project (the folder it runs in) under it. Which programs count is
the `agents` setting in ~/.config/glitchfall/glitchfall.toml, a space-separated list of program names.
"""

import math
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
                                        "dir": rng.choice((-1, 1)), "color": COLORS[pid % len(COLORS)]}
            a["cpu"] = self.data.proc_cpu.get(pid, 0.0)
            a["busy"] = a["cpu"] > self.WORKING

    def step(self):
        self.tick += 1
        if self.tick % 5 == 0:  # once a second
            self.scan()
        for a in self.agents.values():
            if a["busy"]:
                a["x"] += a["dir"] * (0.3 + min(1.0, a["cpu"] / 100))
                if a["x"] < 2 or a["x"] > self.cols - 4:
                    a["dir"] = -a["dir"]

    def lanes(self):
        """The ground rows the figures stand on: one lane per 6 agents, spread over the screen"""
        n = max(1, math.ceil(len(self.agents) / 6))
        n = min(n, max(1, (self.rows - 2) // 6))
        step = (self.rows - 2) // n
        return [1 + step * (i + 1) - 2 for i in range(n)]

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
            ground = lanes[min(len(lanes) - 1, i // 6)]
            x = int(a["x"])
            if a["busy"]:  # walking: legs swing
                legs = "/ \\" if (self.tick // 2) % 2 else " | "
                body = ("/|\\", legs)
            else:          # sitting: knees out, waiting
                body = ("-|-", "_/ " if a["dir"] > 0 else " \\_")
            rows = (" o ",) + body
            for dy, line in enumerate(rows):
                for dx, ch in enumerate(line):
                    if ch != " ":
                        c.put(ground - 3 + dy, x + dx, ch, "W" if dy == 0 and a["busy"] else a["color"])
            label = f"{a['kind']}:{a['project']}"[:14]
            c.text(ground - 4, max(0, x + 1 - len(label) // 2), label, a["color"] if a["busy"] else "t", opaque=False)
        if not self.agents and self.rows > 4:
            msg = "no agents running (" + " ".join(self.names) + ")"
            c.text(self.rows // 2, max(0, (self.cols - len(msg)) // 2), msg[:self.cols], "t")

    def status(self):
        working = sum(1 for a in self.agents.values() if a["busy"])
        return f"[AGENTS]  {len(self.agents)} running, {working} working  [r=rain]"
