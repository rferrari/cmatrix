"""rainctl scene: The CPU skyline."""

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


class CPU:
    """A 2.5D skyline: one building per CPU core (cores grouped when they don't fit).
    Each is a box in oblique projection: a front face whose lit windows are
    the core's load, a darker side face receding up and to the right, and a
    rooftop that heats up with the core. Solid, so the rain never shows through
    a building; the sky is opaque too unless `r` lets the rain back in."""
    name = "cpu"
    lit, lit_side = "Y", "y"  # window colours: front, side face

    def __init__(self, rows, cols, data):
        self.rows, self.cols, self.data = rows, cols, data
        self.rain = False
        self.layout(len(self.loads()))
        self.tick = 0

    def loads(self):
        """(label, load 0-1) per building source"""
        return [("", c) for c in self.data.cores]

    def layout(self, n):
        rows, cols = self.rows, self.cols
        ground = rows - 1
        top = 2 if rows > 6 else 1
        # Depth k rows up = 2k columns right (cells are about twice as tall as wide)
        self.k = 1 if rows < 16 else 2
        side = 2 * self.k
        # One building per core while each gets 4+ columns of front, else group cores
        self.groups = max(1, min(n, (cols - 2) // (4 + side)))
        slot = (cols - 2) // self.groups
        x = (cols - slot * self.groups) // 2
        tallest = max(3, ground - top - self.k)
        self.buildings = []
        for g in range(self.groups):
            w = max(3, min(10, slot - side + random.randint(-1, 1)))
            h = random.randint(max(3, tallest * 5 // 10), tallest)
            # Floors on every other row, so windows read as bands
            wins = [(wy, wx) for wy in range(1, h - 1) if wy % 2 == 1 for wx in range(1, w - 1)]
            self.buildings.append({"x": x, "w": w, "h": h, "wins": wins or [(1, 1)], "lit": set()})
            x += slot
        # A few fixed stars for the opaque night sky
        self.stars = [(random.randint(top, max(top, ground - tallest)), random.randrange(cols))
                      for _ in range(cols // 12)]
        self.n = n

    def load(self, g):
        loads = [v for _, v in self.loads()] or [0.0]
        per = len(loads) / self.groups
        chunk = loads[int(g * per):int((g + 1) * per)] or loads[:1]
        return sum(chunk) / len(chunk)

    def key(self, k):
        if k == "r":
            self.rain = not self.rain

    def step(self):
        self.tick += 1
        for g, b in enumerate(self.buildings):
            want = round(self.load(g) * len(b["wins"]))
            # Move a few windows per frame toward the target, so it flickers
            for _ in range(max(1, len(b["wins"]) // 12)):
                if len(b["lit"]) < want:
                    b["lit"].add(random.choice(b["wins"]))
                elif len(b["lit"]) > want and b["lit"]:
                    b["lit"].discard(random.choice(list(b["lit"])))

    def draw(self, c):
        ground = self.rows - 1
        k = self.k
        if not self.rain:
            for y in range(1, ground):
                for x in range(self.cols):
                    c.put(y, x, NBSP)
            for y, x in self.stars:
                if GLYPHS.at(x, y, self.tick, 9) in GLYPHS.chars[:len(GLYPHS.chars) // 3]:
                    c.put(y, x, "·", "b")  # Twinkle: on for about a third of the time
        for x in range(self.cols):
            c.glyph(ground, x, self.tick, "b", period=12)  # Street

        tallest = max(self.buildings, key=lambda b: b["h"])
        # Left to right: each building's front covers its left neighbour's side face
        for g, b in enumerate(self.buildings):
            x0, w, h = b["x"], b["w"], b["h"]
            load = self.load(g)
            roof = "T" if load < 0.5 else ("Y" if load < 0.8 else "R")
            front_top = ground - h + 1

            # Side face: 2k columns, each shifted up half a row per column. Texture:
            # floor lines that recede with it, a back edge, and darkness between
            for j in range(2 * k):
                x = x0 + w + j
                s = j // 2 + 1
                for y in range(front_top - s, ground - s + 1):
                    up = ground - s - y  # Floors above the street, on this column
                    if j == 2 * k - 1 or y == front_top - s:
                        c.glyph(y, x, self.tick, "t", period=10)
                    elif up % 2 == 0:
                        lit = (h - 1 - up, w - 2) in b["lit"]
                        c.glyph(y, x, self.tick, self.lit_side if lit else "b", period=10)
                    else:
                        c.put(y, x, NBSP)

            # Rooftop: k rows above the front, sheared right by 2 columns per row
            for i in range(1, k + 1):
                y = front_top - i
                for x in range(x0 + 2 * i - 1, x0 + w + 2 * i - 1):
                    edge = i == k or x in (x0 + 2 * i - 1, x0 + w + 2 * i - 2)
                    if edge:
                        c.glyph(y, x, self.tick, roof, period=6)
                    else:
                        c.put(y, x, NBSP)

            # Front face: glyph frame, window bands inside
            for dy in range(h):
                y = ground - dy
                for dx in range(w):
                    x = x0 + dx
                    if dy == h - 1 or dx in (0, w - 1):
                        c.glyph(y, x, self.tick, roof if dy == h - 1 else "T", period=8)
                    elif (h - 1 - dy, dx) in b["lit"]:
                        c.glyph(y, x, self.tick, self.lit, period=2 if load > 0.5 else 3)
                    else:
                        c.put(y, x, NBSP)

            # Bold orange on the dark wall row between window bands, with a blank
            # margin so lit windows don't crowd it
            label = f"{load * 100:.0f}%"
            if len(label) <= w - 2 and h > 3:
                ly = front_top + 2 if h > 4 else front_top + 1
                lx = x0 + (w - len(label)) // 2
                for x in range(max(x0 + 1, lx - 1), min(x0 + w - 1, lx + len(label) + 1)):
                    c.put(ly, x, NBSP)
                c.text(ly, lx, label, "O")
            if b is tallest:
                ax = x0 + w // 2 + k
                c.glyph(front_top - k - 1, ax, self.tick, "R" if self.tick % 6 < 3 else "r", period=1)

    def status(self):
        top = self.data.top_process()
        busy = f"  top: {top[1]} {top[0]:.0f}%" if top else ""
        return f"[CPU]  load: {self.data.cpu * 100:3.0f}%  cores: {len(self.data.cores)}{busy}  [r=rain]"
