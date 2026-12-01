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

/* main(): start-up, options, the main loop; the lifecycle helpers and the globals */

#include "glitchfall.h"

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

/* Start curses on the terminal (or -t tty): TERM for -f, the clean screen, input modes, signals, the console font
 * for -l, and the colour pairs. */
void curses_start(void) {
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
}

int main(int argc, char *argv[]) {
    int i, keypress;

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

    parse_options(argc, argv, &saved_config, &do_setup, &start_plugin);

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

    curses_start();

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

        rain_tick();

        if (clear_screen) {
            /* New streams from the top, as after a resize (blanking the cells and zeroing the stream
             * lengths stopped the rain for good: CodeRabbit) */
            var_init();
            clear();
            clear_screen = 0;
        }

        if ((keypress = wgetch(stdscr)) != ERR)
            handle_key(keypress);
        plugin_poll();
        if (pl.idx >= 0 && pl.ncanvas == 0)
            plugin_draw(); /* bars mode: the plugin takes the whole screen */
        else
            rain_frame();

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
