#include "gmk67ctl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/* ---------------- tables ---------------- */

const struct key_def KEYS[] = {
    { "esc", 1 },
    { "1", 20 }, { "2", 21 }, { "3", 22 }, { "4", 23 }, { "5", 24 },
    { "6", 25 }, { "7", 26 }, { "8", 27 }, { "9", 28 }, { "0", 29 },
    { "-", 30 }, { "=", 31 }, { "backspace", 103 },
    { "tab", 37 },
    { "q", 38 }, { "w", 39 }, { "e", 40 }, { "r", 41 }, { "t", 42 },
    { "y", 43 }, { "u", 44 }, { "i", 45 }, { "o", 46 }, { "p", 47 },
    { "[", 48 }, { "]", 49 }, { "\\", 67 }, { "del", 119 },
    { "caps", 55 },
    { "a", 56 }, { "s", 57 }, { "d", 58 }, { "f", 59 }, { "g", 60 },
    { "h", 61 }, { "j", 62 }, { "k", 63 }, { "l", 64 }, { ";", 65 },
    { "'", 66 }, { "enter", 85 }, { "pgup", 118 },
    { "lshift", 73 },
    { "z", 74 }, { "x", 75 }, { "c", 76 }, { "v", 77 }, { "b", 78 },
    { "n", 79 }, { "m", 80 }, { ",", 81 }, { ".", 82 }, { "/", 83 },
    { "rshift", 84 }, { "up", 101 }, { "pgdn", 121 },
    { "lctrl", 91 }, { "win", 92 }, { "lalt", 93 }, { "space", 94 },
    { "ralt", 95 }, { "fn", 96 },
    { "left", 99 }, { "down", 100 }, { "right", 102 },
};
const int NKEYS = sizeof KEYS / sizeof KEYS[0];
const struct effect_def EFFECTS[] = {
    { "static", 1 }, { "single-on", 2 }, { "single-off", 3 },
    { "glittering", 4 }, { "falling", 5 }, { "colorful", 6 },
    { "breath", 7 }, { "spectrum", 8 }, { "outward", 9 },
    { "scrolling", 10 }, { "rolling", 11 }, { "rotating", 12 },
    { "explode", 13 }, { "launch", 14 }, { "ripples", 15 },
    { "flowing", 16 }, { "pulsating", 17 }, { "tilt", 18 },
    { "shuttle", 19 }, { "off", 0 },
};
const int NEFFECTS = sizeof EFFECTS / sizeof EFFECTS[0];

/* The keyboard's factory-default lighting (static, white, brightness 16,
 * speed 11), as applied after reset. */
const struct light_state LIGHT_FACTORY = {
    .effect = 1, .rgb = { 255, 255, 255 }, .brightness = 16, .speed = 11
};
static const struct usage_def USAGES[] = {
    { "esc", 0x29, 0 }, { "tab", 0x2b, 0 }, { "enter", 0x28, 0 },
    { "space", 0x2c, 0 }, { "backspace", 0x2a, 0 }, { "delete", 0x4c, 0 },
    { "insert", 0x49, 0 }, { "home", 0x4a, 0 }, { "end", 0x4d, 0 },
    { "pgup", 0x4b, 0 }, { "pgdn", 0x4e, 0 }, { "printscreen", 0x46, 0 },
    { "scrolllock", 0x47, 0 }, { "pause", 0x48, 0 }, { "caps", 0x39, 0 },
    { "up", 0x52, 0 }, { "down", 0x51, 0 }, { "left", 0x50, 0 },
    { "right", 0x4f, 0 },
    { "lctrl", 0xe0, 0 }, { "lshift", 0xe1, 0 }, { "lalt", 0xe2, 0 },
    { "win", 0xe3, 0 }, { "rctrl", 0xe4, 0 }, { "rshift", 0xe5, 0 },
    { "ralt", 0xe6, 0 }, { "menu", 0x65, 0 },
    { "f1", 0x3a, 0 }, { "f2", 0x3b, 0 }, { "f3", 0x3c, 0 }, { "f4", 0x3d, 0 },
    { "f5", 0x3e, 0 }, { "f6", 0x3f, 0 }, { "f7", 0x40, 0 }, { "f8", 0x41, 0 },
    { "f9", 0x42, 0 }, { "f10", 0x43, 0 },
    { "f11", 0x44, 0 }, { "f12", 0x45, 0 },
    { "volup", 0xe9, 1 }, { "voldown", 0xea, 1 }, { "mute", 0xe2, 1 },
    { "playpause", 0xcd, 1 }, { "stop", 0xb7, 1 },
    { "prev", 0xb6, 1 }, { "next", 0xb5, 1 }, { "calc", 0x192, 1 },
    { "email", 0x18a, 1 }, { "mediaplayer", 0x183, 1 },
    { "browserhome", 0x223, 1 }, { "browserrefresh", 0x227, 1 },
    { "browserstop", 0x226, 1 }, { "browserback", 0x224, 1 },
    { "browserforward", 0x225, 1 }, { "favorites", 0x22a, 1 },
    { "search", 0x221, 1 },
    { "a", 0x04, 0 }, { "b", 0x05, 0 }, { "c", 0x06, 0 }, { "d", 0x07, 0 },
    { "e", 0x08, 0 }, { "f", 0x09, 0 }, { "g", 0x0a, 0 }, { "h", 0x0b, 0 },
    { "i", 0x0c, 0 }, { "j", 0x0d, 0 }, { "k", 0x0e, 0 }, { "l", 0x0f, 0 },
    { "m", 0x10, 0 }, { "n", 0x11, 0 }, { "o", 0x12, 0 }, { "p", 0x13, 0 },
    { "q", 0x14, 0 }, { "r", 0x15, 0 }, { "s", 0x16, 0 }, { "t", 0x17, 0 },
    { "u", 0x18, 0 }, { "v", 0x19, 0 }, { "w", 0x1a, 0 }, { "x", 0x1b, 0 },
    { "y", 0x1c, 0 }, { "z", 0x1d, 0 },
    { "1", 0x1e, 0 }, { "2", 0x1f, 0 }, { "3", 0x20, 0 }, { "4", 0x21, 0 },
    { "5", 0x22, 0 }, { "6", 0x23, 0 }, { "7", 0x24, 0 }, { "8", 0x25, 0 },
    { "9", 0x26, 0 }, { "0", 0x27, 0 },
};
static const int NUSAGES = sizeof USAGES / sizeof USAGES[0];
int key_index(const char *name)
{
    for (int i = 0; i < NKEYS; i++)
        if (!strcasecmp(KEYS[i].name, name))
            return KEYS[i].idx;
    return -1;
}

const char *key_name_by_index(int idx)
{
    for (int i = 0; i < NKEYS; i++)
        if (KEYS[i].idx == idx)
            return KEYS[i].name;
    return NULL;
}

const struct effect_def *effect_by_name(const char *name)
{
    for (int i = 0; i < NEFFECTS; i++)
        if (!strcasecmp(EFFECTS[i].name, name))
            return &EFFECTS[i];
    return NULL;
}

const char *effect_name_by_id(int id)
{
    for (int i = 0; i < NEFFECTS; i++)
        if (EFFECTS[i].id == id)
            return EFFECTS[i].name;
    return NULL;
}

/* Parse an effect as an id (0-19) or a name; *out receives the id.
 * Returns 0 on success, -1 on failure (unknown id or name). */
int parse_effect(const char *s, int *out)
{
    int e;
    if (parse_int(s, &e) == 0 && e >= 0 && e <= 19) {
        *out = e;
        return 0;
    }
    const struct effect_def *def = effect_by_name(s);
    if (def) {
        *out = def->id;
        return 0;
    }
    return -1;
}

const struct usage_def *usage_by_name(const char *name)
{
    for (int i = 0; i < NUSAGES; i++)
        if (!strcasecmp(USAGES[i].name, name))
            return &USAGES[i];
    return NULL;
}
const struct color_def COLORS[] = {
    { "red",     { 255,   0,   0 } },  /* #ff0000 */
    { "orange",  { 255, 122,   0 } },  /* #ff7a00 */
    { "yellow",  { 255, 208,   0 } },  /* #ffd000 */
    { "green",   {   0, 255,   0 } },  /* #00ff00 */
    { "cyan",    {   0, 255, 208 } },  /* #00ffd0 */
    { "blue",    {   0, 162, 255 } },  /* #00a2ff */
    { "indigo",  {   0,   0, 255 } },  /* #0000ff */
    { "purple",  { 128,   0, 255 } },  /* #8000ff */
    { "magenta", { 255,   0, 255 } },  /* #ff00ff */
    { "pink",    { 255,   0, 128 } },  /* #ff0080 */
    { "white",   { 255, 255, 255 } },  /* #ffffff */
    { "black",   {   0,   0,   0 } },  /* #000000 */
};
const int NCOLORS = sizeof COLORS / sizeof COLORS[0];
static const struct color_def *color_by_name(const char *name)
{
    for (int i = 0; i < NCOLORS; i++)
        if (!strcasecmp(COLORS[i].name, name))
            return &COLORS[i];
    return NULL;
}

const char *color_name_by_rgb(int r, int g, int b)
{
    for (int i = 0; i < NCOLORS; i++)
        if (COLORS[i].rgb[0] == r && COLORS[i].rgb[1] == g &&
            COLORS[i].rgb[2] == b)
            return COLORS[i].name;
    return NULL;
}
int parse_color(const char *s, int rgb[3])
{
    const struct color_def *c = color_by_name(s);
    if (c) {
        rgb[0] = c->rgb[0];
        rgb[1] = c->rgb[1];
        rgb[2] = c->rgb[2];
        return 0;
    }
    if (s[0] == '#') {
        const char *h = s + 1;
        size_t n = strlen(h);
        unsigned int r, g, b;
        if (n == 6 && sscanf(h, "%02x%02x%02x", &r, &g, &b) == 3) {
            rgb[0] = r;
            rgb[1] = g;
            rgb[2] = b;
            return 0;
        }
        if (n == 3 && sscanf(h, "%1x%1x%1x", &r, &g, &b) == 3) {
            rgb[0] = r * 17;
            rgb[1] = g * 17;
            rgb[2] = b * 17;
            return 0;
        }
    }
    /* the trailing %c fails the match when anything follows the third
     * component, so "255,0,0abc" is rejected instead of truncated */
    char extra;
    if (sscanf(s, "%d,%d,%d%c", &rgb[0], &rgb[1], &rgb[2], &extra) != 3)
        goto bad;
    for (int i = 0; i < 3; i++)
        if (rgb[i] < 0 || rgb[i] > 255)
            goto bad;
    return 0;
bad:
    err("bad color '%s' (use R,G,B, #RRGGBB, or a name from "
        "`gmk67ctl colors`)\n", s);
    return -1;
}
