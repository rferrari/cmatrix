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

/* themes, adaptive mode and the pulse theme */

#include "glitchfall.h"

const cmatrix_theme_t themes[] = {
    {"matrix", "Green katakana, the film look", COLOR_GREEN, 0, 1, 0, 0, 14, 70},
    {"hacker", "Bold green hex dump", COLOR_GREEN, 1, 2, 0, 0, 12, 80},
    {"neon", "Cyan/pink rainbow + lambda", COLOR_CYAN, 1, 0, 1, 1, 12, 80},
    {"retro", "Amber monochrome, slow", COLOR_YELLOW, 0, 0, 0, 0, 20, 60},
    {"ghost", "White, subtle", COLOR_WHITE, 0, 0, 0, 0, 20, 35},
    {"fire", "Red, dense", COLOR_RED, 1, 0, 0, 0, 12, 100},
    {"ice", "Blue/white + lambda, sparse", COLOR_BLUE, 0, 0, 0, 1, 16, 50},
    {"snow", "White crystalline, gentle", COLOR_WHITE, 0, 0, 0, 1, 22, 30},
    /* Keep pulse, cycle and custom last: theme_next() cycles through the rows before them */
    {"pulse", "Follows system load", COLOR_WHITE, 0, 0, 0, 0, 20, 35},
    {"cycle", "New theme after each plugin", COLOR_GREEN, 0, 1, 0, 0, 14, 70},
    {"custom", "User-defined", -1, -1, -1, -1, -1, -1, -1}
};
const size_t num_themes = sizeof(themes) / sizeof(themes[0]);

/* Adaptive mode: system load, sampled at most once a second (Linux /proc only) */
double load_cpu = 0.0;   /* Smoothed busy fraction of all CPUs, 0..1 */
double load_avail = 1.0; /* MemAvailable / MemTotal, 0..1 */

/* Returns 1 when a new sample was taken */
int load_sample(void) {
#ifdef __linux__
    static unsigned long long prev_idle = 0, prev_total = 0;
    static time_t last = 0;
    time_t now = time(NULL);
    if ((!adaptive && !pulse_theme) || now == last) return 0;
    last = now;

    FILE *f = fopen("/proc/stat", "r");
    if (f) {
        unsigned long long v[8] = {0};
        if (fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu %llu",
                   &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]) >= 4) {
            unsigned long long idle = v[3] + v[4], total = 0;
            for (int k = 0; k < 8; k++) total += v[k];
            if (prev_total && total > prev_total) {
                double busy = 1.0 - (double) (idle - prev_idle) / (total - prev_total);
                load_cpu = 0.7 * load_cpu + 0.3 * busy;
            }
            prev_idle = idle;
            prev_total = total;
        }
        fclose(f);
    }

    f = fopen("/proc/meminfo", "r");
    if (f) {
        char line[128];
        long mem_total = 0, mem_avail = -1;
        while (fgets(line, sizeof(line), f)) {
            sscanf(line, "MemTotal: %ld kB", &mem_total);
            sscanf(line, "MemAvailable: %ld kB", &mem_avail);
        }
        fclose(f);
        if (mem_total > 0 && mem_avail >= 0) load_avail = (double) mem_avail / mem_total;
    }
#endif
#ifdef ADAPT_FAKE_AVAIL
    load_avail = ADAPT_FAKE_AVAIL;
#endif
#ifdef ADAPT_FAKE_CPU
    load_cpu = ADAPT_FAKE_CPU;
#endif
#ifdef __linux__
    return 1;
#else
    return 0;
#endif
}

/* Frame delay multiplier: 1 while CPU busy <= 10%, rising to 4 at 100% */
double load_cpu_factor(void) {
    if (!adaptive || load_cpu <= 0.10) return 1.0;
    return 1.0 + 3.0 * (load_cpu - 0.10) / 0.90;
}

/* Share of new streams allowed: 1 while >= 25% RAM available, down to 0.3 at <= 5% */
int load_spawn_ok(void) {
    double density = theme_density;
    if (adaptive && load_avail < 0.25)
        density *= load_avail <= 0.05 ? 0.3 : 0.3 + 0.7 * (load_avail - 0.05) / 0.20;
    return rand() % 1000 < (int) (density * 1000);
}

int theme_index(const char *name) {
    for (int i = 0; i < NUM_THEMES; i++)
        if (strcmp(themes[i].name, name) == 0) return i;
    return 0;
}

/* Switch the rain to a preset at runtime. reset restarts the rain at once;
 * without it the old streams finish in their old characters. */
void theme_apply(int idx, int reset) {
    const cmatrix_theme_t *th = &themes[idx];
    update = th->update_delay;
    mcolor = th->color;
    bold = th->bold;
    classic = th->classic;
    rainbow = th->rainbow;
    lambda = th->lambda;
    theme_density = th->density / 100.0;
    charset_init();
    if (reset) var_init();
}

/* cycle theme: switch the rain to the next preset theme */
void theme_next(void) {
    int presets = NUM_THEMES - 3; /* Everything before pulse, cycle and custom */
    char text[48];

    cycle_idx = (cycle_idx + 1) % presets;
    theme_apply(cycle_idx, 1);
    snprintf(text, sizeof(text), "theme: %s", themes[cycle_idx].name);
    flash_msg(text);
}

/* Previous theme */
void theme_prev(void) {
    int presets = NUM_THEMES - 3;
    char text[48];

    cycle_idx = (cycle_idx - 1 + presets) % presets;
    theme_apply(cycle_idx, 1);
    snprintf(text, sizeof(text), "theme: %s", themes[cycle_idx].name);
    flash_msg(text);
}

/* pulse theme: pick a look from system load, called after each load sample.
 * A new band must hold for 3 samples (about 3 s) before the look changes. */
void pulse_update(void) {
    static const struct { const char *theme; int delay, density; } bands[] = {
        {"ghost", 20, 35},  /* Idle: CPU under 10% */
        {"matrix", 14, 70}, /* Light: 10-40% */
        {"fire", 12, 100},  /* Busy: 40-75% */
        {"ice", 25, 25},    /* Freezing: over 75%, or under 10% RAM free */
    };
    static int band = -1, candidate = -1, held = 0;
    int b = load_cpu > 0.75 || load_avail < 0.10 ? 3 : load_cpu > 0.40 ? 2 : load_cpu > 0.10 ? 1 : 0;

    if (b == band) { held = 0; return; }
    if (b != candidate) { candidate = b; held = 0; }
    if (++held < 3 && band >= 0) return;
    band = b;
    held = 0;
    theme_apply(theme_index(bands[b].theme), 0);
    update = bands[b].delay;
    theme_density = bands[b].density / 100.0;
}
