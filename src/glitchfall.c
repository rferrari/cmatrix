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

#define NCURSES_WIDECHAR 1

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <signal.h>
#include <locale.h>
#include <wctype.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#ifndef EXCLUDE_CONFIG_H
#include "config.h"
#endif

#ifdef HAVE_GETOPT_H
#include <getopt.h>
#endif

#include <limits.h>

/* Config file path */
#define CONFIG_FILE "glitchfall.toml"
#define CONFIG_DIR ".config/glitchfall"
#define CMATRIX_CONFIG_DIR ".config/cmatrix" /* Pre-rename location, migrated on start */
#define CONFIG_LEGACY_FILE "cmatrix.conf"

#ifdef HAVE_NCURSES_H
#include <ncurses.h>
#else
#ifdef _WIN32
#include <ncurses/curses.h>
#else
#include <curses.h>
#endif
#endif

/* Theme presets - using ncurses color constants */
typedef struct {
    const char *name;
    const char *description;
    int color;
    int bold;
    int classic;
    int rainbow;
    int lambda;
    int update_delay; /* x10 ms per frame; >= 12 keeps kitty under ~1% GPU */
    int density;      /* Percent of columns that start new streams */
} cmatrix_theme_t;

static const cmatrix_theme_t themes[] = {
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
#define NUM_THEMES (sizeof(themes) / sizeof(themes[0]))

#ifdef HAVE_SYS_IOCTL_H
#include <sys/ioctl.h>
#endif

#ifdef HAVE_UNISTD_H
#include <unistd.h>
#endif

#ifdef HAVE_TERMIOS_H
#include <termios.h>
#elif defined(HAVE_TERMIO_H)
#include <termio.h>
#endif

#include <ctype.h>

#ifndef _WIN32
#include <dirent.h>
#include <sys/wait.h>
#include <math.h>
#endif

#ifdef __CYGWIN__
#define TIOCSTI 0x5412
#endif

/* Matrix typedef */
typedef struct cmatrix {
    int val;
    bool is_head;
} cmatrix;

/* Global variables */
int console = 0;
int xwindow = 0;
int lock = 0;
int screensaver = 0;
int asynch = 0;
int bold = 0;
int force = 0;
int firstcoldone = 0;
int oldstyle = 0;
int random_val = 0;
int update = 14;
int highnum = 0;
int mcolor = COLOR_GREEN;
int rainbow = 0;
int lambda = 0;
int randnum = 0;
int randmin = 0;
int pause_val = 0;
int classic = 0; /* Character set: 0 latin, 1 katakana (-c), 2 hex */
int changes = 0;
int adaptive = 1; /* Slow down / thin out with system load */
int alerts = 1;        /* Red rain and a line when memory, a disk, the CPU's heat or the battery cross a line */
int alert_mem = 95;    /* % of memory in use */
int alert_disk = 90;   /* % of a disk in use (/ and the home directory's) */
int alert_temp = 90;   /* CPU package, degrees C */
int alert_battery = 15; /* % left, while discharging */
char *theme_name = NULL; /* Active theme, passed to plugins */
int cycle_theme = 0; /* "cycle" theme: next preset each time a plugin closes */
int pulse_theme = 0; /* "pulse" theme: look follows system load */
double theme_density = 1.0; /* Share of columns allowed to start streams */
int cycle_idx = 0;
int quitting = 0;

int command_key = 7; /* Ctrl+G: prefix for two-key commands */
int cmd_pending = 0; /* Command key pressed, waiting for the second key */
time_t cmd_since = 0;
time_t help_until = 0; /* Command help box shown until this time */
char *msg = NULL;
char *tty = NULL;

cmatrix **matrix = (cmatrix **) NULL;
int *length = NULL;  /* Length of cols in each line */
int *spaces = NULL;  /* Spaces left to fill */
int *updates = NULL; /* What does this do again? */
#ifndef _WIN32
volatile sig_atomic_t signal_status = 0; /* Indicates a caught signal */
#endif

/* Config structure for saved preferences */
typedef struct {
    int update_delay;
    int color;
    int bold;
    int classic;
    int rainbow;
    int lambda;
    int changes;
    int asynch;
    int screensaver;
    int console_mode;
    int xwindow_mode;
    int oldstyle;
    int lock_mode;
    int adaptive;
    int alerts, alert_mem, alert_disk, alert_temp, alert_battery;
    int command_key;
    char *message;
    char *theme_name;
} cmatrix_config_t;

/* Function prototypes for config handling */
static void config_get_path(char *buf, size_t size);
static int config_load(cmatrix_config_t *config);
static int config_save(const cmatrix_config_t *config);
static void config_apply(cmatrix_config_t *config);
static void setup_interactive(void);
static void setup_show_reminder(void);
static void plugin_stop(void);
static void theme_next(void);

int va_system(char *str, ...) {

    va_list ap;
    char buf[133];

    va_start(ap, str);
    vsnprintf(buf, sizeof(buf), str, ap);
    va_end(ap);
    return system(buf);
}

/* What we do when we're all set to exit */
void finish(void) {
    quitting = 1;
    plugin_stop();
    curs_set(1);
    clear();
    refresh();
    resetty();
    endwin();
    if (console) {
#ifdef HAVE_CONSOLECHARS
        va_system("consolechars -d");
#elif defined(HAVE_SETFONT)
        va_system("setfont");
#endif
    }
    exit(0);
}

/* What we do when we're all set to exit */
void c_die(char *msg, ...) {

    va_list ap;

    curs_set(1);
    clear();
    refresh();
    resetty();
    endwin();

    if (console) {
#ifdef HAVE_CONSOLECHARS
        va_system("consolechars -d");
#elif defined(HAVE_SETFONT)
        va_system("setfont");
#endif
    }

    va_start(ap, msg);
    vfprintf(stderr, msg, ap);
    va_end(ap);
    exit(0);
}

void usage(void) {
    printf(" Usage: glitchfall -[aAbBcfhlsmVxk] [-u delay] [-C color] [-t tty] [-M message] [--setup]\n");
    printf(" -a: Asynchronous scroll\n");
    printf(" -A: Disable adaptive mode (slow down under CPU load, fewer characters under memory pressure)\n");
    printf(" -b: Bold characters on\n");
    printf(" -B: All bold characters (overrides -b)\n");
    printf(" -c: Use Japanese characters as seen in the original matrix. Requires appropriate fonts\n");
    printf(" -f: Force the linux $TERM type to be on\n");
    printf(" -l: Linux mode (uses matrix console font)\n");
    printf(" -L: Lock mode (can be closed from another terminal)\n");
    printf(" -o: Use old-style scrolling\n");
    printf(" -h: Print usage and exit\n");
    printf(" -n: No bold characters (overrides -b and -B, default)\n");
    printf(" -s: \"Screensaver\" mode, exits on first keystroke\n");
    printf(" -x: X window mode, use if your xterm is using mtx.pcf\n");
    printf(" -V: Print version information and exit\n");
    printf(" -M [message]: Prints your message in the center of the screen. Overrides -L's default message.\n");
    printf(" -u delay (0 - 30, default 14): Screen update delay, x10 ms per frame\n");
    printf(" -C [color]: Use this color for matrix (default green)\n");
    printf(" -r: rainbow mode\n");
    printf(" -m: lambda mode\n");
    printf(" -k: Characters change while scrolling. (Works without -o opt.)\n");
    printf(" -t [tty]: Set tty to use\n");
    printf(" --setup: Run interactive setup to configure default settings\n");
    printf(" -P, --plugin [name]: Start with a plugin open, e.g. --plugin sysmon\n");
    printf(" --scenes, --themes: List rainctl's scenes or the preset themes and exit (used by plugins and make check)\n");
    printf(" --alerts: Show what the alerts read now (memory, disk, CPU heat, battery) and exit\n");
}

void version(void) {
    printf(" glitchfall version %s (compiled %s, %s)\n",
        VERSION, __TIME__, __DATE__);
    printf("Web: https://github.com/rferrari/cmatrix\n");
    printf("Fork of CMatrix by Chris Allegretta and Abishek V Ashok: https://github.com/abishekvashok/cmatrix\n");
}


/* nmalloc from nano by Big Gaute */
void *nmalloc(size_t howmuch) {
    void *r;

    if (!(r = malloc(howmuch))) {
        c_die("glitchfall: malloc: out of memory!");
    }

    return r;
}

/* Initialize the global variables */
void var_init() {
    int i, j;

    if (matrix != NULL) {
        free(matrix[0]);
        free(matrix);
    }

    matrix = nmalloc(sizeof(cmatrix *) * (LINES + 1));
    matrix[0] = nmalloc(sizeof(cmatrix) * (LINES + 1) * COLS);
    for (i = 1; i <= LINES; i++) {
        matrix[i] = matrix[i - 1] + COLS;
    }

    if (length != NULL) {
        free(length);
    }
    length = nmalloc(COLS * sizeof(int));

    if (spaces != NULL) {
        free(spaces);
    }
    spaces = nmalloc(COLS* sizeof(int));

    if (updates != NULL) {
        free(updates);
    }
    updates = nmalloc(COLS * sizeof(int));

    /* Make the matrix */
    for (i = 0; i <= LINES; i++) {
        for (j = 0; j <= COLS - 1; j += 2) {
            matrix[i][j].val = -1;
        }
    }

    for (j = 0; j <= COLS - 1; j += 2) {
        /* Set up spaces[] array of how many spaces to skip */
        spaces[j] = (int) rand() % LINES + 1;

        /* And length of the stream */
        length[j] = (int) rand() % (LINES - 3) + 3;

        /* Sentinel value for creation of new objects */
        matrix[1][j].val = ' ';

        /* And set updates[] array for update speed. */
        updates[j] = (int) rand() % 3 + 1;
    }

}

#ifndef _WIN32
void sighandler(int s) {
    signal_status = s;
}
#endif

void resize_screen(void) {
#ifdef _WIN32
    BOOL result;
    HANDLE hStdHandle;
    CONSOLE_SCREEN_BUFFER_INFO csbiInfo;

    hStdHandle = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hStdHandle == INVALID_HANDLE_VALUE)
        return;
#else
    char *tty;
    int fd = 0;
    int result = 0;
    struct winsize win;

    tty = ttyname(0);
    if (!tty) {
        return;
#endif
#ifdef _WIN32
    result = GetConsoleScreenBufferInfo(hStdHandle, &csbiInfo);
    if (!result)
        return;
    LINES = csbiInfo.dwSize.Y;
    COLS = csbiInfo.dwSize.X;
#else
    }
    fd = open(tty, O_RDWR);
    if (fd == -1) {
        return;
    }
    result = ioctl(fd, TIOCGWINSZ, &win);
    if (result == -1) {
        return;
    }

    COLS = win.ws_col;
    LINES = win.ws_row;
#endif

    if (LINES < 10) {
        LINES = 10;
    }
    if (COLS < 10) {
        COLS = 10;
    }

#ifdef HAVE_RESIZETERM
    resizeterm(LINES, COLS);
#ifdef HAVE_WRESIZE
    if (wresize(stdscr, LINES, COLS) == ERR) {
        c_die("Cannot resize window!");
    }
#endif /* HAVE_WRESIZE */
#endif /* HAVE_RESIZETERM */

    var_init();
    /* Do these because width may have changed... */
    clear();
    refresh();
}

/* Character range for the active character set */
static void charset_init(void) {
    if (classic == 1) {
        /* Half-width kana characters. In the movie they are y-axis flipped, and
         * they appear alongside latin characters and numerals, but this is the
         * closest we can do with a standard unicode set and a single number
         * range */
        randmin = 0xff66;
        highnum = 0xff9d;
    } else if (classic == 2) {
        /* Hex digits; rand_char() picks them, the range only sets odds */
        randmin = '0';
        highnum = 'F';
    } else if (console || xwindow) {
        randmin = 166;
        highnum = 217;
    } else {
        randmin = 33;
        highnum = 123;
    }
    randnum = highnum - randmin;
}

/* A random character from the active character set */
static int rand_char(void) {
    if (classic == 2) return "0123456789ABCDEF"[rand() % 16];
    return (int) rand() % randnum + randmin;
}

/* Adaptive mode: system load, sampled at most once a second (Linux /proc only) */
static double load_cpu = 0.0;   /* Smoothed busy fraction of all CPUs, 0..1 */
static double load_avail = 1.0; /* MemAvailable / MemTotal, 0..1 */

/* Returns 1 when a new sample was taken */
static int load_sample(void) {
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
static double load_cpu_factor(void) {
    if (!adaptive || load_cpu <= 0.10) return 1.0;
    return 1.0 + 3.0 * (load_cpu - 0.10) / 0.90;
}

/* Share of new streams allowed: 1 while >= 25% RAM available, down to 0.3 at <= 5% */
static int load_spawn_ok(void) {
    double density = theme_density;
    if (adaptive && load_avail < 0.25)
        density *= load_avail <= 0.05 ? 0.3 : 0.3 + 0.7 * (load_avail - 0.05) / 0.20;
    return rand() % 1000 < (int) (density * 1000);
}

/* Command key names: "ctrl+g" style, or a single printable character */
static int cmdkey_parse(const char *s) {
    if (strncasecmp(s, "ctrl+", 5) == 0 && s[5] && !s[6]) {
        int c = toupper((unsigned char) s[5]);
        if (c >= '@' && c <= '_') return c & 0x1f;
    }
    if (s[0] && !s[1] && isgraph((unsigned char) s[0])) return s[0];
    return -1;
}

static const char *cmdkey_name(int k, char *buf, size_t size) {
    if (k >= 0 && k < 32) snprintf(buf, size, "ctrl+%c", tolower(k + '@'));
    else snprintf(buf, size, "%c", k);
    return buf;
}

/* What a key already does, or NULL if it is free for the command key */
static const char *cmdkey_in_use(int k) {
#ifdef HAVE_TERMIOS_H
    struct termios t;
    if (isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &t) == 0) {
        if (k == t.c_cc[VINTR]) return "terminal interrupt, quits glitchfall";
        if (k == t.c_cc[VQUIT]) return "terminal quit signal, quits glitchfall";
        if (k == t.c_cc[VSUSP]) return "terminal suspend, stops glitchfall";
        if (k == t.c_cc[VSTOP]) return "terminal flow control, freezes the screen";
        if (k == t.c_cc[VSTART]) return "terminal flow control, resumes the screen";
    }
#endif
    if (k >= '0' && k <= '9') return "glitchfall: update speed";
    switch (k) {
    case 0:    return "NUL, not reliable";
    case '\r':
    case '\n': return "same code as Enter (no-op)";
    case '\t': return "same code as Tab";
    case 8:
    case 127:  return "same code as Backspace";
    case 27:   return "same code as Esc, which starts Alt and arrow keys";
    case 'q':  return "glitchfall: quit";
    case 'a':  return "glitchfall: asynchronous scroll";
    case 'b':
    case 'B':
    case 'n':  return "glitchfall: bold";
    case 'L':  return "glitchfall: lock";
    case 'r':  return "glitchfall: rainbow";
    case 'm':  return "glitchfall: lambda";
    case 'A':  return "glitchfall: adaptive mode";
    case 'p':
    case 'P':  return "glitchfall: pause";
    case '!': case '@': case '#': case '$':
    case '%': case '^': case '&':
               return "glitchfall: color";
    }
    return NULL;
}

/* Minimal TOML parser for config */
typedef enum { TOML_STR, TOML_INT, TOML_BOOL } toml_type_t;
typedef struct { toml_type_t type; char *s; long i; int b; } toml_val_t;
typedef struct toml_kv { char *k; toml_val_t *v; struct toml_kv *next; } toml_kv_t;

/* Trim in place; returns the first non-space character */
static char *toml_trim(char *s) {
    while (*s && isspace((unsigned char) *s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char) e[-1])) *--e = '\0';
    return s;
}

static toml_val_t* toml_parse_val(char *s) {
    s = toml_trim(s);
    toml_val_t *v = calloc(1, sizeof(toml_val_t));
    if (*s == '"') { v->type = TOML_STR; v->s = strdup(++s); v->s[strlen(v->s)-1] = 0; }
    else if (strcmp(s, "true")==0 || strcmp(s, "false")==0) { v->type = TOML_BOOL; v->b = (s[0]=='t'); }
    else { v->type = TOML_INT; v->i = strtol(s, NULL, 10); }
    return v;
}

static toml_kv_t* toml_parse(const char *path) {
    FILE *f = fopen(path, "r"); if (!f) return NULL;
    toml_kv_t *head = NULL, *tail = NULL; char line[1024], sec[256] = "";
    while (fgets(line, sizeof(line), f)) {
        char *ln = toml_trim(line); if (!*ln || *ln=='#') continue;
        if (*ln=='[') { char *e=strchr(ln,']'); if(e){*e=0; snprintf(sec,sizeof(sec),"%s",ln+1);} continue; }
        char *eq = strchr(ln,'='); if(!eq) continue; *eq=0;
        char key[512];
        snprintf(key,sizeof(key),"%s%s%s",sec,*sec?".":"",toml_trim(ln));
        toml_val_t *v = toml_parse_val(eq+1);
        toml_kv_t *kv = calloc(1,sizeof(toml_kv_t)); kv->k=strdup(key); kv->v=v;
        if(!head) head=tail=kv; else { tail->next=kv; tail=kv; }
    } fclose(f); return head;
}

/* config_save writes everything under [general], so bare keys also match "general.<key>" */
static toml_val_t* toml_get(toml_kv_t *t, const char *k) {
    for(;t;t=t->next) if(strcmp(t->k,k)==0 || (strncmp(t->k,"general.",8)==0 && strcmp(t->k+8,k)==0)) return t->v;
    return NULL;
}
static long toml_get_int(toml_kv_t *t, const char *k, long d) { toml_val_t*v=toml_get(t,k); return v&&v->type==TOML_INT?v->i:d; }
static const char* toml_get_str(toml_kv_t *t, const char *k, const char *d) { toml_val_t*v=toml_get(t,k); return v&&v->type==TOML_STR?v->s:d; }
static int toml_get_bool(toml_kv_t *t, const char *k, int d) { toml_val_t*v=toml_get(t,k); return v&&v->type==TOML_BOOL?v->b:d; }
static void toml_free(toml_kv_t *t) { while(t){ toml_kv_t*n=t->next; free(t->k); if(t->v){ if(t->v->type==TOML_STR) free(t->v->s); free(t->v);} free(t); t=n; } }

static void toml_write_int(FILE *f, const char *k, long v) { fprintf(f, "%s = %ld\n", k, v); }
static void toml_write_str(FILE *f, const char *k, const char *v) { fprintf(f, "%s = \"%s\"\n", k, v); }
static void toml_write_bool(FILE *f, const char *k, int v) { fprintf(f, "%s = %s\n", k, v?"true":"false"); }

/* Get config file path */
static void config_get_path(char *buf, size_t size) {
    const char *home = getenv("HOME");
    if (home) snprintf(buf, size, "%s/%s/%s", home, CONFIG_DIR, CONFIG_FILE);
    else snprintf(buf, size, "./%s", CONFIG_FILE);
}

/* Create ~/.config and ~/.config/glitchfall if missing */
static void config_mkdir(void) {
    const char *home = getenv("HOME");
    char dir[PATH_MAX];
    if (!home) return;
    snprintf(dir, sizeof(dir), "%s/.config", home);
    mkdir(dir, 0755);
    snprintf(dir, sizeof(dir), "%s/%s", home, CONFIG_DIR);
    mkdir(dir, 0755);
}

/* Copy config from the pre-rename ~/.config/cmatrix if glitchfall has none yet */
static void config_migrate_from_cmatrix(void) {
    const char *home = getenv("HOME");
    if (!home) return;
    const char *names[] = {CONFIG_FILE, CONFIG_LEGACY_FILE};
    const char *old_names[] = {"cmatrix.toml", CONFIG_LEGACY_FILE};
    char path[PATH_MAX], old[PATH_MAX];
    struct stat st;
    for (int i = 0; i < 2; i++)
        if (snprintf(path, sizeof(path), "%s/%s/%s", home, CONFIG_DIR, names[i]), stat(path, &st) == 0)
            return;
    for (int i = 0; i < 2; i++) {
        snprintf(old, sizeof(old), "%s/%s/%s", home, CMATRIX_CONFIG_DIR, old_names[i]);
        FILE *in = fopen(old, "r");
        if (!in) continue;
        config_mkdir();
        snprintf(path, sizeof(path), "%s/%s/%s", home, CONFIG_DIR, names[i]);
        FILE *out = fopen(path, "w");
        if (out) {
            char buf[4096];
            size_t n;
            while ((n = fread(buf, 1, sizeof(buf), in)) > 0) fwrite(buf, 1, n, out);
            fclose(out);
        }
        fclose(in);
        return;
    }
}

/* Load config from TOML file, with legacy key=value fallback */
static int config_load(cmatrix_config_t *config) {
    char path[PATH_MAX];
    config_get_path(path, sizeof(path));
    
    toml_kv_t *toml = toml_parse(path);
    if (!toml) {
        /* Try legacy format */
        char legacy[PATH_MAX];
        const char *home = getenv("HOME");
        if (home) snprintf(legacy, sizeof(legacy), "%s/%s/%s", home, CONFIG_DIR, CONFIG_LEGACY_FILE);
        else snprintf(legacy, sizeof(legacy), "./%s", CONFIG_LEGACY_FILE);
        
        FILE *f = fopen(legacy, "r");
        if (!f) return 0;
        
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            char *key = strtok(line, "=");
            char *value = strtok(NULL, "\n");
            if (!key || !value) continue;
            if (strcmp(key, "update_delay") == 0) config->update_delay = atoi(value);
            else if (strcmp(key, "color") == 0) config->color = atoi(value);
            else if (strcmp(key, "bold") == 0) config->bold = atoi(value);
            else if (strcmp(key, "classic") == 0) config->classic = atoi(value);
            else if (strcmp(key, "rainbow") == 0) config->rainbow = atoi(value);
            else if (strcmp(key, "lambda") == 0) config->lambda = atoi(value);
            else if (strcmp(key, "changes") == 0) config->changes = atoi(value);
            else if (strcmp(key, "asynch") == 0) config->asynch = atoi(value);
            else if (strcmp(key, "screensaver") == 0) config->screensaver = atoi(value);
            else if (strcmp(key, "console_mode") == 0) config->console_mode = atoi(value);
            else if (strcmp(key, "xwindow_mode") == 0) config->xwindow_mode = atoi(value);
            else if (strcmp(key, "oldstyle") == 0) config->oldstyle = atoi(value);
            else if (strcmp(key, "lock_mode") == 0) config->lock_mode = atoi(value);
            else if (strcmp(key, "adaptive") == 0) config->adaptive = atoi(value);
            else if (strcmp(key, "command_key") == 0 && cmdkey_parse(value) >= 0) config->command_key = cmdkey_parse(value);
            else if (strcmp(key, "message") == 0) {
                if (config->message) free(config->message);
                config->message = strdup(value);
            }
        }
        fclose(f);
        
        /* Initialize theme_name for migration */
        config->theme_name = NULL;
        
        /* Migrate to TOML */
        config_save(config);
        return 1;
    }
    
    config->update_delay = toml_get_int(toml, "update_delay", 14);
    config->color = toml_get_int(toml, "color", COLOR_GREEN);
    config->bold = toml_get_int(toml, "bold", 0);
    config->classic = toml_get_int(toml, "classic", 0);
    config->rainbow = toml_get_int(toml, "rainbow", 0);
    config->lambda = toml_get_int(toml, "lambda", 0);
    config->changes = toml_get_int(toml, "changes", 0);
    config->asynch = toml_get_int(toml, "asynch", 0);
    config->screensaver = toml_get_int(toml, "screensaver", 0);
    config->console_mode = toml_get_int(toml, "console_mode", 0);
    config->xwindow_mode = toml_get_int(toml, "xwindow_mode", 0);
    config->oldstyle = toml_get_int(toml, "oldstyle", 0);
    config->lock_mode = toml_get_int(toml, "lock_mode", 0);
    config->adaptive = toml_get_int(toml, "adaptive", 1);
    config->alerts = toml_get_bool(toml, "alerts", toml_get_int(toml, "alerts", 1));
    config->alert_mem = toml_get_int(toml, "alert_mem", 95);
    config->alert_disk = toml_get_int(toml, "alert_disk", 90);
    config->alert_temp = toml_get_int(toml, "alert_temp", 90);
    config->alert_battery = toml_get_int(toml, "alert_battery", 15);
    int ck = cmdkey_parse(toml_get_str(toml, "command_key", "ctrl+g"));
    config->command_key = ck >= 0 ? ck : 7;
    const char *msg = toml_get_str(toml, "message", NULL);
    if (msg) { if (config->message) free(config->message); config->message = strdup(msg); }
    const char *theme = toml_get_str(toml, "theme", "matrix");
    if (strcmp(theme, "japan") == 0) theme = "matrix"; /* Merged into matrix */
    if (config->theme_name) free(config->theme_name);
    config->theme_name = strdup(theme);
    
    toml_free(toml);
    return 1;
}

/* Save config to TOML file */
static int config_save(const cmatrix_config_t *config) {
    char path[PATH_MAX];
    config_get_path(path, sizeof(path));
    
    config_mkdir();
    FILE *f = fopen(path, "w"); if (!f) return 0;
    
    fprintf(f, "# glitchfall configuration\n# Generated by glitchfall --setup\n\n");
    fprintf(f, "[general]\n");
    toml_write_int(f, "update_delay", config->update_delay);
    toml_write_int(f, "color", config->color);
    toml_write_int(f, "bold", config->bold);
    toml_write_int(f, "classic", config->classic);
    toml_write_int(f, "rainbow", config->rainbow);
    toml_write_int(f, "lambda", config->lambda);
    toml_write_int(f, "changes", config->changes);
    toml_write_int(f, "asynch", config->asynch);
    toml_write_int(f, "screensaver", config->screensaver);
    toml_write_int(f, "console_mode", config->console_mode);
    toml_write_int(f, "xwindow_mode", config->xwindow_mode);
    toml_write_int(f, "oldstyle", config->oldstyle);
    toml_write_int(f, "lock_mode", config->lock_mode);
    toml_write_int(f, "adaptive", config->adaptive);
    toml_write_bool(f, "alerts", config->alerts);
    toml_write_int(f, "alert_mem", config->alert_mem);
    toml_write_int(f, "alert_disk", config->alert_disk);
    toml_write_int(f, "alert_temp", config->alert_temp);
    toml_write_int(f, "alert_battery", config->alert_battery);
    char kname[16];
    toml_write_str(f, "command_key", cmdkey_name(config->command_key, kname, sizeof(kname)));
    if (config->message) toml_write_str(f, "message", config->message);
    if (config->theme_name) toml_write_str(f, "theme", config->theme_name);
    else toml_write_str(f, "theme", "matrix");
    
    fclose(f);
    return 1;
}

/* Apply config to global variables */
static void config_apply(cmatrix_config_t *config) {
    /* If theme is set and not "custom", apply theme defaults first */
    if (config->theme_name) { free(theme_name); theme_name = strdup(config->theme_name); }
    cycle_theme = config->theme_name && strcmp(config->theme_name, "cycle") == 0;
    pulse_theme = config->theme_name && strcmp(config->theme_name, "pulse") == 0;
    /* A preset theme defines its own look; saved look values only apply to custom */
    int preset = 0;
    for (int i = 0; config->theme_name && i < NUM_THEMES; i++) {
        if (strcmp(themes[i].name, config->theme_name) == 0 && themes[i].color >= 0) {
            update = themes[i].update_delay;
            mcolor = themes[i].color;
            bold = themes[i].bold;
            classic = themes[i].classic;
            rainbow = themes[i].rainbow;
            lambda = themes[i].lambda;
            theme_density = themes[i].density / 100.0;
            preset = 1;
            break;
        }
    }
    if (!preset) {
        if (config->update_delay >= 0) update = config->update_delay;
        if (config->color >= 0) mcolor = config->color;
        if (config->bold >= 0) bold = config->bold;
        if (config->classic >= 0) classic = config->classic;
        if (config->rainbow >= 0) rainbow = config->rainbow;
        if (config->lambda >= 0) lambda = config->lambda;
    }
    if (config->changes >= 0) changes = config->changes;
    if (config->asynch >= 0) asynch = config->asynch;
    if (config->screensaver >= 0) screensaver = config->screensaver;
    if (config->console_mode >= 0) console = config->console_mode;
    if (config->xwindow_mode >= 0) xwindow = config->xwindow_mode;
    if (config->oldstyle >= 0) oldstyle = config->oldstyle;
    if (config->lock_mode >= 0) lock = config->lock_mode;
    if (config->adaptive >= 0) adaptive = config->adaptive;
    if (config->alerts >= 0) alerts = config->alerts;
    if (config->alert_mem > 0) alert_mem = config->alert_mem;
    if (config->alert_disk > 0) alert_disk = config->alert_disk;
    if (config->alert_temp > 0) alert_temp = config->alert_temp;
    if (config->alert_battery > 0) alert_battery = config->alert_battery;
    if (config->command_key > 0) command_key = config->command_key;
    if (config->message) { if (msg) free(msg); msg = strdup(config->message); }
}

/* Interactive setup with theme selection */
/* Setup uses plain stdio, so make sure the tty is in cooked mode. A previous
 * run killed before endwin() leaves -icrnl (Enter never ends the line),
 * -onlcr (staircase output) and -echo behind. */
static void setup_sane_tty(void) {
#ifdef HAVE_TERMIOS_H
    struct termios t;
    if (!isatty(STDIN_FILENO) || tcgetattr(STDIN_FILENO, &t) != 0)
        return;
    t.c_iflag |= ICRNL;
    t.c_iflag &= ~(INLCR | IGNCR);
    t.c_oflag |= OPOST | ONLCR;
    t.c_lflag |= ICANON | ECHO | ECHOE | ISIG;
    tcsetattr(STDIN_FILENO, TCSANOW, &t);
#endif
}

/* Read one raw keypress for the command key prompt.
 * Returns the key, -1 on timeout, -2 for a multi-byte key (Alt, arrows, F-keys),
 * -3 when stdin is not a terminal. */
static int setup_read_key(void) {
#ifdef HAVE_TERMIOS_H
    struct termios old, raw;
    if (!isatty(STDIN_FILENO) || tcgetattr(STDIN_FILENO, &old) != 0) return -3;
    raw = old;
    raw.c_lflag &= ~(ICANON | ECHO | ISIG);
    raw.c_iflag &= ~(IXON | ICRNL);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 150; /* 15 s */
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    unsigned char buf[8];
    ssize_t n = read(STDIN_FILENO, buf, sizeof(buf));
    tcsetattr(STDIN_FILENO, TCSANOW, &old);
    if (n <= 0) return -1;
    return n > 1 ? -2 : buf[0];
#else
    return -3;
#endif
}

/* Ask for the two-key command prefix and refuse keys that are already taken */
static void setup_command_key(cmatrix_config_t *config) {
    char name[16];
    cmdkey_name(config->command_key, name, sizeof(name));
    printf("Command key [%s] (press it, Enter keeps): ", name);
    for (int tries = 0; tries < 5; tries++) {
        fflush(stdout);
        int k = setup_read_key();
        if (k == -3) { printf("\n"); return; }
        if (k == '\r' || k == '\n') { printf("%s\n", name); return; }
        if (k == -1) {
            const char *outer = getenv("HERDR_ENV") ? " (herdr is running)"
                              : getenv("TMUX") ? " (tmux is running)" : "";
            printf("\n  Nothing arrived in 15 s. If you pressed it, something outside\n"
                   "  glitchfall%s caught it. Keeping %s.\n", outer, name);
            return;
        }
        if (k == -2) {
            printf("\n  Alt, arrow and function keys aren't supported. Try a Ctrl key: ");
            continue;
        }
        char got[16];
        cmdkey_name(k, got, sizeof(got));
        const char *used = cmdkey_in_use(k);
        if (used) {
            printf("%s\n  %s is taken (%s). Try another: ", got, got, used);
            continue;
        }
        config->command_key = k;
        printf("%s\n", got);
        return;
    }
    printf("\n  Keeping %s.\n", name);
}

static void setup_interactive(void) {
    cmatrix_config_t config = {0};
    config.adaptive = 1;
    config.alerts = 1; config.alert_mem = 95; config.alert_disk = 90; config.alert_temp = 90; config.alert_battery = 15;
    config.command_key = 7;
    setup_sane_tty();
    config_load(&config);
    
    if (config.update_delay == 0) config.update_delay = 14;
    if (config.color == 0) config.color = COLOR_GREEN;
    if (!config.theme_name) config.theme_name = strdup("matrix");
    
    printf("=== glitchfall setup ===\n\n");
    
    /* Theme selection */
    printf("Available themes:\n");
    for (int i = 0; i < NUM_THEMES; i++) {
        printf("  %d) %-8s %s\n", i+1, themes[i].name, themes[i].description);
    }
    int current_theme = 1;
    for (int i = 0; i < NUM_THEMES; i++) {
        if (config.theme_name && strcmp(config.theme_name, themes[i].name) == 0) {
            current_theme = i + 1; break;
        }
    }
    printf("\nSelect theme (1-%d) [%d]: ", NUM_THEMES, current_theme);
    char input[64];
    if (fgets(input, sizeof(input), stdin) && input[0] != '\n') {
        int choice = atoi(input);
        if (choice >= 1 && choice <= NUM_THEMES) {
            current_theme = choice;
        }
    }
    /* Preset themes define their look; custom keeps the saved values */
    const cmatrix_theme_t *th = &themes[current_theme - 1];
    if (config.theme_name) free(config.theme_name);
    config.theme_name = strdup(th->name);
    if (th->color >= 0) {
        config.update_delay = th->update_delay;
        config.color = th->color;
        config.bold = th->bold;
        config.classic = th->classic;
        config.rainbow = th->rainbow;
        config.lambda = th->lambda;
    }
    
    /* If custom theme, show detailed options */
    if (config.theme_name && strcmp(config.theme_name, "custom") == 0) {
        printf("\n--- Custom theme settings ---\n");
        printf("Update delay (0-30, x10 ms) [%d]: ", config.update_delay);
        if (fgets(input, sizeof(input), stdin) && input[0] != '\n') config.update_delay = atoi(input);
        
        const char *colors[] = {"green","red","blue","white","yellow","cyan","magenta","black"};
        int color_vals[] = {COLOR_GREEN,COLOR_RED,COLOR_BLUE,COLOR_WHITE,COLOR_YELLOW,COLOR_CYAN,COLOR_MAGENTA,COLOR_BLACK};
        printf("\nColor [%s]: ", colors[0]);
        int ci = 0; for(int i=0;i<8;i++) if(config.color==color_vals[i]){ci=i;break;}
        if (fgets(input, sizeof(input), stdin) && input[0] != '\n') {
            input[strcspn(input,"\n")]=0;
            for(int i=0;i<8;i++) if(strcasecmp(input,colors[i])==0){config.color=color_vals[i];break;}
        }
        
        printf("Bold 0=off 1=on 2=all [%d]: ", config.bold);
        if (fgets(input, sizeof(input), stdin) && input[0] != '\n') config.bold = atoi(input);
        
        printf("Characters 0=latin 1=katakana 2=hex [%d]: ", config.classic);
        if (fgets(input, sizeof(input), stdin) && input[0] != '\n') config.classic = atoi(input);
        
        printf("Rainbow [%d] Lambda [%d]: ", config.rainbow, config.lambda);
        if (fgets(input, sizeof(input), stdin) && input[0] != '\n') {
            config.rainbow = atoi(input);
            if (fgets(input, sizeof(input), stdin) && input[0] != '\n') config.lambda = atoi(input);
        }
        
        printf("Screensaver [%d] Console [%d] X11 [%d]: ", config.screensaver, config.console_mode, config.xwindow_mode);
        if (fgets(input, sizeof(input), stdin) && input[0] != '\n') {
            config.screensaver = atoi(input);
            if (fgets(input, sizeof(input), stdin) && input[0] != '\n') {
                config.console_mode = atoi(input);
                if (fgets(input, sizeof(input), stdin) && input[0] != '\n') config.xwindow_mode = atoi(input);
            }
        }
        
        printf("Center message [%s]: ", config.message?config.message:"");
        if (fgets(input, sizeof(input), stdin)) {
            input[strcspn(input,"\n")]=0;
            if(config.message)free(config.message);
            config.message = input[0]?strdup(input):NULL;
        }
    }
    
    setup_command_key(&config);

    if (!config_save(&config)) {
        char path[PATH_MAX];
        config_get_path(path, sizeof(path));
        fprintf(stderr, "\nCouldn't save settings to %s: %s\n", path, strerror(errno));
        exit(EXIT_FAILURE);
    }
    printf("\nSettings saved! Run 'glitchfall' to start.\n");
    printf("Run 'glitchfall --setup' to change.\n\n");
    /* Config struct goes out of scope; OS reclaims memory on exit */
}

/* Show setup reminder */
static void setup_show_reminder(void) {
    printf("\n=== glitchfall ===\n");
    printf("Run 'glitchfall --setup' to choose a theme or customize.\n\n");
}

/* Plugins: external programs in ~/.config/glitchfall/plugins/<name>/ (or
 * plugins/ next to the binary), each with plugin.toml and an executable `run`.
 * The plugin prints protocol lines on stdout (see docs/PLUGINS.md); glitchfall
 * draws them in the theme's colors and characters. */
#define MAX_PLUGINS 16
#define MAX_BARS 8
#define MAX_TEXT 4
#define MAX_ROWS 128  /* Canvas rows a plugin can send per frame */
#define PAIR_ORANGE 8 /* Canvas ^o: colour 208 on 256-colour terminals, else yellow */
#define ROW_BYTES 4096 /* Glyph-drawn rows: 3-byte kana plus a color code per cell */

typedef struct {
    char name[32];
    char desc[64];
    char dir[PATH_MAX];
    char note[48];   /* Why the plugin has no key, if it doesn't */
    int key;         /* Second key after the command key, 0 if none */
    int progressive; /* Bars grow row by row instead of appearing at once */
} plugin_t;

typedef struct {
    char label[16];
    char unit[24];
    double value, max;
    double shown;    /* Height currently drawn, chases value when progressive */
} plugin_bar_t;

static plugin_t plugins[MAX_PLUGINS];
static int num_plugins = 0;

/* rainctl's scenes, read from the [scenes] table of its plugin.toml: one line per scene,
 * name = "key label [words...]". The ctrl+g letters, the help screen's scenes lines and the words you can type all come
 * from here, so renaming a scene or moving its key is one line in that file. */
#define MAX_SCENES 16
#define MAX_SCENE_WORDS 4
typedef struct {
    char name[24];
    char label[24];
    char words[MAX_SCENE_WORDS][16]; /* Typed and Enter opens the scene */
    int nwords;
    int key;
} scene_t;
static scene_t scenes[MAX_SCENES];
static int num_scenes = 0;

static void scenes_load(toml_kv_t *t) {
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

static const scene_t *scene_by_key(int k) {
    for (int i = 0; i < num_scenes; i++)
        if (scenes[i].key == k) return &scenes[i];
    return NULL;
}

static const scene_t *scene_by_word(const char *word) {
    for (int i = 0; i < num_scenes; i++)
        for (int w = 0; w < scenes[i].nwords; w++)
            if (strcmp(scenes[i].words[w], word) == 0) return &scenes[i];
    return NULL;
}

/* Whether buf (what was typed) ends with word, ignoring case */
static int ends_with_word(const char *buf, const char *word) {
    size_t n = strlen(buf), k = strlen(word), i;
    if (n < k) return 0;
    for (i = 0; i < k && tolower((unsigned char) buf[n - k + i]) == word[i]; i++) {}
    return i == k;
}

static struct {
    int idx;         /* Running plugin, -1 for none */
    pid_t pid;
    int in_fd, out_fd;
    char buf[ROW_BYTES * 4];
    size_t len;
    char title[64];
    plugin_bar_t bars[MAX_BARS], next_bars[MAX_BARS];
    int nbars, next_nbars;
    char text[MAX_TEXT][128], next_text[MAX_TEXT][128];
    int ntext, next_ntext;
    int ncanvas, next_ncanvas; /* Canvas mode when ncanvas > 0 */
    int rows, cols;  /* Size last sent to the plugin */
} pl = { .idx = -1, .pid = -1, .in_fd = -1, .out_fd = -1 };

/* Canvas rows, outside pl so they stay in .bss */
static char pl_canvas[MAX_ROWS][ROW_BYTES], pl_next_canvas[MAX_ROWS][ROW_BYTES];

static char flash_text[128];
static time_t flash_until = 0;
static int picker_open = 0;

/* Keypad overlay: shows recent keypresses in QWERTY layout */
static char keypad_buf[32];
static int keypad_len = 0;
static time_t keypad_until = 0;

/* Forward declarations */
static void flash_msg(const char *text);
static void rainctl_scene(const char *scene);

/* Rain animation state triggered by keywords on Enter */
static int rain_anim_type = 0;      /* 0=none, 1=wave, 2=enter, 3=random */
static time_t rain_anim_until = 0;
static int rain_anim_intensity = 0;
static int clear_screen = 0;

/* Keyword detection and rain animation trigger */
static void rain_anim_trigger(const char *buf) {
    char word[32] = {0};
    int i = 0;
    for (i = 0; buf[i] && buf[i] != ' ' && buf[i] != '\t' && i < 31; i++)
        word[i] = tolower(buf[i]);
    word[i] = '\0';

    const scene_t *sc = scene_by_word(word);
    if (sc) {
        rainctl_scene(sc->name);
        return;
    } else if (strcmp(word, "wave") == 0) {
        rain_anim_type = 1;
        rain_anim_intensity = 8;
    } else if (strcmp(word, "enter") == 0) {
        rain_anim_type = 2;
        rain_anim_intensity = 10;
    } else if (strcmp(word, "stop") == 0 || strcmp(word, "start") == 0 || strcmp(word, "rain") == 0) {
        rain_anim_type = 0;
        rain_anim_intensity = 0;
    } else if (strcmp(word, "clear") == 0) {
        rain_anim_type = 0;
        rain_anim_intensity = 0;
        clear_screen = 1;
    } else if (i > 0) { /* "animation" or any other word */
        rain_anim_type = 3;
        rain_anim_intensity = 4 + (rand() % 4);
    } else {
        return;
    }
    rain_anim_until = time(NULL) + 3;
}

static void flash_msg(const char *text) {
    snprintf(flash_text, sizeof(flash_text), " %s ", text);
    flash_until = time(NULL) + 4;
}

/* Alerts: every 5 s glitchfall reads memory, the disks of / and $HOME, the CPU package temperature and the battery.
 * When one crosses its line (alert_mem, alert_disk, alert_temp, alert_battery) the rain turns red for a few seconds
 * and the line says why, whatever is open. Once per event: it fires again only after the value comes back under the
 * line by a margin. */
typedef struct {
    int mem;            /* % in use, -1 unknown */
    int disk;           /* % in use of the fuller of / and $HOME, -1 unknown */
    char disk_at[64];
    int temp;           /* CPU package, degrees C, -1 unknown */
    int battery;        /* % left, -1 no battery */
    int discharging;
} alert_reading_t;

#ifdef __linux__
#include <sys/statvfs.h>
static int disk_pct(const char *path) {
    struct statvfs v;
    if (!path || statvfs(path, &v) != 0 || v.f_blocks == 0) return -1;
    unsigned long long used = (unsigned long long) (v.f_blocks - v.f_bfree), avail = v.f_bavail;
    return used + avail ? (int) (100 * used / (used + avail)) : -1;
}

static int read_first_int(const char *path, long *out) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    int ok = fscanf(f, "%ld", out) == 1;
    fclose(f);
    return ok;
}
#endif

static void alert_read(alert_reading_t *r) {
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
static int alert_bits(const alert_reading_t *r, int held, char *why, size_t n) {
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

static time_t alert_until = 0;
static int alert_saved_color = -1;

/* Called every frame; reads every 5 s. Turns the rain red with a line when a new alert fires, puts it back after. */
static void alerts_tick(void) {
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

#ifndef _WIN32
static void plugin_scan_dir(const char *base) {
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
static int plugin_cmp(const void *a, const void *b) {
    return strcmp(((const plugin_t *) a)->name, ((const plugin_t *) b)->name);
}

static void plugin_scan(void) {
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

static void plugin_send(const char *fmt, ...) {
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

static void plugin_stop(void) {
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

static void plugin_start(int idx) {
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
static void config_reload(int quiet) {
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

static void plugin_line(char *line) {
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
static void plugin_send_key(int k) {
    if (k == ' ') plugin_send("key space\n");
    else if (k == '\t') plugin_send("key tab\n");
    else if (k > ' ' && k < 127) plugin_send("key %c\n", k);
}

/* ctrl+g h/k/u/l/m/n/f/t (and typing aqua, fish or pioneer): open rainctl if it isn't running, then show one of its scenes */
static void rainctl_scene(const char *scene) {
    for (int i = 0; i < num_plugins; i++)
        if (strcmp(plugins[i].name, "rainctl") == 0) {
            if (pl.idx != i) plugin_start(i);
            plugin_send("scene %s\n", scene);
            return;
        }
    flash_msg("rainctl plugin not found");
}

/* Read whatever the plugin has written; stop it if it exited */
static void plugin_poll(void) {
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
static void plugin_scan(void) {}
static void plugin_stop(void) {}
static void plugin_start(int idx) { (void) idx; flash_msg("plugins need a POSIX system"); }
static void plugin_poll(void) {}
static void plugin_send_key(int k) { (void) k; }
static void rainctl_scene(const char *scene) { (void) scene; flash_msg("plugins need a POSIX system"); }
#endif

/* Enter while a plugin is open: its letters went to the plugin, so look at the last word typed. A scene's words (from
 * rainctl's plugin.toml, e.g. aqua, fish, pioneer) open that scene; stop, start, rain and clear close the plugin, back to
 * the rain (adam: typing them in a scene did nothing). */
static void plugin_word(const char *buf) {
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
static void put_glyph(int x, int y, unsigned frame) {
    unsigned h = (unsigned) x * 73856093u ^ (unsigned) y * 19349663u;
    h ^= ((frame + h % 16) / 16) * 83492791u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    wchar_t c[2] = { classic == 2 ? "0123456789ABCDEF"[h % 16] : (wchar_t) (randmin + h % randnum), 0 };
    if (lambda) c[0] = L'λ'; /* Match the rain of lambda themes */
    mvaddwstr(y, x, c);
}

static void put_centered(int y, int x0, int w, const char *text) {
    int bytes = strlen(text);
    int len = (int) mbstowcs(NULL, text, 0); /* Screen columns, for UTF-8 like "°C" */
    if (len < 0) len = bytes;
    if (len > w) { len = w; bytes = w; }
    mvaddnstr(y, x0 + (w - len) / 2, text, bytes);
}

/* Bars mode: the plugin's bars drawn with rain glyphs in place of the rain */
static void plugin_draw(void) {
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
static void plugin_overlay(void) {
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

static int theme_index(const char *name) {
    for (int i = 0; i < NUM_THEMES; i++)
        if (strcmp(themes[i].name, name) == 0) return i;
    return 0;
}

/* Switch the rain to a preset at runtime. reset restarts the rain at once;
 * without it the old streams finish in their old characters. */
static void theme_apply(int idx, int reset) {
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
static void theme_next(void) {
    int presets = NUM_THEMES - 3; /* Everything before pulse, cycle and custom */
    char text[48];

    cycle_idx = (cycle_idx + 1) % presets;
    theme_apply(cycle_idx, 1);
    snprintf(text, sizeof(text), "theme: %s", themes[cycle_idx].name);
    flash_msg(text);
}

/* Previous theme */
static void theme_prev(void) {
    int presets = NUM_THEMES - 3;
    char text[48];

    cycle_idx = (cycle_idx - 1 + presets) % presets;
    theme_apply(cycle_idx, 1);
    snprintf(text, sizeof(text), "theme: %s", themes[cycle_idx].name);
    flash_msg(text);
}

/* pulse theme: pick a look from system load, called after each load sample.
 * A new band must hold for 3 samples (about 3 s) before the look changes. */
static void pulse_update(void) {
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

static void plugin_toggle(int idx) {
    if (pl.idx == idx) plugin_stop();
    else plugin_start(idx);
}

/* Help box. Every line stays under 64 characters: the box is erased from a 64-character copy of its lines, and a
 * longer line left a piece of the border behind. Fits the 10-row band: 6 lines plus the frame. */
static int command_help(const char **lines, char store[][64], int max) {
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
static int picker_lines(const char **lines, char store[][64], int max) {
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
static void speed_next(void) {
    static const int delays[] = {6, 10, 14, 20, 30}; /* x10 ms per frame */
    int n = sizeof(delays) / sizeof(delays[0]), i = 0;
    char text[32];
    while (i < n && delays[i] <= update) i++;
    update = delays[i % n];
    snprintf(text, sizeof(text), "speed: %d0 ms/frame", update);
    flash_msg(text);
}

static void density_next(void) {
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
static void command_run(int k) {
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
static void picker_key(int k) {
    picker_open = 0;
    if (k >= '1' && k <= '9' && k - '1' < num_plugins) { plugin_toggle(k - '1'); return; }
    for (int i = 0; i < num_plugins; i++)
        if (plugins[i].key == k) { plugin_toggle(i); return; }
}

/* Draw (or erase) a box of lines centered on the screen, in the theme color */
static void draw_box(const char **lines, int n, int erase) {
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
static int esc_sequence(void) {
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
static void command_draw(void) {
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

int main(int argc, char *argv[]) {
    int i, y, z, optchr, keypress;
    int j = 0;
    int count = 0;
    int pause_val = 0;

    srand((unsigned) time(NULL));
    setlocale(LC_ALL, "");

    /* Load saved config first */
    cmatrix_config_t saved_config = {0};
    saved_config.adaptive = 1;
    saved_config.alerts = 1; saved_config.alert_mem = 95; saved_config.alert_disk = 90; saved_config.alert_temp = 90; saved_config.alert_battery = 15;
    saved_config.command_key = 7;
    config_migrate_from_cmatrix();
    config_load(&saved_config);
    config_apply(&saved_config);

    int do_setup = 0;
    const char *start_plugin = NULL;

    static struct option long_options[] = {
        {"setup", no_argument, 0, 'S'},
        {"plugin", required_argument, 0, 'P'},
        {"help", no_argument, 0, 'h'},
        {"version", no_argument, 0, 'V'},
        {"scenes", no_argument, 0, 1001}, /* For make check: the scene table glitchfall read */
        {"themes", no_argument, 0, 1002}, /* The preset themes, for plugins/props and make check */
        {"alerts", no_argument, 0, 1003}, /* What the alerts read now and which would fire */
        {0, 0, 0, 0}
    };

    int option_index = 0;
    /* Many thanks to morph- (morph@jmss.com) for this getopt patch */
    opterr = 0;
    while ((optchr = getopt_long(argc, argv, "aAbBcfhlLnrosmxkVM:u:C:t:SP:", long_options, &option_index)) != EOF) {
        switch (optchr) {
        case 'S':
            do_setup = 1;
            break;
        case 'P':
            start_plugin = optarg;
            break;
        case 1001: /* --scenes: name, key, label and words of each rainctl scene, as glitchfall read them */
            plugin_scan();
            for (int i = 0; i < num_scenes; i++) {
                printf("%s %c %s", scenes[i].name, scenes[i].key, scenes[i].label);
                for (int w = 0; w < scenes[i].nwords; w++) printf(" %s", scenes[i].words[w]);
                printf("\n");
            }
            exit(EXIT_SUCCESS);
        case 1003: { /* --alerts: the readings, the lines from the config, and which alerts would fire */
            cmatrix_config_t ac = saved_config;
            config_apply(&ac);
            alert_reading_t r;
            char why[64];
            alert_read(&r);
            int bits = alert_bits(&r, 0, why, sizeof(why));
            printf("alerts %s\n", alerts ? "on" : "off");
            printf("memory %d %d %s\n", r.mem, alert_mem, bits & 1 ? "ALERT" : "ok");
            printf("disk %d %d %s %s\n", r.disk, alert_disk, bits & 2 ? "ALERT" : "ok", r.disk_at[0] ? r.disk_at : "-");
            printf("temp %d %d %s\n", r.temp, alert_temp, bits & 4 ? "ALERT" : "ok");
            printf("battery %d %d %s %s\n", r.battery, alert_battery, bits & 8 ? "ALERT" : "ok",
                   r.battery < 0 ? "none" : r.discharging ? "discharging" : "plugged");
            if (why[0]) printf("line %s\n", why);
            exit(EXIT_SUCCESS);
        }
        case 1002: /* --themes: one preset per line, name color bold classic rainbow lambda update_delay density */
            for (size_t i = 0; i < NUM_THEMES; i++)
                if (themes[i].color >= 0) /* custom has no values of its own */
                    printf("%s %d %d %d %d %d %d %d\n", themes[i].name, themes[i].color, themes[i].bold,
                           themes[i].classic, themes[i].rainbow, themes[i].lambda, themes[i].update_delay,
                           themes[i].density);
            exit(EXIT_SUCCESS);
        case 's':
            screensaver = 1;
            break;
        case 'a':
            asynch = 1;
            break;
        case 'b':
            if (bold != 2) {
                bold = 1;
            }
            break;
        case 'B':
            bold = 2;
            break;
        case 'C':
            if (!strcasecmp(optarg, "green")) {
                mcolor = COLOR_GREEN;
            } else if (!strcasecmp(optarg, "red")) {
                mcolor = COLOR_RED;
            } else if (!strcasecmp(optarg, "blue")) {
                mcolor = COLOR_BLUE;
            } else if (!strcasecmp(optarg, "white")) {
                mcolor = COLOR_WHITE;
            } else if (!strcasecmp(optarg, "yellow")) {
                mcolor = COLOR_YELLOW;
            } else if (!strcasecmp(optarg, "cyan")) {
                mcolor = COLOR_CYAN;
            } else if (!strcasecmp(optarg, "magenta")) {
                mcolor = COLOR_MAGENTA;
            } else if (!strcasecmp(optarg, "black")) {
                mcolor = COLOR_BLACK;
            } else {
                c_die(" Invalid color selection\n Valid "
                       "colors are green, red, blue, "
                       "white, yellow, cyan, magenta " "and black.\n");
            }
            break;
        case 'c':
            classic = 1;
            break;
        case 'A':
            adaptive = 0;
            break;
        case 'f':
            force = 1;
            break;
        case 'l':
            console = 1;
            break;
        case 'L':
            lock = 1;
            //if -M was used earlier, don't override it
            if (0 == strncmp(msg, "", 1)) {
                msg = "Computer locked.";
            }
            break;
        case 'M':
            msg = strdup(optarg);
            break;
        case 'n':
            bold = -1;
            break;
        case 'h':
        case '?':
            usage();
            exit(0);
        case 'o':
            oldstyle = 1;
            break;
        case 'u':
            update = atoi(optarg);
            break;
        case 'x':
            xwindow = 1;
            break;
        case 'V':
            version();
            exit(0);
        case 'r':
            rainbow = 1;
            break;
        case 'm':
            lambda = 1;
            break;
        case 'k':
            changes = 1;
            break;
        case 't':
            tty = optarg;
            break;
        }
    }

    if (do_setup) {
        setup_interactive();
        exit(0);
    }

    /* First run: if no config file exists, run setup */
    char config_path[PATH_MAX];
    config_get_path(config_path, sizeof(config_path));
    struct stat st;
    if (stat(config_path, &st) != 0) {
        printf("First run detected. Running setup...\n\n");
        setup_interactive();
        exit(0);
    }

    /* Config exists - skip reminder */

    /* Clear TERM variable on Windows */
#ifdef _WIN32
    _putenv_s("TERM", "");
#endif

    if (force && strcmp("linux", getenv("TERM"))) {
#ifdef _WIN32
        SetEnvironmentVariableW(L"TERM", L"linux");
#else
        /* setenv is much more safe to use than putenv */
        setenv("TERM", "linux", 1);
#endif
    }
    /* Start on a clean screen, the band at the top. 2J pushes what was on
     * screen into scrollback in most terminals; never 3J, which erases it. */
    if (isatty(STDOUT_FILENO) && fputs("\033[H\033[2J", stdout) >= 0) fflush(stdout);
    if (tty) {
        FILE *ftty = fopen(tty, "r+");
        if (!ftty) {
            fprintf(stderr, "glitchfall: error: '%s' couldn't be opened: %s.\n",
                    tty, strerror(errno));
            exit(EXIT_FAILURE);
        }
        SCREEN *ttyscr;
        ttyscr = newterm(NULL, ftty, ftty);
        if (ttyscr == NULL)
            exit(EXIT_FAILURE);
        set_term(ttyscr);
    } else {
        initscr();
    }
    savetty();
    nonl();
#ifdef _WIN32
    raw();
#else
    cbreak();
#endif
    noecho();
    timeout(0);
    leaveok(stdscr, TRUE);
    curs_set(0);
#ifndef _WIN32
    signal(SIGINT, sighandler);
    signal(SIGQUIT, sighandler);
    signal(SIGWINCH, sighandler);
    signal(SIGTSTP, sighandler);
#endif

if (console) {
#ifdef HAVE_CONSOLECHARS
        if (va_system("consolechars -f matrix") != 0) {
            c_die
                (" There was an error running consolechars. Please make sure the\n"
                 " consolechars program is in your $PATH.  Try running \"consolechars -f matrix\" by hand.\n");
        }
#elif defined(HAVE_SETFONT)
        if (va_system("setfont matrix") != 0) {
            c_die
                (" There was an error running setfont. Please make sure the\n"
                 " setfont program is in your $PATH.  Try running \"setfont matrix\" by hand.\n");
        }
#else
        c_die(" Unable to use both \"setfont\" and \"consolechars\".\n");
#endif
}
    if (has_colors()) {
        start_color();
        /* Add in colors, if available */
#ifdef HAVE_USE_DEFAULT_COLORS
        if (use_default_colors() != ERR) {
            init_pair(COLOR_BLACK, -1, -1);
            init_pair(COLOR_GREEN, COLOR_GREEN, -1);
            init_pair(COLOR_WHITE, COLOR_WHITE, -1);
            init_pair(COLOR_RED, COLOR_RED, -1);
            init_pair(COLOR_CYAN, COLOR_CYAN, -1);
            init_pair(COLOR_MAGENTA, COLOR_MAGENTA, -1);
            init_pair(COLOR_BLUE, COLOR_BLUE, -1);
            init_pair(COLOR_YELLOW, COLOR_YELLOW, -1);
            init_pair(PAIR_ORANGE, COLORS >= 256 ? 208 : COLOR_YELLOW, -1);
        } else {
#else
        { /* Hack to deal the after effects of else in HAVE_USE_DEFAULT_COLOURS */
#endif
            init_pair(COLOR_BLACK, COLOR_BLACK, COLOR_BLACK);
            init_pair(COLOR_GREEN, COLOR_GREEN, COLOR_BLACK);
            init_pair(COLOR_WHITE, COLOR_WHITE, COLOR_BLACK);
            init_pair(COLOR_RED, COLOR_RED, COLOR_BLACK);
            init_pair(COLOR_CYAN, COLOR_CYAN, COLOR_BLACK);
            init_pair(COLOR_MAGENTA, COLOR_MAGENTA, COLOR_BLACK);
            init_pair(COLOR_BLUE, COLOR_BLUE, COLOR_BLACK);
            init_pair(COLOR_YELLOW, COLOR_YELLOW, COLOR_BLACK);
            init_pair(PAIR_ORANGE, COLORS >= 256 ? 208 : COLOR_YELLOW, COLOR_BLACK);
        }
    }

    charset_init();

    var_init();
    plugin_scan();
    if (start_plugin) {
        int found = 0;
        for (i = 0; i < num_plugins && !found; i++) {
            /* By its name or its folder: "system monitor" lives in plugins/sysmon, and --plugin sysmon is the usage example */
            const char *slash = strrchr(plugins[i].dir, '/');
            const char *folder = slash ? slash + 1 : plugins[i].dir;
            if (strcmp(plugins[i].name, start_plugin) == 0 || strcmp(folder, start_plugin) == 0) {
                plugin_start(i);
                found = 1;
            }
        }
        if (!found) {
            char text[96];
            snprintf(text, sizeof(text), "no plugin named %s, see ctrl+g /", start_plugin);
            flash_msg(text);
        }
    }

    while (1) {
#ifndef _WIN32
        /* Check for signals */
        if (signal_status == SIGINT || signal_status == SIGQUIT) {
            if (lock != 1)
                finish();
            /* exits */
        }
        if (signal_status == SIGWINCH) {
            resize_screen();
            signal_status = 0;
        }

        if (signal_status == SIGTSTP) {
            if (lock != 1)
                    finish();
        }
#endif

        count++;
        if (count > 4) {
            count = 1;
        }

        if (clear_screen) {
            /* New streams from the top, as after a resize (blanking the cells and zeroing the stream
             * lengths stopped the rain for good: CodeRabbit) */
            var_init();
            clear();
            clear_screen = 0;
        }

        if ((keypress = wgetch(stdscr)) != ERR) {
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
        plugin_poll();
        if (pl.idx >= 0 && pl.ncanvas == 0) {
            plugin_draw();
            goto frame_done;
        }

        /* Apply rain animations triggered by keywords */
        if (rain_anim_type && time(NULL) < rain_anim_until) {
            for (j = 0; j <= COLS - 1; j += 2) {
                if (rain_anim_type == 1) { /* WAVE: sine wave vertical offset */
                    int wave_offset = (int)(sin((count + j) * 0.3) * rain_anim_intensity);
                    int target = z + wave_offset;
                    if (target > LINES - 2) target = LINES - 2;
                    if (target < y) target = y;
                    for (i = target; i >= y; i--) {
                        if (i + 1 <= LINES) matrix[i + 1][j].val = matrix[i][j].val;
                    }
                    matrix[y][j].val = rand_char();
                } else if (rain_anim_type == 2) { /* ENTER: burst down */
                    if (rand() % 10 < rain_anim_intensity) {
                        matrix[0][j].val = rand_char();
                        spaces[j] = 0;
                    }
                } else if (rain_anim_type == 3) { /* RANDOM: varied effects */
                    int r = rand() % 4;
                    if (r == 0 && rand() % 5 < rain_anim_intensity) { /* random burst */
                        matrix[0][j].val = rand_char();
                    } else if (r == 1) { /* horizontal shift */
                        if (j > 0 && matrix[0][j-2].val != ' ' && matrix[0][j-2].val != -1) {
                            matrix[0][j].val = matrix[0][j-2].val;
                        }
                    } else if (r == 2) { /* clear random */
                        if (rand() % 20 < rain_anim_intensity) {
                            matrix[rand() % LINES][j].val = ' ';
                        }
                    }
                }
            }
        } else if (rain_anim_type) {
            rain_anim_type = 0; /* animation expired */
        }

        for (j = 0; j <= COLS - 1; j += 2) {
            if ((count > updates[j] || asynch == 0) && pause_val == 0) {

                /* I don't like old-style scrolling, yuck */
                if (oldstyle) {
                    for (i = LINES - 1; i >= 1; i--) {
                        matrix[i][j].val = matrix[i - 1][j].val;
                    }
                    random_val = (int) rand() % (randnum + 8) + randmin;

                    if (matrix[1][j].val == 0) {
                        matrix[0][j].val = 1;
                    } else if (matrix[1][j].val == ' '
                             || matrix[1][j].val == -1) {
                        if (spaces[j] > 0) {
                            matrix[0][j].val = ' ';
                            spaces[j]--;
                        } else {

                            /* Random number to determine whether head of next column
                               of chars has a white 'head' on it. */

                            if (!load_spawn_ok()) {
                                matrix[0][j].val = ' ';
                            } else if (((int) rand() % 3) == 1) {
                                matrix[0][j].val = 0;
                            } else {
                                matrix[0][j].val = rand_char();
                            }
                            spaces[j] = (int) rand() % LINES + 1;
                        }
                    } else if (random_val > highnum && matrix[1][j].val != 1) {
                        matrix[0][j].val = ' ';
                    } else {
                        matrix[0][j].val = rand_char();
                    }

                } else { /* New style scrolling (default) */
                    if (matrix[0][j].val == -1 && matrix[1][j].val == ' '
                        && spaces[j] > 0) {
                        spaces[j]--;
                    } else if (matrix[0][j].val == -1
                        && matrix[1][j].val == ' ') {
                        /* Under memory pressure, skip some new streams */
                        if (load_spawn_ok()) {
                            length[j] = (int) rand() % (LINES - 3) + 3;
                            matrix[0][j].val = rand_char();
                        }

                        spaces[j] = (int) rand() % LINES + 1;
                    }
                    i = 0;
                    y = 0;
                    firstcoldone = 0;
                    while (i <= LINES) {

                        /* Skip over spaces */
                        while (i <= LINES && (matrix[i][j].val == ' ' ||
                               matrix[i][j].val == -1)) {
                            i++;
                        }

                        if (i > LINES) {
                            break;
                        }

                        /* Go to the head of this column */
                        z = i;
                        y = 0;
                        while (i <= LINES && (matrix[i][j].val != ' ' &&
                               matrix[i][j].val != -1)) {
                            matrix[i][j].is_head = false;
                            if (changes) {
                                if (rand() % 8 == 0)
                                    matrix[i][j].val = rand_char();
                            }
                            i++;
                            y++;
                        }

                        if (i > LINES) {
                            matrix[z][j].val = ' ';
                            continue;
                        }

                        matrix[i][j].val = rand_char();
                        matrix[i][j].is_head = true;

                        /* If we're at the top of the column and it's reached its
                           full length (about to start moving down), we do this
                           to get it moving.  This is also how we keep segments not
                           already growing from growing accidentally =>
                         */
                        if (y > length[j] || firstcoldone) {
                            matrix[z][j].val = ' ';
                            matrix[0][j].val = -1;
                        }
                        firstcoldone = 1;
                        i++;
                    }
                }
            }
            /* A simple hack */
            if (!oldstyle) {
                y = 1;
                z = LINES;
            } else {
                y = 0;
                z = LINES - 1;
            }
            for (i = y; i <= z; i++) {
                move(i - y, j);

                if (matrix[i][j].val == 0 || (matrix[i][j].is_head && !rainbow)) {
                    if (console || xwindow) {
                        attron(A_ALTCHARSET);
                    }
                    attron(COLOR_PAIR(COLOR_WHITE));
                    if (bold) {
                        attron(A_BOLD);
                    }
                    if (matrix[i][j].val == 0) {
                        if (console || xwindow) {
                            addch(183);
                        } else {
                            addch('&');
                        }
                    } else if (matrix[i][j].val == -1) {
                        addch(' ');
                    } else if (matrix[i][j].val > 127) {
                        /* Katakana: addch() would keep only the low byte */
                        wchar_t head[2] = { matrix[i][j].val, 0 };
                        addwstr(head);
                    } else {
                        addch(matrix[i][j].val);
                    }

                    attroff(COLOR_PAIR(COLOR_WHITE));
                    if (bold) {
                        attroff(A_BOLD);
                    }
                    if (console || xwindow) {
                        attroff(A_ALTCHARSET);
                    }
                } else {
                    if (rainbow) {
                        int randomColor = rand() % 6;

                        switch (randomColor) {
                            case 0:
                                mcolor = COLOR_GREEN;
                                break;
                            case 1:
                                mcolor = COLOR_BLUE;
                                break;
                            case 2:
                                mcolor = COLOR_BLACK;
                                break;
                            case 3:
                                mcolor = COLOR_YELLOW;
                                break;
                            case 4:
                                mcolor = COLOR_CYAN;
                                break;
                            case 5:
                                mcolor = COLOR_MAGENTA;
                                break;
                       }
                    }
                    attron(COLOR_PAIR(mcolor));
                    if (matrix[i][j].val == 1) {
                        if (bold) {
                            attron(A_BOLD);
                        }
                        addch('|');
                        if (bold) {
                            attroff(A_BOLD);
                        }
                    } else {
                        if (console || xwindow) {
                            attron(A_ALTCHARSET);
                        }
                        if (bold == 2 ||
                            (bold == 1 && matrix[i][j].val % 2 == 0)) {
                            attron(A_BOLD);
                        }
                        if (matrix[i][j].val == -1) {
                            addch(' ');
                        } else if (lambda && matrix[i][j].val != ' ') {
                            addstr("λ");
                        } else {
                            /* addch doesn't seem to work with unicode
                             * characters and there was no direct equivalent.
                             * So, construct a c-style string with the character
                             * and print that.
                             */
                            wchar_t char_array[2];
                            char_array[0] = matrix[i][j].val;
                            char_array[1] = 0;
                            addwstr(char_array);
                        }
                        if (bold == 2 ||
                            (bold == 1 && matrix[i][j].val % 2 == 0)) {
                            attroff(A_BOLD);
                        }
                        if (console || xwindow) {
                            attroff(A_ALTCHARSET);
                        }
                    }
                    attroff(COLOR_PAIR(mcolor));
                }
            }
        }

        if (pl.idx >= 0) plugin_overlay(); /* Canvas plugin: scene over the rain */

        //check if -M and/or -L was used
        if (msg && msg[0] != '\0') {
            //Add our message to the screen
            int msg_x = LINES/2;
            int msg_y = COLS/2 - strlen(msg)/2;
            int i = 0;

            //Add space before message
            move(msg_x-1, msg_y-2);
            for (i = 0; i < strlen(msg)+4; i++)
                addch(' ');

            //Write message
            move(msg_x, msg_y-2);
            addch(' ');
            addch(' ');
            addstr(msg);
            addch(' ');
            addch(' ');

            //Add space after message
            move(msg_x+1, msg_y-2);
            for (i = 0; i < strlen(msg)+4; i++)
                addch(' ');
        }

frame_done:
        alerts_tick();
        command_draw();
        if (load_sample() && pulse_theme) pulse_update();
        int delay = update * 10;
        if (load_cpu_factor() > 1.0)
            delay = (int) ((delay < 10 ? 10 : delay) * load_cpu_factor());
        napms(delay);
    }
    finish();
}
