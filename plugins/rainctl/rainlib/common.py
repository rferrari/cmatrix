"""rainctl common: the theme's rain glyphs, the canvas scenes draw on, and small helpers."""

import math
import os
import random
import re
import select
import shutil
import sys
import time

NBSP = " "
FRAME = 0.2  # Seconds between frames; glitchfall itself runs at 5-8 fps

KANA = "".join(chr(c) for c in range(0xFF66, 0xFF9E))
LATIN = "".join(chr(c) for c in range(33, 124))
HEX = "0123456789ABCDEF"
# The same sets ordered from light to heavy ink (measured in Noto Sans Mono CJK), for shading with glyphs
KANA_RAMP = "ｰｨﾉｯｧﾆｭﾝﾍｪﾐｬｩｼｿｲﾄﾌﾚｫｮﾃﾂﾅﾘｱﾗﾒﾊﾋｹﾏｸｺﾕﾜｴｦｽｳﾁｷﾑﾔﾇﾈﾓｻｵﾎﾙﾖｾﾀｶﾛ"
LATIN_RAMP = "_.`,-\':;*\"!/\\^><i=+rj[])({?lc7JLvzsyxtT1fYCFe23Iuano5Z4S$V#g%EXkqPpw960hAGm@Udb8KOHDQ&NMRWB"
HEX_RAMP = "71CF2354E960A8DB"


class Glyphs:
    """The rain's character set, with a per-cell glyph that changes every few frames"""

    def __init__(self):
        self.set_theme(os.environ.get("GLITCHFALL_THEME", "matrix"))

    def set_theme(self, theme):
        classic = {"matrix": 1, "cycle": 1, "hacker": 2}.get(theme, 0)
        if theme == "custom":
            classic = self.config_classic()
        self.chars = (LATIN, KANA, HEX)[classic]
        ramp = (LATIN_RAMP, KANA_RAMP, HEX_RAMP)[classic]
        n = len(ramp)
        self.shades = [ramp[i * n // 4:(i + 1) * n // 4] for i in range(4)]  # 0 light .. 3 heavy

    @staticmethod
    def config_classic():
        path = os.path.expanduser("~/.config/glitchfall/glitchfall.toml")
        try:
            with open(path) as f:
                m = re.search(r"^\s*classic\s*=\s*(\d)", f.read(), re.M)
            return int(m.group(1)) if m and m.group(1) in "012" else 0
        except OSError:
            return 0

    def at(self, x, y, tick, period=4):
        """Same mixing as glitchfall's put_glyph(): stable for `period` frames, offset per cell"""
        h = (x * 73856093 ^ y * 19349663) & 0xFFFFFFFF
        h ^= ((tick + h % period) // period) * 83492791
        h &= 0xFFFFFFFF
        h ^= h >> 13
        h = (h * 0x5BD1E995) & 0xFFFFFFFF
        h ^= h >> 15
        return self.chars[h % len(self.chars)]

    def shade(self, x, y, tick, level, period=4):
        """A glyph from one of four ink levels (0 light .. 3 heavy), cycling like at()"""
        bucket = self.shades[max(0, min(3, level))]
        return bucket[ord(self.at(x, y, tick, period)) % len(bucket)]


GLYPHS = Glyphs()


def human(rate):
    for unit in ("B", "KB", "MB", "GB"):
        if rate < 1024 or unit == "GB":
            return f"{rate:.0f} {unit}/s" if unit == "B" else f"{rate:.1f} {unit}/s"
        rate /= 1024


def gib(kb):
    return f"{kb / 1048576:.1f}"


class Canvas:
    """Grid of (char, color) cells; ' ' is transparent"""

    def __init__(self, rows, cols):
        self.rows, self.cols = rows, cols
        self.cells = [[(" ", "t")] * cols for _ in range(rows)]

    def put(self, y, x, ch, color="t"):
        if 0 <= y < self.rows and 0 <= x < self.cols:
            self.cells[y][x] = (ch, color)

    def glyph(self, y, x, tick, color="t", period=4, seed=0):
        """A rain glyph; seed ties it to something that moves, like a car"""
        self.put(y, x, GLYPHS.at(x + seed * 7919, y, tick, period), color)

    def text(self, y, x, s, color="t", opaque=True):
        for i, ch in enumerate(s):
            self.put(y, x + i, NBSP if opaque and ch == " " else ch, color)

    def lines(self):
        out = []
        for row in self.cells:
            parts, cur = [], None
            for ch, color in row:
                if color != cur and ch != " ":
                    parts.append("^" + color)
                    cur = color
                parts.append("^^" if ch == "^" else ch)
            out.append("".join(parts).rstrip(" "))
        return out


def read_int(path):
    try:
        with open(path) as f:
            return int(f.read().strip())
    except (OSError, ValueError):
        return None


class Band:
    """A horizontal slice of a Canvas that a scene can draw into as if it were the whole screen"""

    def __init__(self, parent, y0, rows):
        self.parent, self.y0, self.rows, self.cols = parent, y0, rows, parent.cols

    @property
    def cells(self):
        return self.parent.cells[self.y0:self.y0 + self.rows]

    def put(self, y, x, ch, color="t"):
        if 0 <= y < self.rows:
            self.parent.put(self.y0 + y, x, ch, color)

    def glyph(self, y, x, tick, color="t", period=4, seed=0):
        self.put(y, x, GLYPHS.at(x + seed * 7919, self.y0 + y, tick, period), color)

    def text(self, y, x, s, color="t", opaque=True):
        for i, ch in enumerate(s):
            self.put(y, x + i, NBSP if opaque and ch == " " else ch, color)


WASH = 0.6  # seconds a scene change takes: the rain washes the old scene out and the new one in


def wash(new, old, progress, tick):
    """Mix two canvases of the same size while a scene changes: a curtain of bright rain falls from the top; above it the
    new scene, below it the old one. progress 0..1. Row 0 (the status line) is always the new scene's."""
    if old is None or old.rows != new.rows or old.cols != new.cols:
        return new
    cut = 1 + int(progress * (new.rows + 2))  # the curtain's head row, past the bottom at the end
    for y in range(1, new.rows):
        if y > cut:
            new.cells[y] = list(old.cells[y])
        elif y >= cut - 2:  # the curtain: three rows of rain heads, brightest in front
            color = ("C", "c", "W")[y - cut + 2]
            new.cells[y] = [(GLYPHS.at(x, y, tick, 1), color) for x in range(new.cols)]
    return new
