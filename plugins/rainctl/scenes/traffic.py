"""rainctl scene: Network traffic as cars."""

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


class Traffic:
    name = "traffic"

    def __init__(self, rows, cols, data):
        self.rows, self.cols, self.data = rows, cols, data
        self.cars = []  # dicts: id, lane (0 out, 1 in), x, len, speed, color
        self.tick = 0
        self.owed = [0.0, 0.0]
        self.ids = 0
        self.rain = True  # r toggles rain behind the highway

    def key(self, k):
        if k == "r":
            self.rain = not self.rain

    @staticmethod
    def rate_to_cars(rate):
        # Log scale: ~1 car/s at 10 KB/s, ~4 at 100 MB/s
        level = math.log10(rate + 1)
        return max(0.0, level - 3) * 0.8 + (0.15 if rate > 200 else 0)

    def step(self):
        self.tick += 1
        lanes = (self.data.tx, self.data.rx)
        for lane in (0, 1):
            self.owed[lane] += self.rate_to_cars(lanes[lane]) * FRAME
            if self.owed[lane] >= 1:
                level = math.log10(lanes[lane] + 1)
                length = 3 + min(6, int(max(0, level - 4) * 2)) + random.randint(0, 1)
                entry = -length if lane == 0 else self.cols
                clear = all(c["lane"] != lane or abs(c["x"] - entry) > c["len"] + length + 1
                            for c in self.cars)
                if clear:
                    self.ids += 1
                    self.cars.append({"id": self.ids, "lane": lane, "x": float(entry), "len": length,
                                      "speed": random.uniform(1.6, 2.4),
                                      "color": random.choice("TTTCMB")})
                    self.owed[lane] -= 1
                self.owed[lane] = min(self.owed[lane], 3)
        for car in self.cars:
            car["x"] += car["speed"] if car["lane"] == 0 else -car["speed"]
        self.cars = [c for c in self.cars if -c["len"] - 1 < c["x"] < self.cols + 1]

    def draw(self, c):
        base = self.rows - 1
        lane_y = (base - 3, base - 1)
        if not self.rain:
            for y in range(1, base - 4):
                for x in range(self.cols):
                    c.put(y, x, NBSP)
        # Road edges scroll with their lane's direction; the faster the lane, the faster they flow
        flow = [1 + int(min(3, math.log10(r + 1) / 2)) for r in (self.data.tx, self.data.rx)]
        shift_out, shift_in = self.tick * flow[0], self.tick * flow[1]
        for x in range(self.cols):
            c.put(base - 4, x, GLYPHS.at(x - shift_out, base - 4, 0, 1), "t")
            c.put(base, x, GLYPHS.at(x + shift_in, base, 0, 1), "t")
            if (x + self.tick) % 6 < 3:
                c.glyph(base - 2, x, self.tick, "W", period=3)
            else:
                c.put(base - 2, x, NBSP)
            c.put(lane_y[0], x, NBSP)
            c.put(lane_y[1], x, NBSP)
        for car in self.cars:
            y, x, n = lane_y[car["lane"]], int(car["x"]), car["len"]
            front = n - 1 if car["lane"] == 0 else 0
            back = 0 if car["lane"] == 0 else n - 1
            for i in range(n):
                col = "Y" if i == front else ("R" if i == back else car["color"])
                # Glyph keyed to the car and the cell within it, so letters ride along
                c.put(y, x + i, GLYPHS.at(car["id"] * 31 + i, car["lane"], self.tick, 2), col)
        if self.rows > 7:
            c.text(base - 5, 1, f"out {human(self.data.tx)} →", "c")
            label = f"← in {human(self.data.rx)}"
            c.text(base - 5, self.cols - len(label) - 1, label, "c")

    def status(self):
        return f"[TRAFFIC]  rx: {human(self.data.rx)}  tx: {human(self.data.tx)}  [space=freeze r=rain]"
