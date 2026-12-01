"""rainctl scene: The GPU skyline, one building per engine."""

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


from scenes.cpu import CPU  # noqa: F401


ENGINE_SHORT = {"render": "3D", "copy": "COPY", "video": "VIDEO", "video-enhance": "VE", "compute": "COMP",
                "gfx": "GFX", "dec": "DEC", "enc": "ENC"}


def nvidia_awake():
    """True when an NVIDIA GPU is powered up. Asking nvidia-smi about a sleeping laptop GPU
    wakes it and keeps it awake, so the GPU scene only asks when it's already on."""
    import glob
    states = []
    for path in glob.glob("/sys/bus/pci/drivers/nvidia/0000:*/power/runtime_status"):
        try:
            with open(path) as f:
                states.append(f.read().strip())
        except OSError:
            pass
    return any(s == "active" for s in states)


def nvidia_loads():
    """[(label, load)] for each NVIDIA GPU: shader, memory controller, encoder, decoder"""
    import subprocess
    try:
        out = subprocess.run(["nvidia-smi", "--query-gpu=utilization.gpu,utilization.memory,"
                              "utilization.encoder,utilization.decoder", "--format=csv,noheader,nounits"],
                             capture_output=True, text=True, timeout=1).stdout
    except (OSError, subprocess.SubprocessError):
        return []
    loads = []
    for line in out.splitlines():
        for label, field in zip(("NV", "NVMEM", "NVENC", "NVDEC"), line.split(",")):
            try:
                loads.append((label, int(field) / 100))
            except ValueError:
                pass  # "[N/A]": this card doesn't report it; keep the other fields
    return loads


class GPU(CPU):
    """The same skyline, one building per GPU engine: the kernel's per-client DRM engine
    counters (Intel, AMD…) plus NVIDIA through nvidia-smi while that GPU is awake.
    Windows are cyan, and each building's engine is named on the street."""
    name = "gpu"
    lit, lit_side = "C", "c"

    def __init__(self, rows, cols, data):
        self.prev, self.last, self.engines, self.nv = None, 0.0, [], "none"
        self.sample()
        super().__init__(rows, cols, data)

    def sample(self):
        now = time.monotonic()
        if now - self.last < 1.0 and self.engines:
            return
        ns = drm_client_ns()
        busy = {}  # (driver, engine) -> busy ns in this interval, summed over the clients seen both times
        for (driver, client, engine), v in ns.items():
            before = self.prev[0].get((driver, client, engine), v) if self.prev else v
            busy[(driver, engine)] = busy.get((driver, engine), 0) + max(0, v - before)
        dt = max(1e-3, now - self.prev[1]) if self.prev else 1.0
        engines = [(ENGINE_SHORT.get(e, e[:5].upper()), min(1.0, b / (dt * 1e9))) for (_, e), b in sorted(busy.items())]
        self.prev = (ns, now)
        if nvidia_awake():
            nv = nvidia_loads()
            self.nv = "on" if nv else "no data"
            engines += nv
        else:
            import glob
            self.nv = "asleep" if glob.glob("/sys/bus/pci/drivers/nvidia/0000:*") else "none"
            if self.nv == "asleep":
                engines.append(("NV zz", 0.0))
        self.engines = engines or [("GPU", 0.0)]
        self.last = now

    def loads(self):
        return self.engines

    def step(self):
        self.sample()
        if len(self.engines) != self.n:  # an engine came or went (NVIDIA woke up): new skyline
            self.layout(len(self.engines))
        super().step()

    def draw(self, c):
        super().draw(c)
        if self.groups != len(self.engines):
            return  # grouped: no room for a name per building
        ground = self.rows - 1
        for b, (label, _) in zip(self.buildings, self.engines):
            label = label[:b["w"]]
            c.text(ground, b["x"] + (b["w"] - len(label)) // 2, label, "W")

    def status(self):
        busiest = max(self.engines, key=lambda e: e[1])
        return f"[GPU]  busiest: {busiest[0]} {busiest[1] * 100:.0f}%  engines: {len(self.engines)}  nvidia: {self.nv}  [r=rain]"
