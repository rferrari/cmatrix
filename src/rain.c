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

/* the rain itself: character set, streams and the keyword animations */

#include "glitchfall.h"

/* Character range for the active character set */
void charset_init(void) {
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
int rand_char(void) {
    if (classic == 2) return "0123456789ABCDEF"[rand() % 16];
    return (int) rand() % randnum + randmin;
}

/* Rain animation state triggered by keywords on Enter */
int rain_anim_type = 0;      /* 0=none, 1=wave, 2=enter, 3=random */
time_t rain_anim_until = 0;
int rain_anim_intensity = 0;
int clear_screen = 0;

/* Keyword detection and rain animation trigger */
void rain_anim_trigger(const char *buf) {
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

/* Frame counter for asynchronous scroll: 1..4, advanced once per main-loop pass */
static int count = 0;

void rain_tick(void) {
    count++;
    if (count > 4) {
        count = 1;
    }
}

/* One frame of rain: the keyword animations, then every column's stream, then the -M message.
 * y and z keep their values between frames: the wave animation reads the last ones (as it always has). */
void rain_frame(void) {
    int i, j;
    static int y, z;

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
}
