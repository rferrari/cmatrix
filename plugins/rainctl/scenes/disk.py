"""rainctl scene: the disks as reservoirs behind a dam.

Each real filesystem is a reservoir: the water level is how full the disk is, with its mount and size on the dam.
Reads and writes are the spillway: water pours over the dam and splashes below, more the busier the disks are.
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


def size_text(n):
    for unit in ("B", "K", "M", "G", "T", "P"):
        if n < 1024 or unit == "P":
            return f"{n:.0f}{unit}" if unit in ("B", "K") else f"{n:.1f}{unit}"
        n /= 1024


class Disk:
    """Up to three reservoirs side by side, one per filesystem (the fullest first when there are more)"""
    name = "disk"

    def __init__(self, rows, cols, data):
        self.rows, self.cols, self.data = rows, cols, data
        self.tick = 0
        self.rain = True
        self.drops = []   # [x, y, vy] water going over a dam
        self.owed = 0.0

    def key(self, k):
        if k == "r":
            self.rain = not self.rain

    def basins(self):
        """(mount, used fraction, used, total, x0, x1) for each reservoir that fits"""
        disks = sorted(self.data.disks, key=lambda d: d[1] / max(1, d[2]), reverse=True)
        fit = max(1, min(len(disks), 3, self.cols // 28)) if disks else 0
        shown = sorted(disks[:fit], key=lambda d: d[0])
        width = self.cols // max(1, fit)
        out = []
        for i, (mount, used, total) in enumerate(shown):
            x0 = i * width + 2
            x1 = x0 + width - 9  # room for the dam and the spillway on its right
            out.append((mount, used / max(1, total), used, total, x0, x1))
        return out

    def step(self):
        self.tick += 1
        io = self.data.disk_read + self.data.disk_write
        # Log scale: a trickle at 100 KB/s, a torrent past 100 MB/s
        self.owed += max(0.0, math.log10(io + 1) - 4.5) * 1.4
        top = 2
        bottom = self.rows - 2
        basins = self.basins()
        while basins and self.owed >= 1 and len(self.drops) < 160:  # each drop over one of the dams
            mount, frac, used, total, x0, x1 = random.choice(basins)
            level = bottom - int(round(frac * (bottom - top - 1)))
            self.drops.append([x1 + 1 + random.random() * 0.8, float(max(level, top + 1)), 0.2])
            self.owed -= 1
        self.owed = min(self.owed, 4)
        for d in self.drops:
            d[2] += 0.25
            d[1] += d[2]
            d[0] += 0.5 + random.random() * 0.6
        self.drops = [d for d in self.drops if d[1] < self.rows - 1]

    def draw(self, c):
        top = 2
        bottom = self.rows - 2
        if not self.rain:
            for y in range(1, self.rows):
                for x in range(self.cols):
                    c.put(y, x, NBSP)
        for x in range(self.cols):  # the riverbed below everything
            c.glyph(self.rows - 1, x, self.tick, "y", period=20)
        for mount, frac, used, total, x0, x1 in self.basins():
            level = bottom - int(round(frac * (bottom - top - 1)))
            hot = frac >= 0.9
            for y in range(top, bottom + 1):  # the reservoir's walls: left bank and the dam
                c.glyph(y, x0, self.tick, "w", period=30)
                for dx in (1, 2):
                    c.put(y, x1 + dx - 1, GLYPHS.shade(x1 + dx, y, 0, 3 if dx == 1 else 2, 999), "W")
            for x in range(x0 + 1, x1):
                c.glyph(bottom + 1 if bottom + 1 < self.rows - 1 else bottom, x, self.tick, "w", period=30)
                for y in range(top, bottom + 1):
                    if y > level:  # water, darker deeper down
                        depth = (y - level) / max(1, bottom - level)
                        color = "B" if depth < 0.3 else "b"
                        c.put(y, x, GLYPHS.shade(x, y, self.tick, 1 + int(depth * 2), 6), "r" if hot and y == level + 1 else color)
                    elif y == level:  # the surface, rippling
                        wave = math.sin(x * 0.5 + self.tick * 0.3) + math.sin(x * 0.17 - self.tick * 0.2)
                        c.put(y, x, GLYPHS.shade(x, y, self.tick, 2 if wave > 0.6 else 1, 3), "C")
                    else:
                        c.put(y, x, NBSP)
            label = f" {mount} "
            info = f" {frac * 100:.0f}% of {size_text(total)} "
            if x1 - x0 > len(info) + 2:
                c.text(top, x0 + 2, label, "R" if hot else "T")
                c.text(top + 1, x0 + 2, info, "R" if hot else "t")
        for x, y, vy in self.drops:
            c.glyph(int(y), int(x), self.tick, "c" if vy < 1.2 else "C", period=2)
        if self.rows > 8:
            io = f"read {human(self.data.disk_read)}  write {human(self.data.disk_write)}"
            c.text(self.rows - 2, max(1, self.cols - len(io) - 2), io, "c")

    def status(self):
        disks = self.data.disks
        if not disks:
            return "[DISK]  no disk found  [r=rain]"
        mount, used, total = max(disks, key=lambda d: d[1] / max(1, d[2]))
        return (f"[DISK]  {mount} {used / max(1, total) * 100:.0f}% of {size_text(total)}  "
                f"read {human(self.data.disk_read)}  write {human(self.data.disk_write)}  [r=rain]")
