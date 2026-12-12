#include "gmk67ctl.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Fill the 576-byte per-key area: every slot is written, using the base
 * color for keys without a custom entry and the custom color for the rest.
 * The aa 55 trailer is added by write_area. */
static void build_perkey_area(int colors[NPERKEY][3], int have[NPERKEY],
                              const int base_rgb[3], uint8_t area[AREA])
{
    memset(area, 0, AREA);
    for (int i = 0; i < NPERKEY; i++) {
        const int *c = have[i] ? colors[i] : base_rgb;
        area[i * 4] = (uint8_t)i;
        area[i * 4 + 1] = c[0];
        area[i * 4 + 2] = c[1];
        area[i * 4 + 3] = c[2];
    }
}

/* The light page that switches the keyboard to per-key custom mode (0x80). */
static void build_perkey_mode_page(int brightness, uint8_t page[RS])
{
    page[0] = 0x80;
    page[8] = 1;
    page[9] = brightness;
    page[10] = 0x0f;
    page[14] = 0xaa;
    page[15] = 0x55;
}

int send_perkey(int colors[NPERKEY][3], int have[NPERKEY], int brightness,
                const int base_rgb[3])
{
    uint8_t area[AREA] = { 0 };
    build_perkey_area(colors, have, base_rgb, area);
    if (write_perkey_area(area))
        return 1;

    /* switch to per-key custom mode (0x80) */
    uint8_t page[RS] = { 0 };
    build_perkey_mode_page(brightness, page);
    return send_light_page(page);
}

/* Apply per-key colors to the keyboard and remember them as the last
 * per-key state. Returns 1 on failure. */
int apply_perkey(int colors[NPERKEY][3], int have[NPERKEY],
                 int brightness, const int base[3])
{
    if (send_perkey(colors, have, brightness, base))
        return 1;
    if (save_perkey(colors, have, brightness, base))
        return 1;
    return 0;
}

/* The per-key options as parsed from the command line. */
struct perkey_opts {
    int colors[NPERKEY][3];
    int have[NPERKEY];
    int brightness;
    int have_bright;
    int base[3];
    int have_base;
    int new_keys;
};

/* Parse the options of `light per-key` into o. Returns 1 on a bad option. */
static int parse_perkey_args(int argc, char **argv, struct perkey_opts *o)
{
    int i = 1;
    while (i < argc) {
        if (is_opt(argv[i], "-k", "--key")) {
            /* -k takes one or more key[,key...]=color tokens, separated
             * by spaces and/or spread across several arguments:
             *     gmk67ctl light per-key -k a=red b=blue
             *     gmk67ctl light per-key -k "a=red b=blue"
             *     gmk67ctl light per-key -k a,c=#ffffff enter=#cccccc
             * A key may be a ','-separated list sharing one color
             * (a,c=red). Space is the token separator; ',' after '=' is
             * a color separator (R,G,B). */
            i++;
            int got = 0;
            /* keep reading tokens while the argument is not option-like:
             * option forms never contain '=', so the '-' key's token
             * ("-=red") is still recognized; a bare option (-b, --all)
             * ends the list */
            while (i < argc && (argv[i][0] != '-' || strchr(argv[i], '='))) {
                char buf[1024];
                int len = snprintf(buf, sizeof buf, "%s", argv[i]);
                if (len < 0 || len >= (int)sizeof buf) {
                    err("per-key token list too long (max %d characters)\n",
                        (int)sizeof buf - 1);
                    return 1;
                }
                char *save = NULL;
                for (char *tok = strtok_r(buf, " \t", &save); tok;
                     tok = strtok_r(NULL, " \t", &save)) {
                    /* split on the LAST '=': the key part comes first */
                    char *eq = strrchr(tok, '=');
                    if (!eq) {
                        err("'%s' needs "
                            "key[,key...]=R,G,B|#RRGGBB|name\n", tok);
                        return 1;
                    }
                    *eq = 0;
                    int c[3];
                    if (parse_color(eq + 1, c))
                        return 1;
                    /* the key part may be a list of keys separated by
                     * ',' (e.g. a,c=red); the color part after '=' may
                     * still use ',' for R,G,B because we split on the
                     * last '=' first */
                    char *start = tok;
                    /* <= so an empty key part ("=red", "a,=red") is
                     * still checked and rejected by key_index() */
                    while (start <= eq) {
                        char *sep = memchr(start, ',', eq - start);
                        char *end = sep ? sep : eq;
                        char key[32];
                        if (end - start >= (int)sizeof key) {
                            err("key name too long in '%s'\n", tok);
                            return 1;
                        }
                        snprintf(key, sizeof key, "%.*s",
                                 (int)(end - start), start);
                        int idx = key_index(key);
                        if (idx < 0) {
                            return unknown_key(key);
                        }
                        memcpy(o->colors[idx], c, sizeof c);
                        o->have[idx] = 1;
                        o->new_keys++;
                        if (!sep)
                            break;
                        start = sep + 1;
                    }
                    got = 1;
                }
                i++;
            }
            if (!got) {
                err("-k needs "
                    "key[,key...]=R,G,B|#RRGGBB|name\n");
                return 1;
            }
            continue;
        } else if (!strcmp(argv[i], "--all")) {
            const char *v = opt_value(&i, argc, argv, "--all");
            if (!v)
                return 1;
            int c[3];
            if (parse_color(v, c))
                return 1;
            for (int k = 0; k < NKEYS; k++) {
                memcpy(o->colors[KEYS[k].idx], c, sizeof c);
                o->have[KEYS[k].idx] = 1;
            }
            o->new_keys = 1;
        } else if (is_opt(argv[i], "-b", "--brightness")) {
            int b;
            if (opt_int(&i, argc, argv, "--brightness", &b))
                return 1;
            if (b < 0 || b > 16) {
                err("brightness out of range (0-16)\n");
                return 1;
            }
            o->brightness = b;
            o->have_bright = 1;
        } else if (!strcmp(argv[i], "--base")) {
            /* color the non-custom keys are filled with, overriding
             * the default (last main light color) */
            const char *v = opt_value(&i, argc, argv, "--base");
            if (!v)
                return 1;
            int c[3];
            if (parse_color(v, c))
                return 1;
            o->base[0] = c[0];
            o->base[1] = c[1];
            o->base[2] = c[2];
            o->have_base = 1;
        } else {
            /* the subcommand is 'light per-key', but cmd is 'light' */
            return bad_opt("per-key", argv[i]);
        }
        i++;
    }
    return 0;
}

/* Fill the per-key brightness/base that were not given on the command
 * line: the last saved per-key state first, else the last main light
 * state (factory white when none is saved). */
static void resolve_perkey_state(struct perkey_opts *o, int prev_n,
                                 int prev_bright, int prev_has_base,
                                 const int prev_base[3])
{
    if (!o->have_bright) {
        if (prev_n > 0)
            o->brightness = prev_bright;
        else {
            struct light_state st;
            if (load_light_state(&st) == 0)
                o->brightness = st.brightness;
        }
    }
    if (!o->have_base) {
        if (prev_has_base)
            memcpy(o->base, prev_base, sizeof o->base);
        else {
            struct light_state st;
            if (load_light_state(&st) == 0)
                memcpy(o->base, st.rgb, sizeof o->base);
            else
                o->base[0] = o->base[1] = o->base[2] = 255;
        }
    }
}

int cmd_perkey(const char *dev, int argc, char **argv)
{
    struct perkey_opts o;
    memset(&o, 0, sizeof o);
    /* Start from the previously saved per-key state so a new run keeps
     * the colors set by earlier per-key runs; new -k/--all keys
     * overwrite them. */
    int prev_n = 0, prev_bright = 15, prev_has_base = 0;
    int prev_base[3] = { 0 };
    prev_n = load_perkey(o.colors, o.have, &prev_bright, &prev_has_base,
                         prev_base);
    if (parse_perkey_args(argc, argv, &o))
        return 1;
    if (!o.new_keys) {
        err("per-key needs at least one -k "
            "key[,key...]=R,G,B|#RRGGBB|name or --all\n");
        return 1;
    }
    fd = open_keyboard(dev);
    if (fd < 0)
        return 1;
    /* Without an explicit --brightness, keep the previous per-key
     * brightness so a new run does not reset it; else fall back to the
     * last main-light brightness. */
    resolve_perkey_state(&o, prev_n, prev_bright, prev_has_base, prev_base);
    o.brightness = clampi(o.brightness, 0, 16);
    if (apply_perkey(o.colors, o.have, o.brightness, o.base))
        return 1;
    say("per-key: saved and switched to per-key mode\n");
    return 0;
}
