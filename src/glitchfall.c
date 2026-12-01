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
