"""rainctl scene: sysmon's bars as glyph columns."""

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


class Gauges:
    """sysmon's bars as glyph columns over the rain. Like sysmon's progressive
    morph, each column moves one row per frame toward its value, with a white head."""
    name = "gauges"

    def __init__(self, rows, cols, data):
        self.rows, self.cols, self.data = rows, cols, data
        self.tick = 0
        self.shown = {}  # label -> fraction drawn
        self.bars = []   # (label, fraction, value text)
        self.gpu_prev = None
        self.last = 0.0
        self.rain = True  # r hides/shows the rain behind the gauges, like the city

    def measure(self):
        now = time.monotonic()
        if now - self.last < 1.0 and self.bars:
            return
        d = self.data
        bars = [("CPU", d.cpu, f"{d.cpu * 100:.0f}%"),
                ("MEM", d.mem_used / d.mem_total, f"{gib(d.mem_used)}G")]
        swap_total = d.mem.get("SwapTotal", 0)
        if swap_total:
            swap = swap_total - d.mem.get("SwapFree", 0)
            bars.append(("SWAP", swap / swap_total, f"{gib(swap)}G"))
        disk = shutil.disk_usage("/")
        bars.append(("DISK", disk.used / disk.total, f"{disk.used / disk.total * 100:.0f}%"))
        gpu = drm_client_ns()
        if self.gpu_prev and gpu:
            dt = max(1e-3, now - self.gpu_prev[1])
            per_engine = {}  # deltas per client first, then summed per engine (an exiting client can't go negative)
            for (driver, client, engine), ns in gpu.items():
                d = max(0, ns - self.gpu_prev[0].get((driver, client, engine), ns))
                per_engine[(driver, engine)] = per_engine.get((driver, engine), 0) + d
            g = min(1.0, max(per_engine.values(), default=0) / (dt * 1e9))
            bars.append(("GPU", g, f"{g * 100:.0f}%"))
        self.gpu_prev = (gpu, now)
        for kind, (t, crit) in self.data.temps.items():
            bars.append(({"cpu": "PKG", "ssd": "SSD"}.get(kind, kind.upper()), t / crit, f"{t:.0f}°C"))  # PKG: CPU package sensor
        bars += hwmon_extra()
        self.bars = bars
        self.last = now

    def key(self, k):
        if k == "r":
            self.rain = not self.rain

    def step(self):
        self.tick += 1
        self.measure()
        height = max(1, self.rows - 4)
        for label, frac, _ in self.bars:
            cur = self.shown.get(label, 0.0)
            stepsize = 1 / height
            self.shown[label] = min(frac, cur + stepsize) if cur < frac else max(frac, cur - stepsize)

    def draw(self, c):
        if not self.bars:
            return
        if not self.rain:
            for y in range(1, self.rows):
                for x in range(self.cols):
                    c.put(y, x, NBSP)
        bottom = self.rows - 3  # Two label rows under the columns
        height = max(1, bottom - 1)
        n = len(self.bars)
        for b, (label, frac, value) in enumerate(self.bars):
            # Spread the columns over the full width: each gets cols/n, the remainder shared out
            left = b * self.cols // n
            colw = (b + 1) * self.cols // n - left
            bw = max(1, min(10, colw - 2))
            x0 = left + (colw - bw) // 2
            shown = self.shown.get(label, 0.0)
            filled = int(shown * height + 0.5)
            growing = shown < frac - 1e-6
            if label == "BAT":  # a full battery is good: warn when it runs low
                hot = "R" if frac < 0.15 else ("Y" if frac < 0.3 else None)
            else:
                hot = "R" if frac > 0.9 else ("Y" if frac > 0.75 else None)
            for r in range(filled):
                head = growing and r == filled - 1
                # Columns in the theme colour; warnings switch to yellow/red
                col = "W" if head else (hot or ("T" if r % 2 == 0 else "t"))
                for x in range(x0, x0 + bw):
                    c.glyph(bottom - r, x, self.tick, col, period=1 if head else 4)
            # Opaque label and value rows across the column, so no rain glyph sits next to a number
            # (a stray glyph before "5%" read as "45%")
            last = b == n - 1
            for row in (bottom + 1, bottom + 2):
                c.text(row, left, " " * (colw + (1 if last else 0)))  # +1: a space after the last value too
            room = max(1, colw - 1)  # keep a blank column between neighbours
            if len(value) > room:
                value = re.sub(r"(\d+)\.(\d)", lambda m: str(round(float(m.group(0)))), value)  # 18.4G -> 18G
            label, value = label[:room], value[:room]
            c.text(bottom + 1, left + (colw - len(label)) // 2, label, "T")  # labels in the theme colour
            c.text(bottom + 2, left + (colw - len(value)) // 2, value, "G")  # values always green

    def status(self):
        return "[GAUGES]  cpu  mem  swap  disk  gpu  temp  [r=rain]"
