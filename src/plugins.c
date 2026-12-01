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

/* plugins: scanning, the rainctl scene table, running one, its bars and canvas */

#include "glitchfall.h"

plugin_run_t pl = { .idx = -1, .pid = -1, .in_fd = -1, .out_fd = -1 };
plugin_t plugins[MAX_PLUGINS];
int num_plugins = 0;

scene_t scenes[MAX_SCENES];
int num_scenes = 0;

void scenes_load(toml_kv_t *t) {
    num_scenes = 0;
    for (; t && num_scenes < MAX_SCENES; t = t->next) {
        if (strncmp(t->k, "scenes.", 7) != 0 || !t->v || t->v->type != TOML_STR) continue;
        scene_t *sc = &scenes[num_scenes];
        memset(sc, 0, sizeof(*sc));
        snprintf(sc->name, sizeof(sc->name), "%s", t->k + 7);
        char buf[128], *save = NULL;
        snprintf(buf, sizeof(buf), "%s", t->v->s);
        char *tok = strtok_r(buf, " ", &save);
        if (!tok || strlen(tok) != 1) continue; /* Needs a one-letter key */
        sc->key = (unsigned char) tok[0];
        tok = strtok_r(NULL, " ", &save);
        snprintf(sc->label, sizeof(sc->label), "%s", tok ? tok : sc->name);
        while ((tok = strtok_r(NULL, " ", &save)) && sc->nwords < MAX_SCENE_WORDS)
            snprintf(sc->words[sc->nwords++], sizeof(sc->words[0]), "%s", tok);
        num_scenes++;
    }
}

const scene_t *scene_by_key(int k) {
    for (int i = 0; i < num_scenes; i++)
        if (scenes[i].key == k) return &scenes[i];
    return NULL;
}

const scene_t *scene_by_word(const char *word) {
    for (int i = 0; i < num_scenes; i++)
        for (int w = 0; w < scenes[i].nwords; w++)
            if (strcmp(scenes[i].words[w], word) == 0) return &scenes[i];
    return NULL;
}

/* Whether buf (what was typed) ends with word, ignoring case */
int ends_with_word(const char *buf, const char *word) {
    size_t n = strlen(buf), k = strlen(word), i;
    if (n < k) return 0;
    for (i = 0; i < k && tolower((unsigned char) buf[n - k + i]) == word[i]; i++) {}
    return i == k;
}


/* Canvas rows, outside pl so they stay in .bss */
char pl_canvas[MAX_ROWS][ROW_BYTES], pl_next_canvas[MAX_ROWS][ROW_BYTES];

#ifndef _WIN32
void plugin_scan_dir(const char *base) {
    DIR *d = opendir(base);
    struct dirent *e;
    if (!d) return;
    while ((e = readdir(d)) && num_plugins < MAX_PLUGINS) {
        if (e->d_name[0] == '.' || e->d_name[0] == '_') continue; /* _template etc. */
        plugin_t *p = &plugins[num_plugins];
        char path[PATH_MAX];
        snprintf(p->dir, sizeof(p->dir), "%s/%s", base, e->d_name);
        snprintf(path, sizeof(path), "%s/run", p->dir);
        if (access(path, X_OK) != 0) continue;
        int dup = 0;
        for (int i = 0; i < num_plugins; i++)
            if (strcmp(plugins[i].name, e->d_name) == 0) dup = 1;
        if (dup) continue; /* The user's copy wins over the bundled one */

        snprintf(path, sizeof(path), "%s/plugin.toml", p->dir);
        toml_kv_t *t = toml_parse(path);
        snprintf(p->name, sizeof(p->name), "%s", toml_get_str(t, "name", e->d_name));
        snprintf(p->desc, sizeof(p->desc), "%s", toml_get_str(t, "description", ""));
        p->progressive = strcmp(toml_get_str(t, "morph", "progressive"), "instant") != 0;
        int k = cmdkey_parse(toml_get_str(t, "key", ""));
        if (strcmp(p->name, "rainctl") == 0) scenes_load(t);
        toml_free(t);

        p->key = 0;
        p->note[0] = '\0';
        if (k > 0 && strchr("?/qRgv0123456789", k)) { /* Built-in commands; scene keys are checked after the scan */
            snprintf(p->note, sizeof(p->note), "key %c is a built-in command", k);
        } else if (k > 0) {
            for (int i = 0; i < num_plugins; i++)
                if (plugins[i].key == k)
                    snprintf(p->note, sizeof(p->note), "key %c already used by %s", k, plugins[i].name);
            if (!p->note[0]) p->key = k;
        }
        num_plugins++;
    }
    closedir(d);
}

/* By name: the list numbers and the 6-0 slots follow this order */
int plugin_cmp(const void *a, const void *b) {
    return strcmp(((const plugin_t *) a)->name, ((const plugin_t *) b)->name);
}

void plugin_scan(void) {
    char base[PATH_MAX];
    const char *home = getenv("HOME");
    if (home) {
        snprintf(base, sizeof(base), "%s/%s/plugins", home, CONFIG_DIR);
        plugin_scan_dir(base);
    }
    ssize_t n = readlink("/proc/self/exe", base, sizeof(base) - 16);
    if (n > 0) {
        base[n] = '\0';
        char *slash = strrchr(base, '/');
        if (slash) {
            strcpy(slash, "/plugins");
            plugin_scan_dir(base);
        }
    }
    /* A scene's letter belongs to the scene; rainctl may share one (its own key opens its first scene) */
    for (int i = 0; i < num_plugins; i++)
        if (plugins[i].key && strcmp(plugins[i].name, "rainctl") != 0 && scene_by_key(plugins[i].key)) {
            snprintf(plugins[i].note, sizeof(plugins[i].note), "key %c opens a rainctl scene", plugins[i].key);
            plugins[i].key = 0;
        }
    qsort(plugins, num_plugins, sizeof(plugins[0]), plugin_cmp);
}

void plugin_send(const char *fmt, ...) {
    char line[256];
    va_list ap;
    if (pl.in_fd < 0) return;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (n > 0 && write(pl.in_fd, line, n < (int) sizeof(line) ? n : (int) sizeof(line) - 1) < 0) {
        /* Plugin gone; the next read sees EOF */
    }
}

void plugin_stop(void) {
    if (pl.idx < 0) return;
    plugin_send("quit\n");
    if (pl.in_fd >= 0) close(pl.in_fd);
    if (pl.out_fd >= 0) close(pl.out_fd);
    if (pl.pid > 0) {
        kill(pl.pid, SIGTERM);
        int waited = 0;
        while (waitpid(pl.pid, NULL, WNOHANG) == 0) {
            if (++waited > 20) { kill(pl.pid, SIGKILL); waitpid(pl.pid, NULL, 0); break; }
            napms(10);
        }
    }
    pl.idx = -1;
    pl.pid = -1;
    pl.in_fd = pl.out_fd = -1;
    clear();
    if (cycle_theme && !quitting) theme_next();
}

void plugin_start(int idx) {
    int to[2], from[2];
    char log[PATH_MAX];
    const char *home = getenv("HOME");

    plugin_stop();
    if (pipe(to) != 0) return;
    if (pipe(from) != 0) { close(to[0]); close(to[1]); return; }
    snprintf(log, sizeof(log), "%s/%s/plugin-%s.log", home ? home : "/tmp", CONFIG_DIR, plugins[idx].name);
    config_mkdir();

    pid_t pid = fork();
    if (pid < 0) return;
    if (pid == 0) {
        dup2(to[0], STDIN_FILENO);
        dup2(from[1], STDOUT_FILENO);
        int err = open(log, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (err >= 0) dup2(err, STDERR_FILENO);
        close(to[0]); close(to[1]); close(from[0]); close(from[1]);
        if (chdir(plugins[idx].dir) != 0) _exit(127);
        char num[16];
        snprintf(num, sizeof(num), "%d", LINES); setenv("GLITCHFALL_ROWS", num, 1);
        snprintf(num, sizeof(num), "%d", COLS); setenv("GLITCHFALL_COLS", num, 1);
        setenv("GLITCHFALL_THEME", theme_name ? theme_name : "matrix", 1);
        char self_exe[PATH_MAX];
        ssize_t sn = readlink("/proc/self/exe", self_exe, sizeof(self_exe) - 1);
        if (sn > 0) { self_exe[sn] = '\0'; setenv("GLITCHFALL_EXE", self_exe, 1); } /* props asks it for --themes */
        execl("./run", "run", (char *) NULL);
        _exit(127);
    }
    close(to[0]);
    close(from[1]);
    fcntl(from[0], F_SETFL, O_NONBLOCK);
    fcntl(to[1], F_SETFL, O_NONBLOCK); /* A plugin that never reads stdin can't block us */
    signal(SIGPIPE, SIG_IGN);

    memset(&pl, 0, sizeof(pl));
    pl.idx = idx;
    pl.pid = pid;
    pl.in_fd = to[1];
    pl.out_fd = from[0];
    snprintf(pl.title, sizeof(pl.title), "%s", plugins[idx].name);
    pl.rows = LINES;
    pl.cols = COLS;
    plugin_send("size %d %d\ntheme %s\n", LINES, COLS, theme_name ? theme_name : "matrix");
    clear();
}

/* Handle one protocol line from the plugin */
/* Re-read the config file and apply it; quiet when a plugin asked for it */
void config_reload(int quiet) {
    cmatrix_config_t config = {0};
    config.adaptive = 1;
    config.alerts = 1; config.alert_mem = 95; config.alert_disk = 90; config.alert_temp = 90; config.alert_battery = 15;
    config.command_key = command_key;
    if (config_load(&config)) {
        config_apply(&config);
        charset_init(); /* classic may have changed */
        if (!quiet) flash_msg("config reloaded");
    } else {
        flash_msg("config reload failed");
    }
}

void plugin_line(char *line) {
    char *arg = strchr(line, ' ');
    if (arg) *arg++ = '\0'; else arg = line + strlen(line);

    if (strcmp(line, "title") == 0) {
        snprintf(pl.title, sizeof(pl.title), "%s", arg);
    } else if (strcmp(line, "bar") == 0 && pl.next_nbars < MAX_BARS) {
        plugin_bar_t *b = &pl.next_bars[pl.next_nbars];
        char label[16] = "", unit[24] = "";
        double value = 0, max = 0;
        if (sscanf(arg, "%15s %lf %lf %23[^\n]", label, &value, &max, unit) >= 3) {
            snprintf(b->label, sizeof(b->label), "%s", label);
            snprintf(b->unit, sizeof(b->unit), "%s", unit);
            b->value = value;
            b->max = max;
            pl.next_nbars++;
        }
    } else if (strcmp(line, "text") == 0 && pl.next_ntext < MAX_TEXT) {
        snprintf(pl.next_text[pl.next_ntext++], sizeof(pl.text[0]), "%s", arg);
    } else if (strcmp(line, "row") == 0 && pl.next_ncanvas < MAX_ROWS) {
        snprintf(pl_next_canvas[pl.next_ncanvas++], ROW_BYTES, "%s", arg);
    } else if (strcmp(line, "msg") == 0) {
        flash_msg(arg);
    } else if (strcmp(line, "reload") == 0) {
        config_reload(1); /* The plugin changed the config file */
    } else if (strcmp(line, "end") == 0) {
        for (int i = 0; i < pl.next_nbars; i++) {
            int keep = i < pl.nbars && strcmp(pl.bars[i].label, pl.next_bars[i].label) == 0;
            pl.next_bars[i].shown = keep ? pl.bars[i].shown : 0;
            if (!plugins[pl.idx].progressive) pl.next_bars[i].shown = pl.next_bars[i].value;
        }
        memcpy(pl.bars, pl.next_bars, sizeof(pl.bars));
        memcpy(pl.text, pl.next_text, sizeof(pl.text));
        if (pl.next_ncanvas && !pl.ncanvas) clear(); /* Drop the bars screen; rain skips odd columns */
        memcpy(pl_canvas, pl_next_canvas, pl.next_ncanvas * sizeof(pl_canvas[0]));
        pl.nbars = pl.next_nbars;
        pl.ntext = pl.next_ntext;
        pl.ncanvas = pl.next_ncanvas;
        pl.next_nbars = pl.next_ntext = pl.next_ncanvas = 0;
    }
}

/* Forward a keypress to the running plugin */
void plugin_send_key(int k) {
    if (k == ' ') plugin_send("key space\n");
    else if (k == '\t') plugin_send("key tab\n");
    else if (k > ' ' && k < 127) plugin_send("key %c\n", k);
}

/* ctrl+g h/k/u/l/m/n/f/t (and typing aqua, fish or pioneer): open rainctl if it isn't running, then show one of its scenes */
void rainctl_scene(const char *scene) {
    for (int i = 0; i < num_plugins; i++)
        if (strcmp(plugins[i].name, "rainctl") == 0) {
            if (pl.idx != i) plugin_start(i);
            plugin_send("scene %s\n", scene);
            return;
        }
    flash_msg("rainctl plugin not found");
}

/* Read whatever the plugin has written; stop it if it exited */
void plugin_poll(void) {
    if (pl.idx < 0) return;
    if (pl.rows != LINES || pl.cols != COLS) {
        pl.rows = LINES;
        pl.cols = COLS;
        plugin_send("size %d %d\n", LINES, COLS);
    }
    for (;;) {
        ssize_t n = read(pl.out_fd, pl.buf + pl.len, sizeof(pl.buf) - 1 - pl.len);
        if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
            char text[128];
            snprintf(text, sizeof(text), "%s exited, see ~/%s/plugin-%s.log",
                     plugins[pl.idx].name, CONFIG_DIR, plugins[pl.idx].name);
            plugin_stop();
            flash_msg(text);
            return;
        }
        if (n < 0) break;
        pl.len += n;
        pl.buf[pl.len] = '\0';
        char *start = pl.buf, *nl;
        while ((nl = strchr(start, '\n'))) {
            *nl = '\0';
            plugin_line(start);
            start = nl + 1;
        }
        pl.len = strlen(start);
        memmove(pl.buf, start, pl.len + 1);
        if (pl.len == sizeof(pl.buf) - 1) pl.len = 0; /* Overlong line, drop it */
    }
}
#else
void plugin_scan(void) {}
void plugin_stop(void) {}
void plugin_start(int idx) { (void) idx; flash_msg("plugins need a POSIX system"); }
void plugin_poll(void) {}
void plugin_send_key(int k) { (void) k; }
void rainctl_scene(const char *scene) { (void) scene; flash_msg("plugins need a POSIX system"); }
#endif

/* Enter while a plugin is open: its letters went to the plugin, so look at the last word typed. A scene's words (from
 * rainctl's plugin.toml, e.g. aqua, fish, pioneer) open that scene; stop, start, rain and clear close the plugin, back to
 * the rain (adam: typing them in a scene did nothing). */
void plugin_word(const char *buf) {
    static const char *const words[] = {"stop", "start", "rain", "clear"};
    for (int i = 0; i < num_scenes; i++)
        for (int w = 0; w < scenes[i].nwords; w++)
            if (ends_with_word(buf, scenes[i].words[w])) {
                rainctl_scene(scenes[i].name);
                return;
            }
    for (size_t w = 0; w < sizeof(words) / sizeof(words[0]); w++)
        if (ends_with_word(buf, words[w])) {
            plugin_stop();
            if (w == 3) clear_screen = 1;
            return;
        }
}

/* One glyph of the active character set, stable for a few frames per cell */
void put_glyph(int x, int y, unsigned frame) {
    unsigned h = (unsigned) x * 73856093u ^ (unsigned) y * 19349663u;
    h ^= ((frame + h % 16) / 16) * 83492791u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    wchar_t c[2] = { classic == 2 ? "0123456789ABCDEF"[h % 16] : (wchar_t) (randmin + h % randnum), 0 };
    if (lambda) c[0] = L'λ'; /* Match the rain of lambda themes */
    mvaddwstr(y, x, c);
}

void put_centered(int y, int x0, int w, const char *text) {
    int bytes = strlen(text);
    int len = (int) mbstowcs(NULL, text, 0); /* Screen columns, for UTF-8 like "°C" */
    if (len < 0) len = bytes;
    if (len > w) { len = w; bytes = w; }
    mvaddnstr(y, x0 + (w - len) / 2, text, bytes);
}

/* Bars mode: the plugin's bars drawn with rain glyphs in place of the rain */
void plugin_draw(void) {
    static unsigned frame = 0;
    static const int rainbow_colors[] = {COLOR_GREEN, COLOR_CYAN, COLOR_MAGENTA, COLOR_YELLOW, COLOR_BLUE, COLOR_RED};
    frame++;
    erase();

    attron(COLOR_PAIR(mcolor) | A_BOLD);
    put_centered(0, 0, COLS, pl.title);
    attroff(COLOR_PAIR(mcolor) | A_BOLD);

    int ntext = pl.ntext;
    int top = 2, bottom = LINES - 3 - ntext;
    if (bottom - top < 4) { ntext = 0; bottom = LINES - 3; top = 1; } /* Small terminal: bars first */
    int height = bottom - top + 1;
    if (pl.nbars == 0 || height < 1) {
        if (pl.ntext) { /* Text only: show it instead of the placeholder */
            attron(COLOR_PAIR(mcolor));
            for (int i = 0; i < pl.ntext; i++)
                put_centered(LINES / 2 - pl.ntext / 2 + i, 0, COLS, pl.text[i]);
            attroff(COLOR_PAIR(mcolor));
            return;
        }
        put_centered(LINES / 2, 0, COLS, "waiting for data...");
        return;
    }

    int colw = COLS / pl.nbars;
    int bw = colw - 2 > 10 ? 10 : (colw - 2 < 1 ? 1 : colw - 2);
    for (int b = 0; b < pl.nbars; b++) {
        plugin_bar_t *bar = &pl.bars[b];
        int x0 = b * colw + (colw - bw) / 2;
        int color = rainbow ? rainbow_colors[b % 6] : mcolor;
        int valid = bar->max > 0 && bar->value >= 0;
        double target = valid ? (bar->value > bar->max ? bar->max : bar->value) : 0;

        /* Progressive: move one row per frame toward the target */
        double step = valid ? bar->max / height : 0;
        if (bar->shown < target) bar->shown = bar->shown + step > target ? target : bar->shown + step;
        else if (bar->shown > target) bar->shown = bar->shown - step < target ? target : bar->shown - step;

        int filled = valid ? (int) (bar->shown / bar->max * height + 0.5) : 0;
        int growing = bar->shown < target;
        for (int r = 0; r < filled; r++) {
            int head = growing && r == filled - 1;
            attron(COLOR_PAIR(head ? COLOR_WHITE : color));
            if (head || bold == 2 || (bold == 1 && r % 2 == 0)) attron(A_BOLD);
            for (int x = 0; x < bw; x++)
                put_glyph(x0 + x, bottom - r, frame);
            attroff(COLOR_PAIR(head ? COLOR_WHITE : color) | A_BOLD);
        }

        char value[48];
        if (!valid) snprintf(value, sizeof(value), "%s", bar->unit[0] ? bar->unit : "n/a");
        else if (strcmp(bar->unit, "%") == 0) snprintf(value, sizeof(value), "%.0f%%", bar->value);
        else if (strcmp(bar->unit, "°C") == 0) snprintf(value, sizeof(value), "%.0f°C", bar->value);
        else {
            /* Shorten to fit the column: 38.7/62.2 GiB, then 39/62 GiB, then 62% */
            snprintf(value, sizeof(value), "%.1f/%.1f %s", bar->value, bar->max, bar->unit);
            if ((int) mbstowcs(NULL, value, 0) > colw - 1)
                snprintf(value, sizeof(value), "%.0f/%.0f%s", bar->value, bar->max, bar->unit);
            if ((int) mbstowcs(NULL, value, 0) > colw - 1)
                snprintf(value, sizeof(value), "%.0f%%", bar->value / bar->max * 100);
        }
        attron(COLOR_PAIR(color) | A_BOLD);
        put_centered(bottom + 1, b * colw, colw, bar->label);
        attroff(A_BOLD);
        put_centered(bottom + 2, b * colw, colw, value);
        attroff(COLOR_PAIR(color));
    }
    attron(COLOR_PAIR(mcolor));
    for (int i = 0; i < ntext; i++)
        put_centered(LINES - ntext + i, 0, COLS, pl.text[i]);
    attroff(COLOR_PAIR(mcolor));
}

/* Canvas mode: the plugin's rows drawn over the rain. A space lets the rain
 * show through and U+00A0 is an opaque blank. ^r ^g ^y ^b ^m ^c ^w ^o pick a
 * color (uppercase for bold, o is orange), ^t goes back to the theme color, ^^ is a ^. */
void plugin_overlay(void) {
    static unsigned char *drawn = NULL; /* Cells covered last frame */
    static int dl = 0, dc = 0;
    static wchar_t w[ROW_BYTES];

    if (dl != LINES || dc != COLS) {
        free(drawn);
        drawn = calloc((size_t) LINES * COLS, 1);
        dl = LINES;
        dc = COLS;
    }
    if (!drawn) return;
    for (int y = 0; y < LINES; y++) {
        size_t n = y < pl.ncanvas ? mbstowcs(w, pl_canvas[y], ROW_BYTES - 1) : 0;
        if (n == (size_t) -1) n = 0;
        w[n] = 0;
        int x = 0, color = mcolor, attr = 0;
        for (wchar_t *c = w; *c && x < COLS; c++) {
            if (*c == L'^' && c[1] && c[1] != L'^') {
                const char *codes = "rgybmcwto", *hit = strchr(codes, towlower(*++c));
                static const int pal[] = {COLOR_RED, COLOR_GREEN, COLOR_YELLOW, COLOR_BLUE,
                                          COLOR_MAGENTA, COLOR_CYAN, COLOR_WHITE, -1, PAIR_ORANGE};
                if (hit && *c < 128) {
                    color = pal[hit - codes] < 0 ? mcolor : pal[hit - codes];
                    attr = iswupper(*c) ? A_BOLD : 0;
                }
                continue;
            }
            if (*c == L'^' && c[1] == L'^') c++; /* ^^ */
            unsigned char *d = &drawn[y * COLS + x];
            if (*c == L' ') {
                /* The rain only repaints even columns, so blank odd ones we covered */
                if (*d && (x & 1)) mvaddch(y, x, ' ');
                *d = 0;
            } else {
                wchar_t s[2] = { *c == 0xA0 ? L' ' : *c, 0 };
                attron(COLOR_PAIR(color) | attr);
                mvaddwstr(y, x, s);
                attroff(COLOR_PAIR(color) | attr);
                *d = 1;
            }
            x++;
        }
        for (; x < COLS; x++) {
            unsigned char *d = &drawn[y * COLS + x];
            if (*d && (x & 1)) mvaddch(y, x, ' ');
            *d = 0;
        }
    }
}
