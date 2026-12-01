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

#ifndef GLITCHFALL_H
#define GLITCHFALL_H

/* glitchfall's shared declarations: every source file includes this. Types, macros and the extern globals and
 * functions of src/*.c, so code can live in the file it belongs to (see docs/PLAN.md, A5). */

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

/* Minimal TOML parser for config */
typedef enum { TOML_STR, TOML_INT, TOML_BOOL } toml_type_t;
typedef struct { toml_type_t type; char *s; long i; int b; } toml_val_t;
typedef struct toml_kv { char *k; toml_val_t *v; struct toml_kv *next; } toml_kv_t;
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

/* The pl struct: the running plugin */
typedef struct {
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
} plugin_run_t;

/* The preset themes (themes.c) */
extern const cmatrix_theme_t themes[];
extern const size_t num_themes;
#define NUM_THEMES num_themes

/* Globals, by the file that defines them */
extern int console;
extern int xwindow;
extern int lock;
extern int screensaver;
extern int asynch;
extern int bold;
extern int force;
extern int firstcoldone;
extern int oldstyle;
extern int random_val;
extern int update;
extern int highnum;
extern int mcolor;
extern int rainbow;
extern int lambda;
extern int randnum;
extern int randmin;
extern int pause_val;
extern int classic;
extern int changes;
extern int adaptive;
extern int alerts;
extern int alert_mem;
extern int alert_disk;
extern int alert_temp;
extern int alert_battery;
extern char *theme_name;
extern int cycle_theme;
extern int pulse_theme;
extern double theme_density;
extern int cycle_idx;
extern int quitting;
extern int command_key;
extern int cmd_pending;
extern time_t cmd_since;
extern time_t help_until;
extern char *msg;
extern char *tty;
extern cmatrix **matrix;
extern int *length;
extern int *spaces;
extern int *updates;
#ifndef _WIN32
extern volatile sig_atomic_t signal_status;
#endif
extern int rain_anim_type;
extern time_t rain_anim_until;
extern int rain_anim_intensity;
extern int clear_screen;
extern const size_t num_themes;
extern double load_cpu;
extern double load_avail;
extern plugin_run_t pl;
extern plugin_t plugins[MAX_PLUGINS];
extern int num_plugins;
extern scene_t scenes[MAX_SCENES];
extern int num_scenes;
extern char pl_canvas[MAX_ROWS][ROW_BYTES], pl_next_canvas[MAX_ROWS][ROW_BYTES];
extern char flash_text[128];
extern time_t flash_until;
extern int picker_open;
extern char keypad_buf[32];
extern int keypad_len;
extern time_t keypad_until;
extern time_t alert_until;
extern int alert_saved_color;

/* Functions */
int va_system(char *str, ...);
void finish(void);
void c_die(char *msg, ...);
void usage(void);
void version(void);
void *nmalloc(size_t howmuch);
void var_init();
void sighandler(int s);
void resize_screen(void);
void charset_init(void);
int rand_char(void);
void rain_anim_trigger(const char *buf);
int load_sample(void);
double load_cpu_factor(void);
int load_spawn_ok(void);
int theme_index(const char *name);
void theme_apply(int idx, int reset);
void theme_next(void);
void theme_prev(void);
void pulse_update(void);
int cmdkey_parse(const char *s);
const char *cmdkey_name(int k, char *buf, size_t size);
const char *cmdkey_in_use(int k);
char *toml_trim(char *s);
toml_val_t* toml_parse_val(char *s);
toml_kv_t* toml_parse(const char *path);
toml_val_t* toml_get(toml_kv_t *t, const char *k);
long toml_get_int(toml_kv_t *t, const char *k, long d);
const char* toml_get_str(toml_kv_t *t, const char *k, const char *d);
int toml_get_bool(toml_kv_t *t, const char *k, int d);
void toml_free(toml_kv_t *t);
void toml_write_int(FILE *f, const char *k, long v);
void toml_write_str(FILE *f, const char *k, const char *v);
void toml_write_bool(FILE *f, const char *k, int v);
void config_get_path(char *buf, size_t size);
void config_mkdir(void);
void config_migrate_from_cmatrix(void);
int config_load(cmatrix_config_t *config);
int config_save(const cmatrix_config_t *config);
void config_apply(cmatrix_config_t *config);
void setup_sane_tty(void);
int setup_read_key(void);
void setup_command_key(cmatrix_config_t *config);
void setup_interactive(void);
void setup_show_reminder(void);
void scenes_load(toml_kv_t *t);
const scene_t *scene_by_key(int k);
const scene_t *scene_by_word(const char *word);
int ends_with_word(const char *buf, const char *word);
void plugin_scan_dir(const char *base);
int plugin_cmp(const void *a, const void *b);
void plugin_scan(void);
void plugin_send(const char *fmt, ...);
void plugin_stop(void);
void plugin_start(int idx);
void config_reload(int quiet);
void plugin_line(char *line);
void plugin_send_key(int k);
void rainctl_scene(const char *scene);
void plugin_poll(void);
void plugin_word(const char *buf);
void put_glyph(int x, int y, unsigned frame);
void put_centered(int y, int x0, int w, const char *text);
void plugin_draw(void);
void plugin_overlay(void);
void flash_msg(const char *text);
void plugin_toggle(int idx);
int command_help(const char **lines, char store[][64], int max);
int picker_lines(const char **lines, char store[][64], int max);
void speed_next(void);
void density_next(void);
void command_run(int k);
void picker_key(int k);
void draw_box(const char **lines, int n, int erase);
int esc_sequence(void);
void command_draw(void);
int disk_pct(const char *path);
int read_first_int(const char *path, long *out);
void alert_read(alert_reading_t *r);
int alert_bits(const alert_reading_t *r, int held, char *why, size_t n);
void alerts_tick(void);
void parse_options(int argc, char *argv[], cmatrix_config_t *saved_config, int *do_setup, const char **start_plugin);
void handle_key(int keypress);
void rain_tick(void);
void rain_frame(void);
void curses_start(void);

#endif /* GLITCHFALL_H */
