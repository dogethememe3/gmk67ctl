#include "gmk67ctl.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Config file: $XDG_CONFIG_HOME/gmk67ctl/config, KEY=VALUE lines.
 * Values are defaults: they fill in options the user omits when no saved
 * state exists. Precedence: command line > saved state > config > the
 * built-in factory defaults. The file is created with a template on the
 * first run. */

static struct config g_config;

/* Template written on the first run; every value is commented out, so the
 * template has no effect until the user edits it. */
static const char CONFIG_TEMPLATE[] =
    "# ~/.config/gmk67ctl/config\n"
    "#\n"
    "# Default values, used when an option is omitted and no saved state\n"
    "# exists: command line > saved state > this file > factory defaults.\n"
    "#\n"
    "# device = /dev/hidraw5\n"
    "# effect = static\n"
    "# color = white\n"
    "# random = 0\n"
    "# brightness = 16\n"
    "# speed = 11\n"
    "# direction = 0\n";

int config_load(void)
{
    memset(&g_config, 0, sizeof g_config);
    char path[300];
    state_path(path, sizeof path, "config");
    FILE *f = fopen(path, "r");
    if (!f) {
        /* first run: create the template so there is something to edit;
         * the config is optional, so a failed write just falls back to
         * the factory defaults */
        if (state_write("config", CONFIG_TEMPLATE))
            return -1;
        return 0; /* template only: factory defaults */
    }

    char line[1024];
    while (fgets(line, sizeof line, f)) {
        char *p = line;
        while (*p && isspace((unsigned char)*p))
            p++;
        if (*p == '#' || !*p)
            continue; /* comment or blank line */
        char *eq = strchr(p, '=');
        if (!eq)
            continue; /* malformed line: skip */
        *eq = 0;
        char *key = p;
        char *val = eq + 1;
        while (*key && isspace((unsigned char)*key))
            key++;
        size_t klen = strlen(key);
        while (klen > 0 && isspace((unsigned char)key[klen - 1]))
            key[--klen] = 0;
        while (*val && isspace((unsigned char)*val))
            val++;
        size_t vlen = strlen(val);
        while (vlen > 0 && isspace((unsigned char)val[vlen - 1]))
            val[--vlen] = 0;
        if (!*key)
            continue;

        if (!strcmp(key, "device")) {
            if (strlen(val) < sizeof g_config.device) {
                strcpy(g_config.device, val);
                g_config.have_device = 1;
            } else
                fprintf(stderr, "config: 'device' value too long\n");
        } else if (!strcmp(key, "effect")) {
            if (isdigit((unsigned char)val[0])) {
                int e = atoi(val);
                if (e >= 0 && e <= 19) {
                    g_config.effect = e;
                    g_config.have_effect = 1;
                } else
                    fprintf(stderr, "config: effect id out of range (0-19)\n");
            } else {
                const struct effect_def *e = effect_by_name(val);
                if (e) {
                    g_config.effect = e->id;
                    g_config.have_effect = 1;
                } else
                    fprintf(stderr, "config: unknown effect '%s'\n", val);
            }
        } else if (!strcmp(key, "color")) {
            if (parse_color(val, g_config.rgb))
                fprintf(stderr, "config: bad color '%s'\n", val);
            else
                g_config.have_color = 1;
        } else if (!strcmp(key, "random")) {
            if (strcmp(val, "0") == 0 || strcmp(val, "1") == 0) {
                g_config.random = val[0] - '0';
                g_config.have_random = 1;
            } else
                fprintf(stderr, "config: random must be 0 or 1\n");
        } else if (!strcmp(key, "brightness")) {
            if (isdigit((unsigned char)val[0])) {
                int b = atoi(val);
                if (b >= 0 && b <= 16) {
                    g_config.brightness = b;
                    g_config.have_brightness = 1;
                } else
                    fprintf(stderr, "config: brightness out of range (0-16)\n");
            } else
                fprintf(stderr, "config: brightness must be 0-16\n");
        } else if (!strcmp(key, "speed")) {
            if (isdigit((unsigned char)val[0])) {
                int s = atoi(val);
                if (s >= 0 && s <= 16) {
                    g_config.speed = s;
                    g_config.have_speed = 1;
                } else
                    fprintf(stderr, "config: speed out of range (0-16)\n");
            } else
                fprintf(stderr, "config: speed must be 0-16\n");
        } else if (!strcmp(key, "direction")) {
            if (isdigit((unsigned char)val[0])) {
                int d = atoi(val);
                if (d >= 0 && d <= 3) {
                    g_config.direction = d;
                    g_config.have_direction = 1;
                } else
                    fprintf(stderr, "config: direction out of range (0-3)\n");
            } else
                fprintf(stderr, "config: direction must be 0-3\n");
        } else {
            fprintf(stderr, "config: unknown key '%s'\n", key);
        }
    }
    fclose(f);
    return 0;
}

const struct config *config(void)
{
    return &g_config;
}
