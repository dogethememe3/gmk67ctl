#include "gmk67ctl.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Build the 64-byte light page from a light_state; the caller sends it. */
static void build_light_page(const struct light_state *s, uint8_t page[RS])
{
    page[0] = s->effect;
    page[1] = s->rgb[0];
    page[2] = s->rgb[1];
    page[3] = s->rgb[2];
    page[8] = s->random ? 1 : 0;
    page[9] = s->brightness;   /* 0..16 */
    page[10] = s->speed;       /* 0..16 */
    page[11] = s->direction;
    page[14] = 0xaa;
    page[15] = 0x55;
}

/* Send the light page built from s. */
int send_light(const struct light_state *s)
{
    uint8_t page[RS] = { 0 };
    build_light_page(s, page);
    return send_light_page(page);
}

/* The options of `light` as parsed from the command line, plus the flags
 * recording which options were given (for the saved-state/config fallback
 * and --save). */
struct light_opts {
    struct light_state ls;
    int set_e, have_color, set_r, set_b, set_s, set_d;
    int save, set_random;
    char effect_str[64];
    char color_str[64];
};

/* Parse the options of `light` (not the per-key subcommand) into o.
 * Returns 1 on a bad option. */
static int parse_light_args(int argc, char **argv, struct light_opts *o)
{
    struct light_state ls = LIGHT_FACTORY;
    ls.effect = -1; /* unset: resolved from saved state / config below */
    int have_color = 0, set_e = 0, set_r = 0, set_b = 0, set_s = 0,
        set_d = 0;
    int save = 0, set_random = 0;
    char cli_effect[64] = { 0 }, cli_color[64] = { 0 };
    int i = 1;
    while (i < argc) {
        if (is_opt(argv[i], "-e", "--effect")) {
            const char *v = opt_value(&i, argc, argv, "-e");
            if (!v)
                return 1;
            if (parse_effect(v, &ls.effect)) {
                err("unknown effect '%s' (see: gmk67ctl effects)\n", v);
                return 1;
            }
            set_e = 1;
            snprintf(cli_effect, sizeof cli_effect, "%s", v);
        } else if (is_opt(argv[i], "-c", "--color")) {
            const char *v = opt_value(&i, argc, argv, "-c");
            if (!v)
                return 1;
            if (parse_color(v, ls.rgb))
                return 1;
            have_color = 1;
            set_r = 1;
            snprintf(cli_color, sizeof cli_color, "%s", v);
        } else if (is_opt(argv[i], "-r", "--random")) {
            ls.random = 1;
            set_r = 1;
            set_random = 1;
        } else if (!strcmp(argv[i], "--save")) {
            save = 1;
        } else if (is_opt(argv[i], "-b", "--brightness")) {
            const char *v = opt_value(&i, argc, argv, "-b");
            int b;
            if (!v)
                return 1;
            if (parse_int(v, &b)) {
                err("bad brightness value '%s' (use 0-16)\n", v);
                return 1;
            }
            if (b < 0 || b > 16) {
                err("brightness out of range (0-16)\n");
                return 1;
            }
            ls.brightness = b;
            set_b = 1;
        } else if (is_opt(argv[i], "-s", "--speed")) {
            int s;
            if (opt_int(&i, argc, argv, "-s", &s))
                return 1;
            if (s < 0 || s > 16) {
                err("speed out of range (0-16)\n");
                return 1;
            }
            ls.speed = s;
            set_s = 1;
        } else if (is_opt(argv[i], "-d", "--direction")) {
            int d;
            if (opt_int(&i, argc, argv, "-d", &d))
                return 1;
            if (d < 0 || d > 3) {
                err("direction out of range (0-3)\n");
                return 1;
            }
            ls.direction = d;
            set_d = 1;
        } else {
            return bad_opt("light", argv[i]);
        }
        i++;
    }
    /* an explicit color wins over -r (and over the saved random flag),
     * regardless of option order: -c means a solid color */
    if (have_color)
        ls.random = 0;
    o->ls = ls;
    o->set_e = set_e;
    o->have_color = have_color;
    o->set_r = set_r;
    o->set_b = set_b;
    o->set_s = set_s;
    o->set_d = set_d;
    o->save = save;
    o->set_random = set_random;
    snprintf(o->effect_str, sizeof o->effect_str, "%s", cli_effect);
    snprintf(o->color_str, sizeof o->color_str, "%s", cli_color);
    return 0;
}

/* Fill the options of ls that were not given on the command line: the last
 * saved light state first, then the config file; the factory defaults are
 * already in ls when nothing was remembered. */
static void resolve_light_state(struct light_state *ls,
                                const struct light_opts *o)
{
    if (ls->effect < 0 || !o->have_color || !o->set_r || !o->set_b ||
        !o->set_s || !o->set_d) {
        struct light_state st;
        if (load_light_state(&st) == 0) {
            if (ls->effect < 0)
                ls->effect = st.effect;
            if (!o->have_color)
                for (int k = 0; k < 3; k++)
                    ls->rgb[k] = st.rgb[k];
            if (!o->set_r)
                ls->random = st.random;
            if (!o->set_b)
                ls->brightness = st.brightness;
            if (!o->set_s)
                ls->speed = st.speed;
            if (!o->set_d)
                ls->direction = st.direction;
        }
        const struct config *cfg = config();
        if (ls->effect < 0 && cfg->have_effect)
            ls->effect = cfg->effect;
        if (!o->have_color && cfg->have_color)
            for (int k = 0; k < 3; k++)
                ls->rgb[k] = cfg->rgb[k];
        if (!o->set_r && cfg->have_random)
            ls->random = cfg->random;
        if (!o->set_b && cfg->have_brightness)
            ls->brightness = cfg->brightness;
        if (!o->set_s && cfg->have_speed)
            ls->speed = cfg->speed;
        if (!o->set_d && cfg->have_direction)
            ls->direction = cfg->direction;
    }
}

/* Save the options given on the command line to the config file (only the
 * keys that were actually given; the other keys are left untouched).
 * Returns the number of keys written, or -1 on failure. */
static int save_cli_config(const char *cli_effect, const char *cli_color,
                           int set_e, int have_color, int set_random,
                           int set_b, int set_s, int set_d,
                           const struct light_state *ls)
{
    struct config s = { 0 };
    if (set_e) {
        s.have_effect = 1;
        snprintf(s.effect_str, sizeof s.effect_str, "%s", cli_effect);
    }
    if (have_color) {
        s.have_color = 1;
        snprintf(s.color_str, sizeof s.color_str, "%s", cli_color);
    }
    /* -c means a solid color: record random = 0 so a previously saved
     * random = 1 is cleared; -r records random = 1 */
    if (have_color) {
        s.have_random = 1;
        s.random = 0;
    } else if (set_random) {
        s.have_random = 1;
        s.random = 1;
    }
    if (set_b) {
        s.have_brightness = 1;
        s.brightness = ls->brightness;
    }
    if (set_s) {
        s.have_speed = 1;
        s.speed = ls->speed;
    }
    if (set_d) {
        s.have_direction = 1;
        s.direction = ls->direction;
    }
    return config_save(&s);
}

int cmd_light(const char *dev, int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "per-key"))
        return cmd_perkey(dev, argc - 1, argv + 1);
    struct light_opts o;
    memset(&o, 0, sizeof o);
    if (parse_light_args(argc, argv, &o))
        return 1;
    fd = open_keyboard(dev);
    if (fd < 0)
        return 1;
    /* Omitted options fall back to the last state gmk67ctl set
     * (the keyboard cannot report its own state), then to the
     * config file, then to the factory defaults. */
    resolve_light_state(&o.ls, &o);
    if (o.ls.effect < 0)
        o.ls.effect = 1; /* no remembered effect: static/solid */
    o.ls.brightness = clampi(o.ls.brightness, 0, 16);
    o.ls.speed = clampi(o.ls.speed, 0, 16);
    /* `-b' alone (no -e/-c/-r/-s/-d) with a saved per-key state:
     * re-apply the per-key area with the new brightness. Writing a
     * normal light report would make the keyboard leave per-key
     * mode, which reads as "brightness resets my per-key lighting". */
    if (o.set_b && !o.set_e && !o.have_color && !o.set_r && !o.set_s &&
        !o.set_d) {
        int pcolors[NPERKEY][3] = { 0 }, phave[NPERKEY] = { 0 };
        int pb = 15, has_base = 0, pbase[3] = { 0 };
        if (load_perkey(pcolors, phave, &pb, &has_base, pbase) >= 0) {
            /* a saved state without a base line (old format): fall back
             * to the last main light color, as `light per-key` does */
            if (!has_base) {
                struct light_state st;
                if (load_light_state(&st) == 0)
                    memcpy(pbase, st.rgb, sizeof pbase);
                else
                    pbase[0] = pbase[1] = pbase[2] = 255;
            }
            if (apply_perkey(pcolors, phave, o.ls.brightness, pbase))
                return 1;
            if (o.save &&
                save_cli_config(o.effect_str, o.color_str, o.set_e,
                                o.have_color, o.set_random, o.set_b,
                                o.set_s, o.set_d, &o.ls) < 0)
                return 1;
            say("light: per-key brightness: %d\n", o.ls.brightness);
            return 0;
        }
    }
    if (send_light(&o.ls))
        return 1;
    /* Writing a normal light report always leaves per-key mode
     * (the keyboard has a single lighting-mode selector). The per-key
     * state file is untouched, so tell the user how to get back to it. */
    if (o.set_e || o.have_color || o.set_r || o.set_s || o.set_d) {
        char pkbuf[16];
        if (state_read("perkey", pkbuf, sizeof pkbuf) >= 0)
            say("note: leaving per-key mode (state kept; "
                "restore with: gmk67ctl restore)\n");
    }
    if (o.ls.effect >= 1)
        save_light_state(&o.ls);
    else
        clear_effect(); /* -e off: don't remember "off" */
    if (o.save) {
        int n = save_cli_config(o.effect_str, o.color_str, o.set_e,
                                o.have_color, o.set_random, o.set_b,
                                o.set_s, o.set_d, &o.ls);
        if (n < 0)
            return 1;
        if (!n)
            say("config: nothing to save\n");
    }
    say("light: effect: %d rgb: %d,%d,%d random: %d brightness: %d "
        "speed: %d direction: %d\n",
        o.ls.effect, o.ls.rgb[0], o.ls.rgb[1], o.ls.rgb[2], o.ls.random,
        o.ls.brightness, o.ls.speed, o.ls.direction);
    return 0;
}
