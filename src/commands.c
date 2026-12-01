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

/* the command key: its keys, the help box, the plugin list, flash messages, the keypad overlay */

#include "glitchfall.h"

char flash_text[128];
time_t flash_until = 0;
int picker_open = 0;

/* Keypad overlay: shows recent keypresses in QWERTY layout */
char keypad_buf[32];
int keypad_len = 0;
time_t keypad_until = 0;

void flash_msg(const char *text) {
    snprintf(flash_text, sizeof(flash_text), " %s ", text);
    flash_until = time(NULL) + 4;
}

void plugin_toggle(int idx) {
    if (pl.idx == idx) plugin_stop();
    else plugin_start(idx);
}

/* Help box. Every line stays under 64 characters: the box is erased from a 64-character copy of its lines, and a
 * longer line left a piece of the border behind. Fits the 10-row band: 6 lines plus the frame. */
int command_help(const char **lines, char store[][64], int max) {
    int roomy = LINES >= 14; /* Small terminal: no blank spacer lines */
    int n = 0;
    if (n < max) lines[n++] = " glitchfall: the command key, then";
    if (roomy && n < max) lines[n++] = "";

    /* rainctl's scenes, from its plugin.toml, wrapped under one label */
    char line[64], item[48];
    snprintf(line, sizeof(line), " scenes  ");
    for (int i = 0; i < num_scenes && n < max - 1; i++) {
        snprintf(item, sizeof(item), "%c %s", scenes[i].key, scenes[i].label);
        if (strlen(line) + 2 + strlen(item) > 50) {
            snprintf(store[n], 64, "%s", line);
            lines[n] = store[n];
            n++;
            snprintf(line, sizeof(line), "         ");
        }
        size_t used = strlen(line);
        snprintf(line + used, sizeof(line) - used, "%s%s", line[used - 1] == ' ' ? " " : "  ", item);
    }
    if (num_scenes && n < max) {
        snprintf(store[n], 64, "%s", line);
        lines[n] = store[n];
        n++;
    }
    if (n < max) lines[n++] = " rain     1 prev  2 next  3 density  4 adaptive  v speed";

    /* Plugins with their own key, wrapped under one label (rainctl's key is the scenes line's k) */
    snprintf(line, sizeof(line), " plugins ");
    for (int i = 0; i <= num_plugins && n < max - 1; i++) {
        if (i < num_plugins && (!plugins[i].key || strcmp(plugins[i].name, "rainctl") == 0)) continue;
        if (i < num_plugins) snprintf(item, sizeof(item), "%c %s", plugins[i].key, plugins[i].name);
        else snprintf(item, sizeof(item), "/ list  6-0 slots");
        if (strlen(line) + 1 + strlen(item) > 60) {
            snprintf(store[n], 64, "%s", line);
            lines[n] = store[n];
            n++;
            snprintf(line, sizeof(line), "         ");
        }
        size_t used = strlen(line);
        snprintf(line + used, sizeof(line) - used, "%s%s", line[used - 1] == ' ' ? " " : "  ", item);
    }
    if (n < max) {
        snprintf(store[n], 64, "%s", line);
        lines[n] = store[n];
        n++;
    }
    for (int i = 0; i < num_plugins && n < max; i++)  /* Plugins without a usable key, and why */
        if (!plugins[i].key) {
            snprintf(store[n], 64, " -        %.20s (%.30s)", plugins[i].name, plugins[i].note);
            lines[n] = store[n];
            n++;
        }
    if (roomy && n < max) lines[n++] = "";
    if (n < max) lines[n++] = " ? help  R reload  q quit  g/Esc back";
    return n;
}

/* Plugin list: numbered, pick by number or by the plugin's key */
int picker_lines(const char **lines, char store[][64], int max) {
    int n = 0;
    lines[n++] = " plugins ";
    lines[n++] = "";
    if (!num_plugins) lines[n++] = " none installed, see docs/PLUGINS.md";
    for (int i = 0; i < num_plugins && n < max; i++) {
        snprintf(store[n], 64, " %d%s%c  %s%s", i + 1, plugins[i].key ? "/" : "  ",
                 plugins[i].key ? plugins[i].key : ' ', plugins[i].name, pl.idx == i ? " (running)" : "");
        lines[n] = store[n];
        n++;
    }
    return n;
}

/* ctrl+g 2 and 3: step through a few speeds and densities, until the next theme change */
void speed_next(void) {
    static const int delays[] = {6, 10, 14, 20, 30}; /* x10 ms per frame */
    int n = sizeof(delays) / sizeof(delays[0]), i = 0;
    char text[32];
    while (i < n && delays[i] <= update) i++;
    update = delays[i % n];
    snprintf(text, sizeof(text), "speed: %d0 ms/frame", update);
    flash_msg(text);
}

void density_next(void) {
    static const int steps[] = {35, 50, 70, 100}; /* Percent of columns */
    int n = sizeof(steps) / sizeof(steps[0]), i = 0;
    char text[32];
    while (i < n && steps[i] <= (int) (theme_density * 100 + 0.5)) i++;
    theme_density = steps[i % n] / 100.0;
    snprintf(text, sizeof(text), "density: %d%%", steps[i % n]);
    flash_msg(text);
}

/* The second key after the command key. Left of the keyboard (1-5) is the
 * system, the right hand (6-0 slots and letters) is plugins. */
void command_run(int k) {
    keypad_len = 0;  /* Clear keypad overlay on any command key action */
    switch (k) {
    case '?':
        help_until = time(NULL) + 6;
        return;
    case '/':
        picker_open = 1;
        return;
    case 'q':
        if (lock != 1)
            finish();
        return;
    case 27:
    case 'g': /* ctrl+g g: back to the rain, like Esc (adam) */
        plugin_stop();
        return;
    case '1':
        theme_prev();
        return;
    case '2':
        theme_next();
        return;
    case '3':
        density_next();
        return;
    case '4':
        adaptive = !adaptive;
        flash_msg(adaptive ? "adaptive: on" : "adaptive: off");
        return;
    case 'R':
        config_reload(0);
        return;
    case '5':
        config_reload(0);
        return;
    case 'v':
        speed_next();
        return;
    case '6': case '7': case '8': case '9': case '0': {
        int slot = k == '0' ? 4 : k - '6'; /* Plugins 1-5 in the list */
        if (slot < num_plugins) plugin_toggle(slot);
        else flash_msg("no plugin in that slot");
        return;
    }
    /* rainctl scenes: letters only, digits never switch scenes */
    }
    const scene_t *sc = scene_by_key(k); /* rainctl's scenes, from its plugin.toml */
    if (sc) {
        rainctl_scene(sc->name);
        return;
    }
    for (int i = 0; i < num_plugins; i++)
        if (plugins[i].key == k) {
            plugin_toggle(i);
            return;
        }
}

/* A key pressed while the plugin list is open */
void picker_key(int k) {
    picker_open = 0;
    if (k >= '1' && k <= '9' && k - '1' < num_plugins) { plugin_toggle(k - '1'); return; }
    for (int i = 0; i < num_plugins; i++)
        if (plugins[i].key == k) { plugin_toggle(i); return; }
}

/* Draw (or erase) a box of lines centered on the screen, in the theme color */
void draw_box(const char **lines, int n, int erase) {
    int w = 0;
    for (int i = 0; i < n; i++)
        if ((int) strlen(lines[i]) > w) w = strlen(lines[i]);
    w += 2;
    int top = (LINES - n - 2) / 2, left = (COLS - w - 2) / 2;
    if (top < 0) top = 0;
    if (left < 0) left = 0;
    if (!erase) attron(COLOR_PAIR(mcolor) | A_BOLD);
    for (int i = 0; i < n + 2; i++) {
        move(top + i, left);
        for (int x = 0; x < w + 2; x++) {
            int edge_y = (i == 0 || i == n + 1), edge_x = (x == 0 || x == w + 1);
            char c = ' ';
            if (!erase && edge_y) c = edge_x ? '+' : '-';
            else if (!erase && edge_x) c = '|';
            else if (!erase && x >= 2 && x - 2 < (int) strlen(lines[i - 1])) c = lines[i - 1][x - 2];
            addch(c);
        }
    }
    if (!erase) attroff(COLOR_PAIR(mcolor) | A_BOLD);
}

/* After an Esc: a terminal sends an arrow key as Esc [ A (or Esc O A). Returns the vim letter plugins use for it
 * (j up, k down, l right, h left), 0 for a lone Esc, or -1 for another escape sequence, which is dropped. Before
 * this, an arrow in props closed it. */
int esc_sequence(void) {
    int c = wgetch(stdscr);
    if (c == ERR) return 0;
    if (c != '[' && c != 'O') {
        ungetch(c);
        return 0;
    }
    int last;
    do last = wgetch(stdscr);
    while (last != ERR && !((last >= 'A' && last <= 'Z') || (last >= 'a' && last <= 'z') || last == '~'));
    switch (last) {
    case 'A': return 'j'; /* j is up and k down, like herdr (adam) */
    case 'B': return 'k';
    case 'C': return 'l';
    case 'D': return 'h';
    }
    return -1;
}

/* Command key indicator and help box, drawn on top of the rain each frame */
void command_draw(void) {
    static int pending_shown = 0, help_shown = 0;
    time_t now = time(NULL);
    char name[16], hint[48];

    if (cmd_pending && now - cmd_since >= 2) cmd_pending = 0;
    snprintf(hint, sizeof(hint), " %s: ? for help ", cmdkey_name(command_key, name, sizeof(name)));
    if (cmd_pending || pending_shown) {
        move(LINES - 1, COLS - (int) strlen(hint));
        if (cmd_pending) attron(A_REVERSE | COLOR_PAIR(mcolor));
        for (const char *c = hint; *c; c++) addch(cmd_pending ? *c : ' ');
        if (cmd_pending) attroff(A_REVERSE | COLOR_PAIR(mcolor));
        pending_shown = cmd_pending;
    }

    const char *lines[MAX_PLUGINS + 12];
    char store[MAX_PLUGINS + 12][64];
    static int box_n = 0;
    static const char *box_lines[MAX_PLUGINS + 12];
    static char box_store[MAX_PLUGINS + 12][64];

    /* Erase last frame's box (help, plugin list or flash) before drawing the next */
    if (help_shown && box_n) draw_box(box_lines, box_n, 1);
    help_shown = 0;
    int n = 0;
    if (picker_open) n = picker_lines(lines, store, MAX_PLUGINS + 12);
    else if (now < help_until) n = command_help(lines, store, MAX_PLUGINS + 12);
    else if (now < flash_until) { lines[0] = flash_text; n = 1; }
    if (n) {
        draw_box(lines, n, 0);
        for (int i = 0; i < n; i++) {
            snprintf(box_store[i], 64, "%s", lines[i]);
            box_lines[i] = box_store[i];
        }
        box_n = n;
        help_shown = 1;
    }

    /* Keypad overlay: show typed keys spread across screen in QWERTY positions */
    if (keypad_len > 0 && now < keypad_until) {
        static const struct { char key; int row_pct; int col_pct; } key_pos[] = {
            /* Row 1: number row (skip numbers, start from q) */
            {'q', 15, 5},  {'w', 15, 13}, {'e', 15, 21}, {'r', 15, 29}, {'t', 15, 37},
            {'y', 15, 45}, {'u', 15, 53}, {'i', 15, 61}, {'o', 15, 69}, {'p', 15, 77},
            /* Row 2: home row */
            {'a', 35, 8},  {'s', 35, 16}, {'d', 35, 24}, {'f', 35, 32}, {'g', 35, 40},
            {'h', 35, 48}, {'j', 35, 56}, {'k', 35, 64}, {'l', 35, 72}, {';', 35, 80},
            /* Row 3: bottom row */
            {'z', 55, 10}, {'x', 55, 18}, {'c', 55, 26}, {'v', 55, 34}, {'b', 55, 42},
            {'n', 55, 50}, {'m', 55, 58}, {',', 55, 66}, {'.', 55, 74}, {'/', 55, 82},
        };
        for (size_t i = 0; i < sizeof(key_pos)/sizeof(key_pos[0]); i++) {
            int r = (LINES * key_pos[i].row_pct) / 100;
            int c = (COLS * key_pos[i].col_pct) / 100;
            if (r < 1 || r >= LINES - 1 || c < 1 || c >= COLS - 1) continue;
            int typed = 0;
            for (int k = 0; k < keypad_len; k++) {
                if (tolower(keypad_buf[k]) == tolower(key_pos[i].key)) {
                    typed = 1;
                    break;
                }
            }
            move(r, c);
            if (typed) attron(A_REVERSE | COLOR_PAIR(mcolor) | A_BOLD);
            addch(key_pos[i].key);
            if (typed) attroff(A_REVERSE | COLOR_PAIR(mcolor) | A_BOLD);
        }
    }
}

/* One key from the main loop: the screensaver, the plugin list, the command key and its second key, Esc and the
 * arrows, keys for an open plugin, Enter after a typed word, the keypad overlay, and the rain's own single keys. */
void handle_key(int keypress) {
        if (screensaver == 1) {
    #ifdef USE_TIOCSTI
            char *str = malloc(0);
            size_t str_len = 0;
            do {
                str = realloc(str, str_len + 1);
                str[str_len++] = keypress;
            } while ((keypress = wgetch(stdscr)) != ERR);
            size_t i;
            for (i = 0; i < str_len; i++)
                ioctl(STDIN_FILENO, TIOCSTI, (char*)(str + i));
            free(str);
    #endif
            finish();
        } else if (picker_open) {
            picker_key(keypress);
        } else if (cmd_pending) {
            cmd_pending = 0;
            command_run(keypress);
        } else if (keypress == 27) {
            int arrow = esc_sequence();
            if (arrow > 0 && pl.idx >= 0) plugin_send_key(arrow); /* arrows move in plugins, like h j k l */
            else if (arrow == 0) plugin_stop(); /* Esc: back to the rain */
        } else if (keypress == command_key) {
            cmd_pending = 1;
            cmd_since = time(NULL);
        } else if (pl.idx >= 0 && keypress != 'q' && keypress != '\r' && keypress != '\n') {
            plugin_send_key(keypress); /* The plugin owns the keys, except quit */
            if (keypress > ' ' && keypress < 127) { /* ...and remembers them quietly, for plugin_word() on Enter */
                if (keypad_len == (int) sizeof(keypad_buf) - 1) memmove(keypad_buf, keypad_buf + 1, keypad_len--);
                keypad_buf[keypad_len++] = keypress;
                keypad_buf[keypad_len] = '\0';
            }
        } else if (keypress == '\r' || keypress == '\n') {
            /* Enter: trigger rain animation based on typed keyword */
            if (pl.idx >= 0) plugin_word(keypad_buf);
            else rain_anim_trigger(keypad_buf);
            keypad_len = 0;
            keypad_until = time(NULL) + 3;
        } else if (keypress >= 32 && keypress < 127 && cmd_pending == 0) {
            /* Printable character: add to keypad buffer */
            if (keypad_len < (int)sizeof(keypad_buf) - 1) {
                keypad_buf[keypad_len++] = keypress;
                keypad_buf[keypad_len] = '\0';
                keypad_until = time(NULL) + 10; /* Show for 10 seconds */
            }
        } else {
            switch (keypress) {
    #ifdef _WIN32
            case 3: /* Ctrl-C. Fall through */
    #endif
            case 'a':
                asynch = 1 - asynch;
                break;
            case 'b':
                bold = 1;
                break;
            case 'B':
                bold = 2;
                break;
            case 'L':
                lock = 1;
                break;
            case 'n':
                bold = 0;
                break;
            case '0': /* Fall through */
            case '1': /* Fall through */
            case '2': /* Fall through */
            case '3': /* Fall through */
            case '4': /* Fall through */
            case '5': /* Fall through */
            case '6': /* Fall through */
            case '7': /* Fall through */
            case '8': /* Fall through */
            case '9':
                update = (keypress - '0') * 3; /* 0-270 ms per frame */
                break;
            case '!':
                mcolor = COLOR_RED;
                rainbow = 0;
                break;
            case '@':
                mcolor = COLOR_GREEN;
                rainbow = 0;
                break;
            case '#':
                mcolor = COLOR_YELLOW;
                rainbow = 0;
                break;
            case '$':
                mcolor = COLOR_BLUE;
                rainbow = 0;
                break;
            case '%':
                mcolor = COLOR_MAGENTA;
                rainbow = 0;
                break;
            case 'r':
                 rainbow = 1;
                 break;
            case 'm':
                 lambda = !lambda;
                 break;
            case '^':
                mcolor = COLOR_CYAN;
                rainbow = 0;
                break;
            case '&':
                mcolor = COLOR_WHITE;
                rainbow = 0;
                break;
            case 'A':
                adaptive = !adaptive;
                break;
            case 'p':
            case 'P':
                pause_val = (pause_val == 0)?1:0;
                break;

            }
        }
}
