#include "gmk67ctl.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/* ---- macros ----
 * 576-byte area: bytes 0..399 = 200 u16 LE offsets (slot -> body),
 * bodies start at 400, end before the aa 55 trailer (174 bytes total).
 * Body: [n_items, 0 x 9] then items: event [usage, 0xb0 down / 0x30 up],
 * delay [lo, hi, 0, 0x50, 0, 0] ms; events and delays must alternate. */

#define MACRO_BASE 400
#define MACRO_END 574
#define MIN_DELAY 10

static int text_to_events(const char *text, uint8_t ev[1024][2], int *n)
{
    *n = 0;
    int i = 0;
    const char *T = text;
    while (T[i]) {
        unsigned char ch = T[i];
        int usage = 0, shift = 0;
        if (ch == '\\' && T[i + 1] == '{') {
            /* \{ types a literal brace ({ introduces a token) */
            usage = 0x2f;
            shift = 1;
            i++; /* skip the '{'; the i++ at tap ends the character */
            goto tap;
        }
        if (ch == '{') {
            const char *c = strchr(T + i + 1, '}');
            if (c) {
                char name[32];
                int len = (int)(c - T - i - 1);
                if (len >= 0 && len < (int)sizeof name) {
                    for (int k = 0; k < len; k++)
                        name[k] = toupper((unsigned char)T[i + 1 + k]);
                    name[len] = 0;
                    static const struct { const char *n; int u; } SP[] = {
                        { "ENTER", 0x28 }, { "TAB", 0x2b }, { "ESC", 0x29 },
                        { "BACKSPACE", 0x2a }, { "SPACE", 0x2c },
                        { "DEL", 0x4c }, { "UP", 0x52 }, { "DOWN", 0x51 },
                        { "LEFT", 0x50 }, { "RIGHT", 0x4f },
                        { "CTRL", 0xe0 }, { "SHIFT", 0xe1 }, { "ALT", 0xe2 },
                        { "WIN", 0xe3 },
                    };
                    const int nsp = sizeof SP / sizeof SP[0];
                    for (int k = 0; k < nsp; k++)
                        if (!strcmp(name, SP[k].n)) {
                            usage = SP[k].u;
                            i = (int)(c - T);
                            goto tap;
                        }
                }
            }
            err("bad macro token at '%s'\n", T + i);
            return -1;
        }
        if (ch >= 'a' && ch <= 'z') {
            usage = 0x04 + (ch - 'a');
            shift = 0;
        } else if (ch >= 'A' && ch <= 'Z') {
            usage = 0x04 + (ch - 'A');
            shift = 1;
        } else if (ch >= '1' && ch <= '9')
            usage = 0x1e + (ch - '1');
        else if (ch == '0')
            usage = 0x27;
        else {
            static const struct { char c; int u; int sh; } P[] = {
                { ' ', 0x2c, 0 }, { '-', 0x2d, 0 }, { '=', 0x2e, 0 },
                { '[', 0x2f, 0 }, { ']', 0x30, 0 }, { '\\', 0x31, 0 },
                { ';', 0x33, 0 }, { '\'', 0x34, 0 }, { '`', 0x35, 0 },
                { ',', 0x36, 0 }, { '.', 0x37, 0 }, { '/', 0x38, 0 },
                { '!', 0x1e, 1 }, { '@', 0x1f, 1 }, { '#', 0x20, 1 },
                { '$', 0x21, 1 }, { '%', 0x22, 1 }, { '^', 0x23, 1 },
                { '&', 0x24, 1 }, { '*', 0x26, 1 }, { '(', 0x27, 1 },
                { ')', 0x27, 1 }, { '_', 0x2d, 1 }, { '+', 0x2e, 1 },
                { '}', 0x30, 1 }, { '|', 0x31, 1 },
                { ':', 0x33, 1 }, { '"', 0x34, 1 }, { '~', 0x35, 1 },
                { '<', 0x36, 1 }, { '>', 0x37, 1 }, { '?', 0x38, 1 },
            };
            int found = 0;
            const int np = sizeof P / sizeof P[0];
            for (int k = 0; k < np; k++)
                if (P[k].c == ch) {
                    usage = P[k].u;
                    shift = P[k].sh;
                    found = 1;
                    break;
                }
            if (!found) {
                err("cannot encode char '%c' in macro\n", ch);
                return -1;
            }
        }
tap:
        if (*n + 4 > 1024) {
            err("macro too long\n");
            return -1;
        }
        if (shift) {
            ev[(*n)++][0] = 0xe1; ev[(*n) - 1][1] = 0xb0;
        }
        ev[(*n)++][0] = usage; ev[(*n) - 1][1] = 0xb0;
        ev[(*n)++][0] = usage; ev[(*n) - 1][1] = 0x30;
        if (shift) {
            ev[(*n)++][0] = 0xe1; ev[(*n) - 1][1] = 0x30;
        }
        i++;
    }
    return 0;
}

static int build_macro_area(uint8_t area[AREA], const char *texts[64],
                            int delays[64], int nslots)
{
    memset(area, 0, AREA);
    int pos = MACRO_BASE;
    for (int s = 0; s < nslots; s++) {
        uint8_t ev[1024][2];
        int n = 0;
        if (text_to_events(texts[s], ev, &n))
            return -1;
        int items = 0, len = 10;
        for (int k = 0; k < n; k++) {
            if (k) {
                len += 6;
                items++;
            }
            len += 2;
            items++;
        }
        if (items > 255) {
            err("macro %d: too many items\n", s);
            return -1;
        }
        if (pos + len > MACRO_END) {
            err("macro space full (174 bytes)\n");
            return -1;
        }
        area[s * 2] = pos & 0xff;
        area[s * 2 + 1] = (pos >> 8) & 0xff;
        area[pos] = (uint8_t)items;
        pos += 10;  /* header: count byte + 9 reserved zero bytes */
        for (int k = 0; k < n; k++) {
            if (k) {
                int d = delays[s] > MIN_DELAY ? delays[s] : MIN_DELAY;
                area[pos++] = d & 0xff;
                area[pos++] = (d >> 8) & 0xff;
                area[pos++] = 0;
                area[pos++] = 0x50;
                area[pos++] = 0;
                area[pos++] = 0;
            }
            area[pos++] = ev[k][0];
            area[pos++] = ev[k][1];
        }
    }
    area[AREA - 2] = 0xaa;
    area[AREA - 1] = 0x55;
    return 0;
}

int send_macro(const char *texts[64], int delays[64], int nslots)
{
    uint8_t area[AREA];
    if (build_macro_area(area, texts, delays, nslots))
        return 1;
    int rc = 0;
    if (hid_send((const uint8_t[]){ 0x04, 0x19 }, 2))
        rc = 1;
    else if (send_pages(0x15, area))
        rc = 1;
    /* always close the macro transaction, even when a report failed */
    if (hid_send((const uint8_t[]){ 0x04, 0x02 }, 2))
        rc = 1;
    return rc;
}

/* The macro options as parsed from the command line. */
struct macro_opts {
    const char *texts[64];
    int delays[64];
    int nslots;
};

/* Parse the options of `macro` into o. Returns 1 on a bad option. */
static int parse_macro_args(int argc, char **argv, struct macro_opts *o)
{
    int i = 1;
    while (i < argc) {
        if (is_opt(argv[i], "-k", "--key")) {
            const char *k = opt_value(&i, argc, argv, "-k");
            if (!k)
                return 1;
            if (key_index(k) < 0)
                return unknown_key(k);
            /* -t must follow */
            if (i + 2 >= argc || !is_opt(argv[i + 1], "-t", "--text")) {
                err("-k needs a following -t/--text '<text>'\n");
                return 1;
            }
            if (o->nslots >= 64) {
                err("too many macros (max 64)\n");
                return 1;
            }
            o->texts[o->nslots] = argv[i + 2];
            o->delays[o->nslots] = 0;
            o->nslots++;
            i += 2;
        } else if (is_opt(argv[i], "-t", "--text")) {
            err("-t must follow -k\n");
            return 1;
        } else if (is_opt(argv[i], "-d", "--delay")) {
            if (!o->nslots) {
                err("-d must follow -k\n");
                return 1;
            }
            int d;
            if (opt_int(&i, argc, argv, "-d", &d))
                return 1;
            if (d < 0 || d > 65535) {
                err("delay out of range (0-65535)\n");
                return 1;
            }
            o->delays[o->nslots - 1] = d;
        } else {
            return bad_opt("macro", argv[i]);
        }
        i++;
    }
    return 0;
}

int cmd_macro(const char *dev, int argc, char **argv)
{
    struct macro_opts o;
    memset(&o, 0, sizeof o);
    if (parse_macro_args(argc, argv, &o))
        return 1;
    if (!o.nslots) {
        err("macro needs -k <key> -t '<text>'\n");
        return 1;
    }
    fd = open_keyboard(dev);
    if (fd < 0)
        return 1;
    if (send_macro(o.texts, o.delays, o.nslots))
        return 1;
    say("macro: %d macro(s) written (slots 0..%d)\n", o.nslots,
        o.nslots - 1);
    say("bind a key with: gmk67ctl remap -l top -k <key>=macro:<slot>\n");
    return 0;
}
