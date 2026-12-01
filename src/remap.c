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

int cmd_remap(int fn_layer, const char *pairs[], int np)
{
    uint8_t table[AREA] = { 0 };
    int nmedia = 0, nmacro = 0;
    for (int p = 0; p < np; p++) {
        const char *eq = strrchr(pairs[p], '=');
        if (!eq) {
            fprintf(stderr, "bad remap pair '%s' (need key=target)\n",
                    pairs[p]);
            return 1;
        }
        char key[32];
        snprintf(key, sizeof key, "%.*s", (int)(eq - pairs[p]), pairs[p]);
        int idx = key_index(key);
        if (idx < 0) {
            unknown_key(key);
            return 1;
        }
        const char *target = eq + 1;
        if (!strcasecmp(target, "none")) {
            /* leave zeroed = default */
            continue;
        }
        if (!strncasecmp(target, "macro:", 6)) {
            char *end;
            long slot = strtol(target + 6, &end, 10);
            if (end == target + 6 || *end != 0 || slot < 0 || slot > 199) {
                fprintf(stderr, "macro slot out of range (0-199)\n");
                return 1;
            }
            fill_table(table, idx, 6, 0, (uint8_t)slot);
            nmacro++;
            continue;
        }
        const struct usage_def *u =
            usage_by_name(target);
        if (u) {
            if (u->media) {
                fill_table(table, idx, 3, (uint8_t)(u->usage & 0xff),
                           (uint8_t)(u->usage >> 8));
                nmedia++;
            } else
                fill_table(table, idx, 2, 0, (uint8_t)u->usage);
        } else {
            fprintf(stderr, "unknown target '%s' (key, media, macro:N)\n",
                    target);
            return 1;
        }
    }
    if (write_layer(fn_layer ? 0x27 : 0x11, table))
        return 1;
    if (nmedia)
        fprintf(stderr, "note: media entries are ignored by stock firmware "
                "HFD801 V1.00 (only key->key remap is effective)\n");
    if (nmacro)
        fprintf(stderr, "note: macro bindings are ignored by stock firmware "
                "HFD801 V1.00 (only key->key remap is effective)\n");
    return 0;
}
