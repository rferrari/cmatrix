"""rainctl scene: The aquarium."""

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


class Aqua:
    """The aquarium: a fish swimming to its anemone and back, drawn in the theme's glyphs over dark water.
    Each time aqua opens the fish gets a random colour; c cycles them (PALETTES).
    Inspired by bio-informatician's ASCII clownfish, https://github.com/bio-informatician/prompt (our own code).
    Tied to the CPU (adam): the idler the machine, the faster it swims and beats its tail; under load it
    slows to a drift. The rain is on by default, r toggles it. The body's glyphs travel with the fish like scales, the fins
    shimmer, the anemone's tentacles sway, and a few bubbles rise.
    The fish turns by narrowing to a head-on sliver and widening again the other way."""
    name = "aqua"
    # Fish colours, by role in color_at's clownfish: O body, o lower body and fins, W bands, r outline, mouth and fin
    # edges, Y back lit from above. Plugin colour letters (docs/PLUGINS.md); uppercase is bold.
    PALETTES = [
        ("clownfish", {"O": "O", "o": "o", "W": "W", "r": "r", "Y": "Y"}),
        ("blue tang", {"O": "B", "o": "b", "W": "Y", "r": "b", "Y": "C"}),
        ("lemon", {"O": "Y", "o": "y", "W": "W", "r": "o", "Y": "W"}),
        ("neon", {"O": "C", "o": "c", "W": "M", "r": "b", "Y": "W"}),
        ("royal", {"O": "M", "o": "m", "W": "Y", "r": "r", "Y": "W"}),
        ("emerald", {"O": "G", "o": "g", "W": "Y", "r": "c", "Y": "W"}),
        ("ghost", {"O": "W", "o": "w", "W": "c", "r": "b", "Y": "W"}),
    ]

    def __init__(self, rows, cols, data):
        self.rows, self.cols, self.data = rows, cols, data
        self.palette = random.randrange(len(self.PALETTES))  # a new fish colour each time aqua opens (adam)
        self.pace = 1.0  # 1.6 on an idle machine, 0.4 at full CPU, eased
        self.rain = True
        self.tick = 0
        self.phase = 0.0
        self.bed = rows - 1 if rows < 16 else rows - 2   # first row of sand
        avail = max(3, self.bed - 1)                      # water rows under the status line
        self.hb = max(4.0, min(avail * (0.55 if rows < 16 else 0.34), cols * 0.1))  # body height in rows
        self.length = min(self.hb * 4.2, cols * 0.5)       # nose to tail tip, in columns (cells are ~2:1)
        # The anemone: a dome of tentacles on the sand, right of centre
        aw = max(8, int(self.length * 0.9))
        self.ah = max(2, int(avail * 0.5))
        self.ax = int(cols * 0.72)
        self.tentacles = []
        for i in range(aw // 2):
            base = self.ax - aw // 2 + i * 2 + random.choice((0, 1))
            dome = 1 - (2 * i / max(1, aw // 2 - 1) - 1) ** 2
            h = max(2, int(self.ah * (0.55 + 0.45 * dome) * random.uniform(0.85, 1.1)))
            self.tentacles.append((base, h, random.uniform(0, 6.28), i % 2))  # i % 2: front or back row
        # Where the fish swims: from the left edge to inside the anemone, bobbing
        half = self.hb / 2
        top, bottom = 1 + half * 1.5 + 1, self.bed - 1 - half * 1.4
        if bottom < top:
            top = bottom = (top + bottom) / 2
        self.y0, self.bob = (top + bottom) / 2 + (bottom - top) * 0.1, (bottom - top) * 0.35
        self.xl, self.xr = self.length / 2 + 1, self.ax + aw * 0.05
        self.x = self.xl
        self.facing, self.turn = 1, None   # turn: 0..1 while turning around
        self.speed = max(0.35, self.length / 45)
        self.bubbles = []                  # [x, y, wobble phase]
        self.school = {}                   # pid -> small fish for a busy process: x, y, dir, speed, color, size, name
        self.sand = [random.random() for _ in range(cols)]

    def key(self, k):
        if k == "r":
            self.rain = not self.rain
        elif k == "c":
            self.palette = (self.palette + 1) % len(self.PALETTES)

    @property
    def scale(self):
        """Signed horizontal scale: +1 facing right, -1 left, through 0 while turning"""
        if self.turn is None:
            return self.facing
        return self.facing * math.cos(math.pi * self.turn)

    @property
    def y(self):
        return self.y0 + self.bob * math.sin(self.tick * 0.045)

    SCHOOL_MIN = 10.0   # % of a core: a process busier than this swims in the tank (adam: top process over 10%)
    SCHOOL_COLORS = "CYGMBW"

    def swim_school(self):
        """One fish per process over SCHOOL_MIN. Each grows with its CPU use (adam: fish grow with the CPU), easing over
        about two seconds: one column per 5% of a core (5 at 10%, 16 at 65%, 24 past 100%), three rows tall from 8
        columns and five from 16. A process that calms down shrinks away before it leaves."""
        busy = {pid: (pct, name) for pct, name, pid in self.data.procs if pct > self.SCHOOL_MIN}
        top_water, low_water = 2, max(3, self.bed - 2)
        for pid, (pct, name) in list(busy.items())[:6]:
            f = self.school.get(pid)
            if f is None:
                rng = random.Random(pid)
                f = self.school[pid] = {"x": rng.uniform(0, self.cols), "y": rng.uniform(top_water, low_water),
                                        "dir": rng.choice((-1, 1)), "color": self.SCHOOL_COLORS[pid % 6], "name": name,
                                        "grow": 1.0}
            f["target"] = 3 + min(21, round(pct * 0.2))  # 1 column per 5% of a core: 44% -> 12, 65% -> 16, 100% -> 23
            f["speed"] = 0.4 + min(1.2, pct / 100)
            f["pct"] = pct
        for pid, f in list(self.school.items()):
            if pid not in busy:
                f["target"], f["pct"] = 0, 0.0  # calmed down: shrink, then leave
            f["grow"] += (f["target"] - f["grow"]) * 0.12
            if f["target"] == 0 and f["grow"] < 1.5:
                del self.school[pid]
                continue
            f["size"] = max(2, int(round(f["grow"])))
            f["x"] += f["dir"] * f["speed"]
            f["y"] = min(max(3.0, f["y"] + 0.15 * math.sin(self.tick * 0.07 + f["x"] * 0.05)), max(4.0, self.bed - 3.0))
            if f["x"] < -f["size"] or f["x"] > self.cols + f["size"]:
                f["dir"] = -f["dir"]

    def draw_school(self, c):
        for f in self.school.values():
            n, x0, y = f["size"], int(f["x"]), int(round(f["y"]))
            for i in range(n):
                k = i if f["dir"] > 0 else n - 1 - i   # 0 tail .. n-1 nose
                ch = "}" if k == 0 else (">" if k == n - 1 else None) if f["dir"] > 0 else \
                    ("{" if k == 0 else ("<" if k == n - 1 else None))
                c.put(y, x0 + i, ch or GLYPHS.shade(x0 + i, y, self.tick, 2, 4), f["color"])
                if n >= 8 and 2 <= k <= n - 3:  # a big fish has a back and a belly: lighter glyphs above and below
                    c.put(y - 1, x0 + i, GLYPHS.shade(x0 + i, y - 1, self.tick, 1, 4), f["color"])
                    c.put(y + 1, x0 + i, GLYPHS.shade(x0 + i, y + 1, self.tick, 1, 4), f["color"])
                if n >= 16 and 4 <= k <= n - 5:  # a very busy one is taller still
                    c.put(y - 2, x0 + i, GLYPHS.shade(x0 + i, y - 2, self.tick, 0, 4), f["color"])
                    c.put(y + 2, x0 + i, GLYPHS.shade(x0 + i, y + 2, self.tick, 0, 4), f["color"])

    def step(self):
        self.tick += 1
        self.swim_school()
        target = 0.4 + 1.2 * (1 - min(1.0, max(0.0, self.data.cpu)))
        self.pace += (target - self.pace) * 0.1   # about two seconds to settle, so it never jerks
        self.phase += 0.9 * self.pace
        if self.turn is not None:
            self.turn += self.pace / 7
            if self.turn >= 1:
                self.facing, self.turn = -self.facing, None
        else:
            self.x += self.facing * self.speed * self.pace
            if (self.facing > 0 and self.x >= self.xr) or (self.facing < 0 and self.x <= self.xl):
                self.turn = 0.0
        for b in self.bubbles:
            b[1] -= 0.45
            b[2] += 0.5
        self.bubbles = [b for b in self.bubbles if b[1] > 1.5]
        if len(self.bubbles) < 6 and random.random() < 0.06:  # now and then, from the fish's mouth
            nose = self.x + self.scale * self.length / 2
            self.bubbles.append([nose, self.y - 0.5, 0.0])
        if len(self.bubbles) < 6 and random.random() < 0.03:  # or from the anemone
            self.bubbles.append([self.ax + random.uniform(-3, 3), self.bed - self.ah, 0.0])

    def tentacle(self, c, base, h, phase, tip_color, body_color):
        for j in range(h):
            frac = j / max(1, h - 1)
            sway = 1.6 * math.sin(self.tick * 0.16 + phase + frac * 1.8) * frac ** 1.3
            x, y = int(round(base + sway)), self.bed - 1 - j
            c.glyph(y, x, self.tick, tip_color if j == h - 1 else body_color, period=6)
            if frac < 0.35:
                c.glyph(y, x + 1, self.tick, body_color, period=6)  # thicker near the foot

    def fish(self, c):
        sx = self.scale
        a = max(0.18, abs(sx))
        sign = 1 if sx >= 0 else -1
        half_l, half_h = self.length / 2 * a, self.hb / 2
        cx, cy = self.x, self.y
        cell, row = 1 / max(1.0, half_l), 1 / half_h   # one column / one row, in body units
        for y in range(int(cy - half_h * 1.6) - 1, int(cy + half_h * 1.6) + 2):
            for x in range(int(cx - half_l) - 1, int(cx + half_l) + 2):
                s = (x + 0.5 - cx) / half_l * sign            # -1 tail tip .. +1 nose
                if abs(s) > 1.02:
                    continue
                mid = half_h * 0.12 * math.sin(self.phase - 3.0 * (1 - s)) * ((1 - s) / 2) ** 2
                v = -(y + 0.5 - (cy + mid)) / half_h         # +1 top of the body, -1 belly
                color, period, level = self.color_at(s, v, cell, row, half_h >= 3.5)
                if color is None:
                    continue
                if not (color == "W" and period == 3):  # the eye's glint stays white
                    color = self.PALETTES[self.palette][1].get(color, color)
                lx, ly = int(round((x - cx) * sign)), int(round(y - cy))  # glyphs move with the fish
                ch = NBSP if color == "k" else GLYPHS.shade(lx + 4099, ly + 997, self.tick, level, period)
                c.put(y, x, ch, "t" if color == "k" else color)

    @staticmethod
    def color_at(s, v, cell, row, big):
        """(colour, glyph period, ink level 0-3) of the fish at body coordinates, or (None, 0, 0) for
        water. 'k' is a black cell. Heavy glyphs fill the middle of the body, light ones its edges
        and the see-through fins, so the fish has volume. big: room for an outline and an eye glint."""
        ell = 1 - ((s - 0.12) / 0.88) ** 2
        hb = max(0.92 * math.sqrt(ell) if ell > 0 else 0.0, 0.32 if -0.9 <= s <= -0.55 else 0.0)
        # Eye: a black pupil, with a white glint when there's room
        ex = (s - 0.72) / max(cell * (1.7 if big else 0.6), 0.05)
        ey = (v - 0.28) / max(row * (1.1 if big else 0.5), 0.12)
        if ex * ex + ey * ey <= 1:
            return ("W", 3, 3) if big and ex > 0.25 and ey > 0.25 else ("k", 0, 0)
        if abs(v) <= hb:
            depth = 1 - abs(v) / max(hb, 1e-6)                  # 1 on the midline, 0 at the edge
            lit = 0.6 * depth + 0.25 * (v / max(hb, 1e-6) + 1) / 2 + 0.15 * (s + 1) / 2
            level = min(3, int(lit * 4.2))
            # Three wide white bands: behind the eye, mid-body (bulging forward), before the tail
            for centre, width in ((0.47 - 0.06 * (1 - v * v), 0.09), (-0.08 + 0.1 * (1 - v * v), 0.1),
                                  (-0.68, 0.06)):
                if abs(s - centre) <= max(width, cell * 1.0):
                    return "W", 8, max(2, level)
            if big and abs(v) > hb - row * 0.9:
                return "r", 8, 2                                # outline
            if s > 0.93 and -0.3 < v < -0.02:
                return "r", 8, 1                                # mouth
            if 0.18 <= s <= 0.4 and -0.55 <= v <= 0.0 and (s - 0.18) / 0.22 + abs(v + 0.25) / 0.3 <= 1.1:
                return "o", 3, 1                                # pectoral fin
            if v > 0.7 and s > -0.2:
                return "Y", 8, level                            # lit from above
            return ("O", 8, level) if v > -0.55 else ("o", 8, level)
        # Fins: light glyphs (see-through) with a darker edge
        fin = 0.0
        if v > 0 and -0.6 <= s <= 0.4:                          # dorsal: spiny front lower than the soft back
            fin = 0.38 * math.sin(math.pi * (s + 0.6) / 1.0) ** 0.6 * (0.65 if s > 0.0 else 1.0)
        elif v < 0 and -0.6 <= s <= -0.2:                       # anal
            fin = 0.32 * math.sin(math.pi * (s + 0.6) / 0.4) ** 0.7
        elif v < 0 and 0.1 <= s <= 0.3:                         # pelvic
            fin = 0.28 * math.sin(math.pi * (s - 0.1) / 0.2)
        if fin > 0 and abs(v) <= hb + fin:
            return ("r", 4, 1) if abs(v) > hb + fin - row * 0.9 else ("o", 4, 0)
        if s < -0.8:                                            # tail fan
            fan = 0.32 + 0.7 * (-0.8 - s) / 0.2
            if abs(v) <= fan:
                edge = abs(v) > fan - row * 0.9 or s < -1 + cell
                return ("r", 4, 1) if edge else ("O", 4, 0 if abs(v) > fan * 0.5 else 1)
        return None, 0, 0

    def draw(self, c):
        if not self.rain:
            for y in range(1, self.rows):
                for x in range(self.cols):
                    c.put(y, x, NBSP)
        if self.rows >= 16:  # the surface, rippling
            for x in range(self.cols):
                if math.sin(x * 0.31 + self.tick * 0.2) + math.sin(x * 0.13 - self.tick * 0.11) > 1.1:
                    c.glyph(1, x, self.tick, "b", period=6)
        for x in range(self.cols):  # sand, with a few pebbles
            for y in range(self.bed, self.rows):
                c.glyph(y, x, self.tick, "o" if self.sand[x] > 0.93 else "y", period=20)
            if self.sand[x] > 0.8:
                c.glyph(self.bed - 1, x, self.tick, "y", period=20)
        for base, h, phase, front in self.tentacles:
            if not front:
                self.tentacle(c, base, h, phase, "m", "m")
        self.draw_school(c)
        self.fish(c)
        for base, h, phase, front in self.tentacles:
            if front:
                self.tentacle(c, base, h, phase, "M", "m")
        for bx, by, wob in self.bubbles:
            c.glyph(int(by), int(round(bx + 0.8 * math.sin(wob))), self.tick, "c", period=2)

    def status(self):
        mood = "darting" if self.pace > 1.3 else ("swimming" if self.pace > 0.8 else "drifting")
        top = max(self.school.values(), key=lambda f: f["pct"], default=None)
        busy = f"  {len(self.school)} busy: {top['name']} {top['pct']:.0f}%" if top else ""
        return f"[AQUA]  {self.PALETTES[self.palette][0]}  cpu {self.data.cpu * 100:.0f}%: {mood}{busy}  [c=colour r=rain]"
