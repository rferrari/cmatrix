"""rainctl scene: Memory as a box that fills."""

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


class Memory:
    """A glyph box that fills with used memory (and cache above it).
    Page allocations fall into it as rain streams; freed pages rise out."""
    name = "memory"

    def __init__(self, rows, cols, data):
        self.rows, self.cols, self.data = rows, cols, data
        self.tick = 0
        self.drops = []  # dicts: x, y (float), up (bool), speed, len
        self.owed = [0.0, 0.0]
        self.shown = None  # Filled rows (float), eased toward the target
        self.rain = True  # r toggles rain behind the memory box
        # Box geometry: walls at bx0 and bx1, floor at the bottom row, open top
        labels = 22 if cols >= 60 else 0
        inner = max(6, min(48, cols - labels - 4))
        self.bx0 = max(0, (cols - labels - inner - 2) // 2)
        self.bx1 = self.bx0 + inner + 1
        self.floor = rows - 1
        self.top = 3 if rows >= 10 else 2  # Rows above it are the sky the drops fall through
        self.lx = self.bx1 + 3  # Labels column

    def key(self, k):
        if k == "r":
            self.rain = not self.rain

    @property
    def height(self):
        return max(1, self.floor - self.top)

    @staticmethod
    def rate_to_drops(rate):
        # Log scale: a drop or two a second at 1 MB/s, a downpour at 1 GB/s
        return max(0.0, math.log10(rate + 1) - 5.5) * 3

    def fill(self):
        total = self.data.mem_total
        return self.data.mem_used / total, self.data.mem_cache / total

    def step(self):
        self.tick += 1
        if getattr(self, '_frozen', False):
            return
        used, cache = self.fill()
        target = (used + cache) * self.height
        if self.shown is None:
            self.shown = 0.0  # Fill up from empty on open, like sysmon's progressive bars
        # One row per frame at most, so the box visibly fills
        self.shown += max(-1.0, min(1.0, target - self.shown))

        for i, rate in enumerate((self.data.alloc, self.data.freed)):
            self.owed[i] = min(self.owed[i] + self.rate_to_drops(rate) * FRAME, 4)
            while self.owed[i] >= 1:
                self.owed[i] -= 1
                x = random.randint(self.bx0 + 1, self.bx1 - 1)
                if i == 0:
                    self.drops.append({"x": x, "y": 0.0, "up": False,
                                       "speed": random.uniform(0.8, 1.6), "len": random.randint(2, 4)})
                else:
                    self.drops.append({"x": x, "y": float(self.surface()), "up": True,
                                       "speed": random.uniform(0.6, 1.2), "len": random.randint(1, 3)})
        surface = self.surface()
        alive = []
        for d in self.drops:
            d["y"] += -d["speed"] if d["up"] else d["speed"]
            if (not d["up"] and d["y"] < surface) or (d["up"] and d["y"] > -d["len"]):
                alive.append(d)
        self.drops = alive

    def surface(self):
        """Screen row of the top filled row"""
        return self.floor - max(1, math.ceil(self.shown or 0))

    def draw(self, c):
        if not self.rain:
            for y in range(1, self.top):
                for x in range(self.cols):
                    c.put(y, x, NBSP)
        used, cache = self.fill()
        h = self.height
        used_rows = used * h
        shown = self.shown or 0.0
        inner = range(self.bx0 + 1, self.bx1)

        # Walls and floor
        for y in range(self.top, self.floor + 1):
            c.glyph(y, self.bx0, self.tick, "T", period=8)
            c.glyph(y, self.bx1, self.tick, "T", period=8)
        for x in range(self.bx0, self.bx1 + 1):
            c.glyph(self.floor, x, self.tick, "T", period=8)

        # Contents, bottom up: used memory, then cache, then empty space
        for r in range(h - 1):
            y = self.floor - 1 - r
            level = shown - r  # How much of this row is filled, 0..1
            used_level = used_rows - r
            for i, x in enumerate(inner):
                part = (i + 0.5) / len(inner)
                if level >= 1 or part < level:
                    if used_level >= 1 or part < used_level:
                        c.glyph(y, x, self.tick, "G" if r % 2 == 0 else "g", period=6)
                    else:
                        c.glyph(y, x, self.tick, "c", period=10)
                else:
                    c.put(y, x, NBSP)
        # The surface row churns while it's still moving
        sy = self.surface()
        if abs(shown - (used + cache) * h) > 0.05:
            for x in inner:
                if c.cells[sy][x][0] != NBSP:
                    c.glyph(sy, x, self.tick, "W", period=1)

        # Allocations rain in, frees float out: a bright head with a theme-colored trail
        for d in self.drops:
            hy = int(d["y"])
            for k in range(d["len"]):
                y = hy + k if d["up"] else hy - k
                if 0 < y < self.floor:
                    col = ("W" if not d["up"] else "Y") if k == 0 else ("t" if not d["up"] else "y")
                    c.glyph(y, d["x"], self.tick, col, period=1, seed=y)

        # Labels to the right of the box, when there's room
        if self.lx + 18 <= self.cols:
            m = self.data.mem
            swap_used = m.get("SwapTotal", 0) - m.get("SwapFree", 0)
            rows = [
                (f"used  {gib(self.data.mem_used)}/{gib(self.data.mem_total)} GiB", "G"),
                (f"cache {gib(self.data.mem_cache)} GiB", "c"),
                (f"free  {gib(m.get('MemFree', 0))} GiB", "t"),
                (f"swap  {gib(swap_used)}/{gib(m.get('SwapTotal', 0))} GiB", "m"),
                (f"in  ↓ {human(self.data.alloc)}", "W"),
                (f"out ↑ {human(self.data.freed)}", "Y"),
            ]
            y0 = max(self.top, self.floor - len(rows))
            for i, (s, col) in enumerate(rows):
                if y0 + i < self.floor:
                    c.text(y0 + i, self.lx, s, col)

    def status(self):
        return f"[MEMORY]  used: {self.data.mem_used / self.data.mem_total * 100:3.0f}%  [space=freeze box r=rain]"

    def freeze(self):
        """Freeze the memory visualization (box, drops) but let rain continue."""
        self._frozen = True

    def unfreeze(self):
        self._frozen = False
        self.shown = None  # Will re-ease from current value
