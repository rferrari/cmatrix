"""rainctl sampler: reads /proc and /sys once a second for every scene (CPU, network, memory, battery,
temperatures, disks, processes) and the hardware readers the scenes share."""

import math
import os
import random
import re
import select
import shutil
import sys
import time

from rainlib.common import read_int  # noqa: F401


class Sampler:
    """Reads /proc once a second and keeps the deltas"""

    def __init__(self):
        self.cpu_prev = self.net_prev = self.vm_prev = None
        self.cores = [0.0]
        self.cpu = 0.0
        self.rx = self.tx = 0.0          # bytes/s
        self.alloc = self.freed = 0.0    # bytes/s of pages allocated / freed
        self.mem = {}                    # /proc/meminfo in kB
        self.battery = None              # (percent, "charging" | "discharging" | "full" | "idle"), None: no battery
        self.temps = {}                  # {"cpu": (celsius, critical), "ssd": ...}
        self.disks = []                  # [(mount, used bytes, total bytes)], one per real filesystem
        self.disk_read = self.disk_write = 0.0  # bytes/s, all physical disks
        self.procs = []                  # [(cpu %, name, pid)], busiest first; % of one core, like top
        self.proc_cpu = {}               # pid -> cpu % for every process over 0.5% of a core
        self.disk_prev = None
        self.proc_prev = {}              # pid -> cpu ticks at the last sample
        self.last = 0.0
        self.sample(force=True)
        time.sleep(0.25)  # A second read, so the first frame has real deltas
        self.sample(force=True)

    @property
    def mem_total(self):
        return self.mem.get("MemTotal", 1)

    @property
    def mem_used(self):  # kB that can't be reclaimed: apps, kernel
        return self.mem_total - self.mem.get("MemAvailable", self.mem.get("MemFree", 0))

    @property
    def mem_cache(self):  # kB of reclaimable cache
        return max(0, self.mem.get("MemAvailable", 0) - self.mem.get("MemFree", 0))

    def sample(self, force=False):
        now = time.time()
        if not force and now - self.last < 1.0:
            return
        dt = now - self.last if self.last else 1.0
        self.last = now

        cpus = []
        with open("/proc/stat") as f:
            for line in f:
                if not line.startswith("cpu"):
                    break
                v = [int(x) for x in line.split()[1:]]
                idle = v[3] + (v[4] if len(v) > 4 else 0)
                cpus.append((sum(v), idle))
        if self.cpu_prev and len(self.cpu_prev) == len(cpus):
            use = []
            for (t, i), (pt, pi) in zip(cpus, self.cpu_prev):
                dtot = t - pt
                use.append(1.0 - (i - pi) / dtot if dtot > 0 else 0.0)
            self.cpu, self.cores = use[0], use[1:] or [use[0]]
        self.cpu_prev = cpus

        rx = tx = 0
        with open("/proc/net/dev") as f:
            for line in f.readlines()[2:]:
                name, data = line.split(":", 1)
                if name.strip() == "lo":
                    continue
                v = data.split()
                rx += int(v[0])
                tx += int(v[8])
        if self.net_prev:
            self.rx = max(0, rx - self.net_prev[0]) / dt
            self.tx = max(0, tx - self.net_prev[1]) / dt
        self.net_prev = (rx, tx)

        mem = {}
        with open("/proc/meminfo") as f:
            for line in f:
                k, v = line.split(":", 1)
                mem[k] = int(v.split()[0])
        self.mem = mem

        alloc = freed = 0
        try:
            with open("/proc/vmstat") as f:
                for line in f:
                    k, v = line.split()
                    if k.startswith("pgalloc_"):
                        alloc += int(v)
                    elif k == "pgfree":
                        freed += int(v)
        except OSError:
            pass
        if self.vm_prev:
            page = os.sysconf("SC_PAGE_SIZE")
            self.alloc = max(0, alloc - self.vm_prev[0]) * page / dt
            self.freed = max(0, freed - self.vm_prev[1]) * page / dt
        self.vm_prev = (alloc, freed)

        self.battery = read_battery()
        self.temps = temps()
        self.disks = read_disks()
        io = read_disk_io()
        if self.disk_prev and io:
            self.disk_read = max(0, io[0] - self.disk_prev[0]) / dt
            self.disk_write = max(0, io[1] - self.disk_prev[1]) / dt
        self.disk_prev = io
        ticks = read_proc_ticks()
        hz = os.sysconf("SC_CLK_TCK")
        procs = []
        for pid, (name, t) in ticks.items():
            if pid in self.proc_prev:
                pct = max(0, t - self.proc_prev[pid]) / hz / dt * 100
                if pct >= 0.5:
                    procs.append((pct, name, pid))
        self.proc_cpu = {pid: pct for pct, name, pid in procs}  # every process over 0.5% of a core
        self.procs = sorted(procs, reverse=True)[:8]
        self.proc_prev = {pid: t for pid, (name, t) in ticks.items()}

    def top_process(self, over=10.0):
        """(cpu %, name) of the busiest process when it uses more than `over` % of a core, else None (adam: show the
        top process above 10%)"""
        if self.procs and self.procs[0][0] > over:
            return self.procs[0][:2]
        return None


def read_battery():
    """(percent, state) of the first battery in /sys/class/power_supply, None when there's no battery"""
    base = "/sys/class/power_supply"
    try:
        names = sorted(os.listdir(base))
    except OSError:
        return None
    for name in names:
        path = os.path.join(base, name)
        try:
            with open(os.path.join(path, "type")) as f:
                if f.read().strip() != "Battery":
                    continue
            with open(os.path.join(path, "capacity")) as f:
                pct = int(f.read().strip())
            with open(os.path.join(path, "status")) as f:
                status = f.read().strip().lower()
        except (OSError, ValueError):
            continue
        state = {"charging": "charging", "discharging": "discharging", "full": "full"}.get(status, "idle")
        return pct, state
    return None


REAL_FS = {"ext2", "ext3", "ext4", "btrfs", "xfs", "f2fs", "zfs", "ntfs", "ntfs3", "exfat", "vfat", "apfs", "hfsplus"}


def read_disks(min_bytes=2 << 30):
    """[(mount, used, total)] for each real filesystem of at least 2 GiB, one per device (btrfs / and /home share one)"""
    seen, out = set(), []
    try:
        with open("/proc/mounts") as f:
            mounts = [line.split()[:3] for line in f]
    except OSError:
        return out
    for dev, mount, fstype in mounts:
        if fstype not in REAL_FS or dev in seen:
            continue
        mount = mount.replace("\\040", " ")
        try:
            st = os.statvfs(mount)
        except OSError:
            continue
        total = st.f_blocks * st.f_frsize
        if total < min_bytes:
            continue
        seen.add(dev)
        out.append((mount, total - st.f_bavail * st.f_frsize, total))
    return out


def read_disk_io():
    """(bytes read, bytes written) since boot, summed over physical disks (not partitions, zram, loop or device-mapper)"""
    try:
        physical = {d for d in os.listdir("/sys/block") if os.path.exists(f"/sys/block/{d}/device")}
        rd = wr = 0
        with open("/proc/diskstats") as f:
            for line in f:
                v = line.split()
                if len(v) > 9 and v[2] in physical:
                    rd += int(v[5]) * 512
                    wr += int(v[9]) * 512
        return rd, wr
    except (OSError, ValueError):
        return None


def read_proc_ticks():
    """{pid: (name, utime + stime ticks)} for every process"""
    out = {}
    for pid in os.listdir("/proc"):
        if not pid.isdigit():
            continue
        try:
            with open(f"/proc/{pid}/stat", "rb") as f:
                raw = f.read().decode("utf-8", "replace")
        except OSError:
            continue
        lp, rp = raw.find("("), raw.rfind(")")
        if lp < 0 or rp < 0:
            continue
        rest = raw[rp + 2:].split()
        try:
            out[int(pid)] = (raw[lp + 1:rp], int(rest[11]) + int(rest[12]))
        except (IndexError, ValueError):
            continue
    return out


ENGINE = re.compile(r"drm-engine-(\S+):\s*(\d+)\s*ns")


def drm_client_ns():
    """Busy ns per (driver, client, engine). Deltas must be taken per client: a client that exits takes its
    counter with it, and subtracting summed totals would hide the others' work (CodeRabbit)."""
    out, seen = {}, set()
    for pid in filter(str.isdigit, os.listdir("/proc")):
        try:
            fds = os.listdir(f"/proc/{pid}/fdinfo")
        except OSError:
            continue
        for fd in fds:
            try:
                with open(f"/proc/{pid}/fdinfo/{fd}") as f:
                    text = f.read()
            except OSError:
                continue
            if "drm-engine-" not in text:
                continue
            client = re.search(r"drm-client-id:\s*(\d+)", text)
            driver = re.search(r"drm-driver:\s*(\S+)", text)
            pdev = re.search(r"drm-pdev:\s*(\S+)", text)  # client ids are only unique per device
            key = (driver.group(1) if driver else "?",
                   (pdev.group(1) if pdev else "") + "/" + (client.group(1) if client else f"{pid}/{fd}"))
            if key in seen:
                continue
            seen.add(key)
            for engine, ns in ENGINE.findall(text):
                out[(key[0], key[1], engine)] = int(ns)
    return out


def temps():
    """{'cpu': (celsius, critical), 'ssd': ...} from hwmon (same as sysmon)"""
    found = {}
    base = "/sys/class/hwmon"
    try:
        hwmons = sorted(os.listdir(base))
    except OSError:
        return found
    for hw in hwmons:
        path = os.path.join(base, hw)
        try:
            with open(os.path.join(path, "name")) as f:
                name = f.read().strip()
        except OSError:
            continue
        kind = {"coretemp": "cpu", "k10temp": "cpu", "zenpower": "cpu", "nvme": "ssd"}.get(name)
        if not kind or kind in found:
            continue
        wanted = ("Package id 0", "Tctl", "Tdie", "Composite")
        sensors = sorted(f[:-6] for f in os.listdir(path) if f.startswith("temp") and f.endswith("_input"))
        pick = None
        for t in sensors:
            try:
                with open(os.path.join(path, t + "_label")) as f:
                    if f.read().strip() in wanted:
                        pick = t
                        break
            except OSError:
                pass
        pick = pick or (sensors[0] if sensors else None)
        value = read_int(os.path.join(path, f"{pick}_input")) if pick else None
        if value is None:
            continue
        crit = read_int(os.path.join(path, f"{pick}_crit")) or read_int(os.path.join(path, f"{pick}_max")) or 100000
        found[kind] = (value / 1000, crit / 1000)
    return found


def hwmon_extra():
    """The rest of what KDE System Monitor shows: hottest core, laptop CPU sensor, RAM,
    Wi-Fi and ACPI temperatures, fans, battery. [(label, fraction, value text)], only what exists."""
    out = []
    base = "/sys/class/hwmon"
    try:
        hwmons = sorted(os.listdir(base))
    except OSError:
        hwmons = []
    by_name = {}
    for hw in hwmons:
        path = os.path.join(base, hw)
        try:
            with open(os.path.join(path, "name")) as f:
                by_name.setdefault(f.read().strip(), []).append(path)
        except OSError:
            pass

    def label_of(path, t):
        try:
            with open(os.path.join(path, t + "_label")) as f:
                return f.read().strip()
        except OSError:
            return ""

    def inputs(path, prefix):
        return sorted(f[:-6] for f in os.listdir(path) if f.startswith(prefix) and f.endswith("_input"))

    def temp_bar(label, celsius, crit):
        out.append((label, min(1.0, celsius / crit), f"{celsius:.0f}°C"))

    for path in by_name.get("coretemp", []):  # hottest single core
        cores = [read_int(os.path.join(path, f"{t}_input")) for t in inputs(path, "temp") if label_of(path, t).startswith("Core")]
        cores = [v for v in cores if v]
        if cores:
            crit = read_int(os.path.join(path, "temp2_crit")) or 100000
            temp_bar("CORE", max(cores) / 1000, crit / 1000)
    for path in by_name.get("thinkpad", []):  # the laptop's own CPU sensor and fans
        for t in inputs(path, "temp"):
            if label_of(path, t) == "CPU":
                v = read_int(os.path.join(path, f"{t}_input"))
                if v:
                    temp_bar("TPAD", v / 1000, 100)  # the ThinkPad's own CPU sensor
        for fan in inputs(path, "fan"):
            rpm = read_int(os.path.join(path, f"{fan}_input"))
            if rpm is not None:
                top = read_int(os.path.join(path, f"{fan}_max")) or 5000  # ThinkPads report no max; 5000 rpm is full scale
                out.append((fan.upper(), min(1.0, rpm / top), f"{rpm / 1000:.1f}k"))  # rpm in thousands: fits narrow columns
    ram = []
    for path in by_name.get("spd5118", []):  # one per RAM module; show the warmest
        v = read_int(os.path.join(path, "temp1_input"))
        if v:
            ram.append((v, read_int(os.path.join(path, "temp1_crit")) or 85000))
    if ram:
        v, crit = max(ram)
        temp_bar("RAM", v / 1000, crit / 1000)
    for name, label in (("iwlwifi_1", "WIFI"), ("acpitz", "ACPI")):
        for path in by_name.get(name, [])[:1]:
            v = read_int(os.path.join(path, "temp1_input"))
            if v:
                temp_bar(label, v / 1000, (read_int(os.path.join(path, "temp1_crit")) or 100000) / 1000)

    bat = "/sys/class/power_supply/BAT0"
    cap = read_int(os.path.join(bat, "capacity"))
    if cap is not None:
        out.append(("BAT", cap / 100, f"{cap}%"))
        uw = read_int(os.path.join(bat, "power_now"))
        if uw is not None:
            out.append(("PWR", min(1.0, uw / 60e6), f"{uw / 1e6:.1f}W"))  # 60 W full scale
    return out
