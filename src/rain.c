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
