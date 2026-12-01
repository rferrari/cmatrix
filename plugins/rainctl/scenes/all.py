"""rainctl scene: Every data scene stacked."""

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


class All:
    """Every scene at once, one band each from top to bottom, with the rain running behind them all.
    Made for a full terminal: glitchfall -R 0. Each band needs 6 rows; bands that don't fit are dropped."""
    name = "all"
    KINDS = None  # set after SCENES exists

    def __init__(self, rows, cols, data):
        self.rows, self.cols = rows, cols
        fit = max(1, min(len(All.KINDS), (rows - 1) // 6))  # row 0 is the status line
        self.h = (rows - 1) // fit
        self.parts = []
        for i, kind in enumerate(All.KINDS[:fit]):
            part = kind(self.h, cols, data)
            if hasattr(part, "rain"):
                part.rain = True  # let the rain through everywhere
            self.parts.append(part)

    def key(self, k):
        for part in self.parts:
            if hasattr(part, "key"):
                part.key(k)

    def step(self):
        for part in self.parts:
            part.step()

    def draw(self, c):
        for i, part in enumerate(self.parts):
            band = Band(c, 1 + i * self.h, self.h)
            part.draw(band)
            band.text(0, 1, f" {part.status()} ", "T")  # each band's own title on its first row

    def status(self):
        return f"[ALL]  {len(self.parts)} scenes"
