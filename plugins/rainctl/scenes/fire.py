"""rainctl scene: a campfire for the battery and the heat.

The flame's height is the battery level; under 15% only red embers glow. Sparks fly up as the CPU gets hot: none
below 45 C, a shower near 90 C. On a machine without a battery the flame follows the heat instead.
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


class Fire:
    name = "fire"

    def __init__(self, rows, cols, data):
        self.rows, self.cols, self.data = rows, cols, data
        self.tick = 0
        self.rain = True
        self.sparks = []   # [x, y, vx, vy, life]
        self.owed = 0.0
        self.shown = None  # flame height drawn, eased toward the target
        self.seed = [random.random() * 6.28 for _ in range(cols)]

    def key(self, k):
        if k == "r":
            self.rain = not self.rain

    def cpu_temp(self):
        t = self.data.temps.get("cpu")
        return t[0] if t else None

    def level(self):
        """0..1: the battery, or the heat (40-95 C) without one"""
        if self.data.battery:
            return self.data.battery[0] / 100
        t = self.cpu_temp()
        return min(1.0, max(0.05, ((t or 40) - 40) / 55))

    def step(self):
        self.tick += 1
        base = self.rows - 3
        room = max(3, base - 3)
        target = self.level() * room * 0.85
        self.shown = target if self.shown is None else self.shown + (target - self.shown) * 0.15
        t = self.cpu_temp() or 0
        self.owed += max(0.0, (t - 45) / 45) * 1.6
        cx = self.cols / 2
        while self.owed >= 1 and len(self.sparks) < 80:
            self.sparks.append([cx + random.uniform(-2, 2), base - self.shown, random.uniform(-0.4, 0.4),
                                -random.uniform(0.6, 1.3), random.randint(8, 18)])
            self.owed -= 1
        self.owed = min(self.owed, 3)
        for s in self.sparks:
            s[0] += s[2] + math.sin(self.tick * 0.3 + s[4]) * 0.2
            s[1] += s[3]
            s[3] *= 0.97
            s[4] -= 1
        self.sparks = [s for s in self.sparks if s[4] > 0 and s[1] > 1]

    def draw(self, c):
        base = self.rows - 3
        if not self.rain:
            for y in range(1, self.rows):
                for x in range(self.cols):
                    c.put(y, x, NBSP)
        cx = self.cols // 2
        embers = self.data.battery is not None and self.data.battery[0] < 15
        h = self.shown or 0
        half = max(3, min(self.cols // 6, int(h * 0.9) + 3))  # the flame's half width at its foot
        for y in range(base, int(base - h) - 2, -1):
            up = (base - y) / max(1.0, h)  # 0 at the foot, 1 at the tip
            if up > 1.05:
                break
            for x in range(cx - half, cx + half + 1):
                d = abs(x - cx) / max(1, half)
                flick = 0.12 * math.sin(self.tick * 0.5 + self.seed[x % self.cols] * 3 + y * 0.7)
                edge = max(0.0, 1 - up) ** 0.8 * (1 + flick)  # narrower toward the tip
                if d > edge:
                    continue
                inner = d < edge * 0.45 and up < 0.6
                if embers:
                    color, ink = ("R" if inner else "r"), 1
                elif inner:
                    color, ink = ("W" if up < 0.25 else "Y"), 3
                elif up < 0.7:
                    color, ink = "o", 2
                else:
                    color, ink = "r", 1
                c.put(y, x, GLYPHS.shade(x, y, self.tick, ink, 2), color)
        for dx in range(-half - 2, half + 3):  # the logs
            x = cx + dx
            for y, slope in ((base + 1, 0), (base + 2, 1)):
                if abs(dx) <= half + 2 - slope:
                    c.put(y, x, GLYPHS.shade(x, y, 0, 3 if y == base + 1 else 2, 999), "y" if (dx + y) % 3 else "o")
        for x, y, vx, vy, life in self.sparks:
            c.glyph(int(y), int(round(x)), self.tick, "Y" if life > 10 else "o", period=2)
        if self.rows > 8:
            b = self.data.battery
            left = f"battery {b[0]}% {b[1]}" if b else "no battery: the flame is the heat"
            t = self.cpu_temp()
            right = f"cpu {t:.0f}°C" if t is not None else "no cpu sensor"
            c.text(self.rows - 1, 2, left, "R" if embers else "T")
            c.text(self.rows - 1, max(2, self.cols - len(right) - 2), right, "R" if t and t >= 90 else "T")

    def status(self):
        b = self.data.battery
        t = self.cpu_temp()
        bat = f"battery {b[0]}% {b[1]}" if b else "no battery"
        heat = f"cpu {t:.0f}°C" if t is not None else "cpu ?"
        return f"[FIRE]  {bat}  {heat}  {len(self.sparks)} sparks  [r=rain]"
