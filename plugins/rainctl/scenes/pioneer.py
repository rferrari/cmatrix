"""rainctl scene: Pioneer's alpine night."""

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


def _mixf(a, b, t):
    t = max(0.0, min(1.0, t))
    return a * (1 - t) + b * t


def _hash(n):
    v = math.sin(n * 127.1 + 311.7) * 43758.5453
    return v - math.floor(v)


class Pioneer:
    """Pioneer's alpine night, ported from pioneer-intro-scene.ts by Highlander in pioneer-cli
    (https://github.com/coinmastersguild/pioneer-cli, MIT License, Copyright (c) 2025 Mario Zechner): a trail through a height-field
    valley, snow on the peaks, a lake, pines, a hiker by the trail, a moon, twinkling stars and a gold Bitcoin glyph
    above the skyline. The camera walks the trail and stops at the lake overlook, then the next trek starts.
    Like the fish it follows the CPU: the idler the machine, the faster the walk. Rain falls in the sky by
    default; r toggles it. Every pixel is a theme glyph, heavier where the scene is brighter."""
    name = "pioneer"
    PEAKS = ((-110, 118, 73, 0.9), (-73, 170, 102, 0.95), (-30, 238, 136, 1.05),
             (32, 264, 100, 0.95), (102, 228, 127, 1.1), (136, 152, 81, 0.95))
    BITCOIN = ("..#.#...", ".######.", "..#...##", "..#...##", "..#####.", "..#...##", "..#...##", ".######.",
               "..#.#...")
    HIKER = ("...hh...", "...hh...", "..booo..", ".bbooo..", ".bbooo.h", "..ooo.hh", "..ooo..h", "..o.o..h",
             ".oo.oo.h")
    FOV = math.tan(math.pi / 5)
    WALK = 32.0   # seconds for the whole trail at pace 1
    HOLD = 8.0    # seconds at the overlook before the next trek
    _heights = None  # the world's height field, shared by every Pioneer (built once, ~0.5 s)

    def __init__(self, rows, cols, data):
        self.rows, self.cols, self.data = rows, cols, data
        self.rain = True
        self.tick = 0
        self.pace = 1.0
        self.t = 0.0      # seconds into this trek, at pace 1
        if Pioneer._heights is None:
            Pioneer._heights = [self.terrain(x - 160, z - 40) for z in range(401) for x in range(321)]
        self.trees = []
        for i in range(300):
            x, z = _hash(i * 3) * 230 - 115, _hash(i * 3 + 1) * 200 - 20
            y = self.height(x, z)
            if self.lake(x, z) > 1.07 and y < 35 and abs(x - self.trail(z)) > 3:
                self.trees.append((x, y, z))

    @staticmethod
    def trail(z):
        return -27 + math.sin(z * 0.043) * 8

    @staticmethod
    def lake(x, z):
        return math.hypot((x - 32) / 48, (z - 117) / 63)

    @classmethod
    def terrain(cls, x, z):
        lake = cls.lake(x, z)
        if lake < 1:
            return 0.0
        foot = 4 + 2.5 * math.sin(x * 0.11 + z * 0.06) + 1.5 * math.cos(z * 0.09)
        h = min(1.0, (lake - 1) * 3) * foot
        ridge = math.sin(x * 0.31 + z * 0.17) * 2.5 + math.sin(x * 0.1 - z * 0.21) * 3
        for px, pz, peak, slope in cls.PEAKS:
            h = max(h, (peak - math.hypot(x - px, (z - pz) * 0.92) * slope + ridge) * 0.6)
        return max(0.0, h) * min(1.0, (lake - 1) * 3)

    def height(self, x, z):
        ix, iz = int(round(x + 160)), int(round(z + 40))
        if 0 <= ix <= 320 and 0 <= iz <= 400:
            return Pioneer._heights[iz * 321 + ix]
        return self.terrain(x, z)

    def camera(self):
        p = max(0.0, min(1.0, self.t / self.WALK))
        travel = p * p * (3 - 2 * p)
        z = -35 + travel * 100
        x = self.trail(z)
        ahead = self.trail(z + 25)
        yaw = math.atan2(ahead - x, 25) * (1 - travel * 0.65) + travel * 0.12
        return x, self.height(x, z) + 7 + travel * 4, z, yaw, -0.04 + travel * 0.015

    def key(self, k):
        if k == "r":
            self.rain = not self.rain

    def step(self):
        self.tick += 1
        target = 0.4 + 1.2 * (1 - min(1.0, max(0.0, self.data.cpu)))
        self.pace += (target - self.pace) * 0.1
        self.t += FRAME * self.pace
        if self.t > self.WALK + self.HOLD:
            self.t = 0.0

    def draw(self, c):
        top = 1                                   # row 0 is the status line
        W, H = self.cols, max(2, (self.rows - top) * 2)
        inf = float("inf")
        col = [None] * (W * H)                    # colour code per pixel, None = sky
        lvl = [0] * (W * H)
        dep = [inf] * (W * H)
        cx, cy, cz, yaw, pitch = self.camera()
        proj = min(W / (2 * self.FOV), H)
        horizon = H * 0.67 + pitch * proj
        sn, cs = math.sin(yaw), math.cos(yaw)
        secs = self.tick * FRAME

        def project(x, y, z):
            dx, dz = x - cx, z - cz
            d = dx * sn + dz * cs
            if d < 0.8:
                return None
            return W / 2 + (dx * cs - dz * sn) * proj / d, horizon - (y - cy) * proj / d, d, proj / d

        def plot(x, y, color, level, d=inf):
            px, py = int(round(x)), int(round(y))
            if 0 <= px < W and 0 <= py < H:
                i = py * W + px
                if d <= dep[i]:
                    col[i], lvl[i], dep[i] = color, level, d

        for i in range(130):                      # stars, at infinity, twinkling
            ang = (_hash(i + 400) - 0.5) * 2.3 - yaw
            if abs(ang) >= 1.5:
                continue
            b = 0.45 + 0.55 * (0.5 + 0.5 * math.sin(secs * 1.8 + i * 2.4))
            plot(W / 2 + math.tan(ang) * proj, horizon - (0.18 + _hash(i + 600) * 0.9) * proj,
                 "W" if b > 0.85 else "w", 1 if b > 0.85 else 0)
        ang = 0.43 - yaw                          # the moon
        if abs(ang) < 1.5:
            mx, my = W / 2 + math.tan(ang) * proj, horizon - proj * 0.46
            r = max(1.3, proj * 0.04)
            for y in range(-math.ceil(r), int(r) + 1):
                for x in range(-math.ceil(r), int(r) + 1):
                    if x * x + y * y <= r * r:
                        plot(mx + x, my + y, "Y", 3)

        # Terrain: front to back per column, each column keeping its occlusion frontier
        for column in range(W):
            side = (column + 0.5 - W / 2) / proj
            rx, rz = sn + cs * side, cs - sn * side
            bottom, d = H, 1.0
            while d < 370 and bottom > 0:
                x, z = cx + rx * d, cz + rz * d
                h = self.height(x, z)
                ytop = max(0, int(math.floor(horizon + (cy - h) * proj / d)))
                if ytop < bottom:
                    if self.lake(x, z) < 1 and h < 1:
                        ripple = math.sin(z * 2.8 + secs * 2.1 + math.sin(x * 0.4)) * 0.5 + 0.5
                        refl = max(0.0, math.sin(x * 0.09 + z * 0.045)) * 0.55
                        v = ripple * 0.45 + refl
                        color, level = ("C" if v > 0.7 else "c"), int(v * 3.9)
                    elif z < 165 and abs(x - self.trail(z)) < 1.8:
                        color, level = "o", 1 + int(0.5 + 0.5 * math.sin(z * 1.4))
                    else:
                        light = max(0.15, min(0.95, 0.48 + (self.height(x - 1, z + 1) - h) * 0.15))
                        if h > 29 + math.sin(x * 0.22 + z * 0.09) * 4:
                            color, level = ("W" if light > 0.6 else "w"), int(light * 3.9)
                        else:
                            color, level = "b", int(light * 3.2)
                    level = max(0, level - int(d / 160))  # distance haze: lighter ink far away
                    for y in range(ytop, bottom):
                        i = y * W + column
                        col[i], lvl[i], dep[i] = color, level, d
                    bottom = ytop
                d += 0.55 + d * 0.018

        for tx, ty, tz in self.trees:             # pines
            p = project(tx, ty, tz)
            if not p or p[2] > 180:
                continue
            size = max(1.0, p[3] * (3.5 + _hash(tx) * 2))
            for y in range(int(size)):
                hw = y * 0.3
                x = -hw
                while x <= hw:
                    plot(p[0] + x, p[1] - size + y, "g", 1 if p[2] < 90 else 0, p[2])
                    x += 1
        hz = -14                                  # the hiker beside the trail, passed as the trek begins
        hx = self.trail(hz) - 4
        for row, line in enumerate(self.HIKER):
            for k, ch in enumerate(line):
                if ch == ".":
                    continue
                p = project(hx + (k - 4) * 0.35, self.height(hx, hz) + (9 - row) * 0.48, hz)
                if not p:
                    continue
                color = {"o": "O", "h": "y", "b": "r"}[ch]
                for y in range(max(1, int(p[3] * 0.5))):
                    for x in range(max(1, int(p[3] * 0.4))):
                        plot(p[0] + x, p[1] + y, color, 3, p[2])
        bx, by, bz = -81, 89, 245                 # the gold Bitcoin glyph, raised, with a travelling glint
        for layer in (2, 1, 0):
            for row, line in enumerate(self.BITCOIN):
                for k, ch in enumerate(line):
                    if ch != "#":
                        continue
                    p = project(bx + (k - 4) * 3 + layer * 0.7, by + (4 - row) * 3 - layer * 0.3, bz + layer)
                    if not p:
                        continue
                    glint = max(0.0, math.cos(k * 0.5 - row * 0.22 - secs * 2.2)) ** 12
                    color = "o" if layer else ("W" if glint > 0.6 else "Y")
                    n = max(1, int(p[3] * 3))
                    for y in range(n):
                        for x in range(n):
                            plot(p[0] + x, p[1] + y, color, 3 if not layer else 2, p[2])
        for i in range(5):
            p = project(bx + math.cos(i * 2.4) * 17, by + math.sin(i * 2.4) * 17, bz - 2)
            sparkle = max(0.0, math.sin(secs * 3 + i * 1.7)) ** 10
            if p and sparkle >= 0.1:
                plot(p[0], p[1], "W", 3, p[2])
                if sparkle > 0.65:
                    for ox, oy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                        plot(p[0] + ox, p[1] + oy, "Y", 2, p[2])

        # Two pixels per row: keep the nearer one (stars and moon count as far); sky lets the rain through
        for row in range(top, self.rows):
            y = (row - top) * 2
            for x in range(W):
                a, b = y * W + x, min(H - 1, y + 1) * W + x
                i = a if col[a] is not None and (col[b] is None or dep[a] <= dep[b]) else b
                if col[i] is None:
                    if not self.rain:
                        c.put(row, x, NBSP)
                    continue
                period = 2 if col[i] in "wW" and dep[i] == inf else 8
                c.put(row, x, GLYPHS.shade(x, row, self.tick, lvl[i], period), col[i])

    def status(self):
        if self.t > self.WALK:
            mood = "at the lake"
        else:
            mood = "striding" if self.pace > 1.3 else ("hiking" if self.pace > 0.8 else "resting")
        return f"[PIONEER]  cpu {self.data.cpu * 100:.0f}%: {mood}  [r=rain]"
