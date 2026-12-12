#include "gmk67ctl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static void fill_table(uint8_t table[AREA], int idx, uint8_t type,
                       uint8_t a, uint8_t b)
{
    table[idx * 4] = type;
    table[idx * 4 + 1] = a;
    table[idx * 4 + 2] = b;
    table[idx * 4 + 3] = 0;
}

/* remap: -l top|fn, -k key=target (repeatable)
 * target: key name | media name | macro:N | none
 * NOTE: writing a layer table replaces the whole table; unlisted keys
 * go back to default. */
int write_layer(int cmd_byte, uint8_t table[AREA])
{
    return write_area((uint8_t)cmd_byte, table);
}

int send_remap(int fn_layer, const char *pairs[], int np)
{
    uint8_t table[AREA] = { 0 };
    int nmedia = 0, nmacro = 0;
    for (int p = 0; p < np; p++) {
        const char *eq = strrchr(pairs[p], '=');
        if (!eq) {
            err("bad remap pair '%s' (need key=target)\n", pairs[p]);
            return 1;
        }
        char key[32];
        snprintf(key, sizeof key, "%.*s", (int)(eq - pairs[p]), pairs[p]);
        int idx = key_index(key);
        if (idx < 0) {
            return unknown_key(key);
        }
        const char *target = eq + 1;
        if (!strcasecmp(target, "none")) {
            /* leave zeroed = default */
            continue;
        }
        if (!strncasecmp(target, "macro:", 6)) {
            char *end;
            long slot = strtol(target + 6, &end, 10);
            /* macro only creates slots 0..63 (see parse_macro_args);
             * higher slots would bind to an always-zero offset */
            if (end == target + 6 || *end != 0 || slot < 0 || slot > 63) {
                err("macro slot out of range (0-63)\n");
                return 1;
            }
            fill_table(table, idx, 6, 0, (uint8_t)slot);
            nmacro++;
            continue;
        }
        const struct usage_def *u = usage_by_name(target);
        if (u) {
            if (u->media) {
                fill_table(table, idx, 3, (uint8_t)(u->usage & 0xff),
                           (uint8_t)(u->usage >> 8));
                nmedia++;
            } else
                fill_table(table, idx, 2, 0, (uint8_t)u->usage);
        } else {
            err("unknown target '%s' (key, media, macro:N)\n", target);
            return 1;
        }
    }
    if (write_layer(fn_layer ? 0x27 : 0x11, table))
        return 1;
    if (nmedia)
        say("note: media entries are ignored by stock firmware "
            "HFD801 V1.00 (only key->key remap is effective)\n");
    if (nmacro)
        say("note: macro bindings are ignored by stock firmware "
            "HFD801 V1.00 (only key->key remap is effective)\n");
    return 0;
}

/* The remap options as parsed from the command line. */
struct remap_opts {
    int fn_layer;
    const char *pairs[256];
    int np;
};

/* Parse the options of `remap` into o. Returns 1 on a bad option. */
static int parse_remap_args(int argc, char **argv, struct remap_opts *o)
{
    int i = 1;
    while (i < argc) {
        if (is_opt(argv[i], "-l", "--layer")) {
            const char *v = opt_value(&i, argc, argv, "-l");
            if (!v)
                return 1;
            if (!strcasecmp(v, "fn"))
                o->fn_layer = 1;
            else if (!strcasecmp(v, "top"))
                o->fn_layer = 0;
            else {
                err("-l needs top|fn\n");
                return 1;
            }
        } else if (is_opt(argv[i], "-k", "--key")) {
            if (o->np >= 256) {
                err("too many remap pairs (max 256)\n");
                return 1;
            }
            const char *v = opt_value(&i, argc, argv, "-k");
            if (!v)
                return 1;
            o->pairs[o->np++] = v;
        } else {
            return bad_opt("remap", argv[i]);
        }
        i++;
    }
    return 0;
}

int cmd_remap(const char *dev, int argc, char **argv)
{
    struct remap_opts o;
    memset(&o, 0, sizeof o);
    if (parse_remap_args(argc, argv, &o))
        return 1;
    if (!o.np) {
        err("remap needs -k key=target\n");
        return 1;
    }
    fd = open_keyboard(dev);
    if (fd < 0)
        return 1;
    if (send_remap(o.fn_layer, o.pairs, o.np))
        return 1;
    say("remap: %s layer written (%d entries)\n",
        o.fn_layer ? "fn" : "top", o.np);
    return 0;
}
