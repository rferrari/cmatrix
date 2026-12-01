/*
    glitchfall.c - a fork of cmatrix (https://github.com/abishekvashok/cmatrix)

    Copyright (C) 1999-2017 Chris Allegretta
    Copyright (C) 2017-Present Abishek V Ashok
    Modified 2026 by rferrari: themes, TOML config, setup, adaptive mode

    This file is part of glitchfall, derived from cmatrix.

    glitchfall is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    glitchfall is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with glitchfall. If not, see <http://www.gnu.org/licenses/>.

*/

/* alerts: memory, disk, CPU heat and battery, and the red rain */

#include "glitchfall.h"


#ifdef __linux__
#include <sys/statvfs.h>
int disk_pct(const char *path) {
    struct statvfs v;
    if (!path || statvfs(path, &v) != 0 || v.f_blocks == 0) return -1;
    unsigned long long used = (unsigned long long) (v.f_blocks - v.f_bfree), avail = v.f_bavail;
    return used + avail ? (int) (100 * used / (used + avail)) : -1;
}

int read_first_int(const char *path, long *out) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    int ok = fscanf(f, "%ld", out) == 1;
    fclose(f);
    return ok;
}
#endif

void alert_read(alert_reading_t *r) {
    memset(r, 0, sizeof(*r));
    r->mem = r->disk = r->temp = r->battery = -1;
#ifdef __linux__
    FILE *f = fopen("/proc/meminfo", "r");
    if (f) {
        char line[128];
        long total = 0, avail = -1;
        while (fgets(line, sizeof(line), f)) {
            sscanf(line, "MemTotal: %ld kB", &total);
            sscanf(line, "MemAvailable: %ld kB", &avail);
        }
        fclose(f);
        if (total > 0 && avail >= 0) r->mem = (int) (100 - 100 * avail / total);
    }
    const char *paths[] = {"/", getenv("HOME")};
    for (int i = 0; i < 2; i++) {
        int p = disk_pct(paths[i]);
        if (p > r->disk) { r->disk = p; snprintf(r->disk_at, sizeof(r->disk_at), "%s", i ? "home" : "/"); }
    }
    DIR *d = opendir("/sys/class/hwmon");
    if (d) {
        struct dirent *e;
        while ((e = readdir(d))) {
            char path[PATH_MAX], name[32] = "";
            snprintf(path, sizeof(path), "/sys/class/hwmon/%s/name", e->d_name);
            FILE *nf = fopen(path, "r");
            if (!nf) continue;
            if (!fgets(name, sizeof(name), nf)) name[0] = '\0';
            fclose(nf);
            if (strncmp(name, "coretemp", 8) && strncmp(name, "k10temp", 7) && strncmp(name, "zenpower", 8)) continue;
            for (int t = 1; t <= 64; t++) { /* the hottest sensor of the CPU's chip: the package, or the hottest core */
                long v;
                snprintf(path, sizeof(path), "/sys/class/hwmon/%s/temp%d_input", e->d_name, t);
                if (read_first_int(path, &v) && v / 1000 > r->temp) r->temp = (int) (v / 1000);
            }
        }
        closedir(d);
    }
    d = opendir("/sys/class/power_supply");
    if (d) {
        struct dirent *e;
        while ((e = readdir(d)) && r->battery < 0) {
            char path[PATH_MAX], type[32] = "", status[32] = "";
            long cap;
            snprintf(path, sizeof(path), "/sys/class/power_supply/%s/type", e->d_name);
            FILE *tf = fopen(path, "r");
            if (!tf) continue;
            if (!fgets(type, sizeof(type), tf)) type[0] = '\0';
            fclose(tf);
            if (strncmp(type, "Battery", 7)) continue;
            snprintf(path, sizeof(path), "/sys/class/power_supply/%s/capacity", e->d_name);
            if (!read_first_int(path, &cap)) continue;
            r->battery = (int) cap;
            snprintf(path, sizeof(path), "/sys/class/power_supply/%s/status", e->d_name);
            FILE *sf = fopen(path, "r");
            if (sf) { if (fgets(status, sizeof(status), sf)) r->discharging = !strncmp(status, "Discharging", 11); fclose(sf); }
        }
        closedir(d);
    }
#endif
}

/* Which alerts the reading crosses: bit 0 memory, 1 disk, 2 heat, 3 battery. `held` are the ones already on, which
 * stay on until the value is back under the line by a margin, so a value sitting on the line doesn't flicker. */
int alert_bits(const alert_reading_t *r, int held, char *why, size_t n) {
    int bits = 0;
    why[0] = '\0';
    struct { int on, off; const char *fmt; int value; const char *at; } c[4] = {
        {r->mem >= alert_mem, r->mem < alert_mem - 3, "memory %d%% full", r->mem, NULL},
        {r->disk >= alert_disk, r->disk < alert_disk - 2, "disk %s %d%% full", r->disk, r->disk_at},
        {r->temp >= alert_temp, r->temp < alert_temp - 5, "cpu %d\xc2\xb0" "C", r->temp, NULL},
        {r->battery >= 0 && r->discharging && r->battery <= alert_battery,
         r->battery < 0 || !r->discharging || r->battery > alert_battery + 5, "battery %d%%", r->battery, NULL},
    };
    for (int i = 0; i < 4; i++) {
        if (c[i].value < 0) continue;
        int on = c[i].on || ((held >> i & 1) && !c[i].off);
        if (!on) continue;
        bits |= 1 << i;
        if (!(held >> i & 1) && !why[0]) { /* the first new one names the alert */
            if (c[i].at) snprintf(why, n, c[i].fmt, c[i].at, c[i].value);
            else snprintf(why, n, c[i].fmt, c[i].value);
        }
    }
    return bits;
}

time_t alert_until = 0;
int alert_saved_color = -1;

/* Called every frame; reads every 5 s. Turns the rain red with a line when a new alert fires, puts it back after. */
void alerts_tick(void) {
    static time_t last = 0;
    static int held = 0;
    time_t now = time(NULL);
    if (alerts && now - last >= 5) {
        last = now;
        alert_reading_t r;
        char why[64];
        alert_read(&r);
        int bits = alert_bits(&r, held, why, sizeof(why));
        if (bits & ~held && why[0]) {
            flash_msg(why);
            alert_until = now + 6;
            if (alert_saved_color < 0) alert_saved_color = mcolor;
            mcolor = COLOR_RED;
        }
        held = bits;
    }
    if (alert_saved_color >= 0 && now >= alert_until) {
        if (mcolor == COLOR_RED) mcolor = alert_saved_color; /* unless the theme changed meanwhile */
        alert_saved_color = -1;
    }
}
