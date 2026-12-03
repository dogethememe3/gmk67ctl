#include "gmk67ctl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* gmk67ctl - CLI control for the Zuoya GMK67 keyboard (USB 05ac:024f) on Linux.
 *
 * Protocol reverse-engineered from the vendor driver traffic by
 * bitten-security/zuoya-gmk67 and yasasgit/gmk67-openrgb, and verified on
 * hardware. Transport: 64-byte HID feature reports (no report id) on
 * interface 0; every command is SET_REPORT followed by GET_REPORT (the
 * reply echoes the command). Wired USB only.
 */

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
    /* -c overrides -r, so saving random only makes sense without -c */
    if (set_random && !have_color) {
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

int main(int argc, char **argv)
{
    const char *dev = NULL;

    // -q/--quiet is accepted anywhere on the command line (no subcommand
    // uses -q); strip it in place so the command parsers never see it.
    int w = 1;
    for (int i = 1; i < argc; i++) {
        if (is_opt(argv[i], "-q", "--quiet"))
            g_quiet = 1;
        else
            argv[w++] = argv[i];
    }
    argc = w;

    // -d <device> and -h/--help stay leading global flags: they must
    // precede the command (light's own -d means direction).
    int i = 1;
    while (i < argc) {
        if (is_opt(argv[i], "-d", "--device")) {
            if (i + 1 >= argc) {
                fprintf(stderr, "-d needs a device path (e.g. /dev/hidraw1)\n");
                return 1;
            }
            dev = argv[i + 1];
            i += 2;
        } else if (is_opt(argv[i], "-h", "--help")) {
            usage();
            return 0;
        } else
            break;
    }
    config_load();
    if (!dev && config()->have_device)
        dev = config()->device;
    if (i >= argc)
        return cmd_status(dev); /* no command: show status */
    const char *cmd = argv[i++];

    if (!is_command(cmd)) {
        fprintf(stderr, "unknown command '%s' (try gmk67ctl --help)\n", cmd);
        return 1;
    }

    // -h/--help on a command shows that command's help; scanned before
    // open_keyboard so help never needs the device.
    if (!strcmp(cmd, "light") && i < argc && !strcmp(argv[i], "per-key")) {
        for (int j = i; j < argc; j++)
            if (is_opt(argv[j], "-h", "--help")) {
                perkey_help();
                return 0;
            }
    }
    for (int j = i; j < argc; j++)
        if (is_opt(argv[j], "-h", "--help")) {
            cmd_help(cmd);
            return 0;
        }

    if (!strcmp(cmd, "list")) {
        cmd_list();
        return 0;
    }
    if (!strcmp(cmd, "keys")) {
        cmd_keys();
        return 0;
    }
    if (!strcmp(cmd, "effects")) {
        cmd_effects();
        return 0;
    }
    if (!strcmp(cmd, "colors")) {
        cmd_colors();
        return 0;
    }
    if (!strcmp(cmd, "export") || !strcmp(cmd, "import")) {
        /* local state files only; no keyboard needed */
        if (i >= argc) {
            fprintf(stderr, "%s needs a file\n", cmd);
            return 1;
        }
        if (i + 1 < argc) {
            fprintf(stderr, "%s takes a single file argument\n", cmd);
            return 1;
        }
        if (!strcmp(cmd, "export"))
            return cmd_export(argv[i]);
        return cmd_import(argv[i]);
    }

    fd = open_keyboard(dev);
    /* full-reset handles a missing keyboard itself (its host-side half, the
     * saved state, must not be gated on the device); everything else fails. */
    if (fd < 0 && strcmp(cmd, "full-reset"))
        return 1;

    if (!strcmp(cmd, "info"))
        return cmd_info();

    if (!strcmp(cmd, "light") &&
        (i >= argc || strcmp(argv[i], "per-key"))) {
        struct light_state ls = {
            .effect = -1, .rgb = { 255, 255, 255 }, .brightness = 16,
            .speed = 11
        };
        int have_color = 0, set_e = 0, set_r = 0, set_b = 0, set_s = 0,
            set_d = 0;
        int save = 0, set_random = 0;
        char cli_effect[64] = { 0 }, cli_color[64] = { 0 };
        while (i < argc) {
            if (is_opt(argv[i], "-e", "--effect")) {
                const char *v = opt_value(&i, argc, argv, "-e");
                if (isdigit((unsigned char)v[0])) {
                    ls.effect = atoi(v);
                    if (ls.effect < 0 || ls.effect > 19) {
                        fprintf(stderr, "effect id out of range (0-19)\n");
                        return 1;
                    }
                    set_e = 1;
                } else {
                    const struct effect_def *e =
                        effect_by_name(v);
                    if (!e) {
                        fprintf(stderr,
                                "unknown effect '%s' (see: gmk67ctl effects)\n",
                                v);
                        return 1;
                    }
                    ls.effect = e->id;
                    set_e = 1;
                }
                snprintf(cli_effect, sizeof cli_effect, "%s", v);
            } else if (is_opt(argv[i], "-c", "--color")) {
                const char *v = opt_value(&i, argc, argv, "-c");
                if (parse_color(v, ls.rgb))
                    return 1;
                have_color = 1;
                /* an explicit color wins over -r (and over the saved
                 * random flag): -c means a solid color */
                ls.random = 0;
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
                if (isdigit((unsigned char)v[0])) {
                    ls.brightness = atoi(v);
                    set_b = 1;
                } else {
                    fprintf(stderr,
                            "bad brightness value '%s' (use 0-16)\n", v);
                    return 1;
                }
            } else if (is_opt(argv[i], "-s", "--speed")) {
                ls.speed = opt_int(&i, argc, argv, "-s");
                set_s = 1;
            } else if (is_opt(argv[i], "-d", "--direction")) {
                ls.direction = opt_int(&i, argc, argv, "-d");
                if (ls.direction < 0 || ls.direction > 3) {
                    fprintf(stderr, "direction out of range (0-3)\n");
                    return 1;
                }
                set_d = 1;
            } else {
                return bad_opt(cmd, argv[i]);
            }
            i++;
        }
        /* Omitted options fall back to the last state gmk67ctl set
         * (the keyboard cannot report its own state), then to the
         * config file, then to the factory defaults. */
        if (ls.effect < 0 || !have_color || !set_r || !set_b || !set_s ||
            !set_d) {
            struct light_state st;
            if (load_light_state(&st) == 0) {
                if (ls.effect < 0)
                    ls.effect = st.effect;
                if (!have_color)
                    for (int k = 0; k < 3; k++)
                        ls.rgb[k] = st.rgb[k];
                if (!set_r)
                    ls.random = st.random;
                if (!set_b)
                    ls.brightness = st.brightness;
                if (!set_s)
                    ls.speed = st.speed;
                if (!set_d)
                    ls.direction = st.direction;
            }
            const struct config *cfg = config();
            if (ls.effect < 0 && cfg->have_effect)
                ls.effect = cfg->effect;
            if (!have_color && cfg->have_color)
                for (int k = 0; k < 3; k++)
                    ls.rgb[k] = cfg->rgb[k];
            if (!set_r && cfg->have_random)
                ls.random = cfg->random;
            if (!set_b && cfg->have_brightness)
                ls.brightness = cfg->brightness;
            if (!set_s && cfg->have_speed)
                ls.speed = cfg->speed;
            if (!set_d && cfg->have_direction)
                ls.direction = cfg->direction;
        }
        if (ls.effect < 0)
            ls.effect = 1; /* no remembered effect: static/solid */
        if (ls.brightness < 0) ls.brightness = 0;
        if (ls.brightness > 16) ls.brightness = 16;
        if (ls.speed < 0) ls.speed = 0;
        if (ls.speed > 16) ls.speed = 16;
        /* `-b' alone (no -e/-c/-r/-s/-d) with a saved per-key state:
         * re-apply the per-key area with the new brightness. Writing a
         * normal light report would make the keyboard leave per-key
         * mode, which reads as "brightness resets my per-key lighting". */
        if (set_b && !set_e && !have_color && !set_r && !set_s &&
            !set_d) {
            int pcolors[NPERKEY][3] = { 0 }, phave[NPERKEY] = { 0 };
            int pb = 15, has_base = 0, pbase[3] = { 0 };
            if (load_perkey(pcolors, phave, &pb, &has_base, pbase) >= 0) {
                if (cmd_perkey(pcolors, phave, ls.brightness, pbase))
                    return 1;
                if (save_perkey(pcolors, phave, ls.brightness, pbase))
                    return 1;
                if (save && save_cli_config(cli_effect, cli_color, set_e,
                                            have_color, set_random, set_b,
                                            set_s, set_d, &ls) < 0)
                    return 1;
                say("light: per-key brightness: %d\n", ls.brightness);
                return 0;
            }
        }
        if (cmd_light(&ls))
            return 1;
        /* Writing a normal light report always leaves per-key mode
         * (the keyboard has a single lighting-mode selector). The per-key
         * state file is untouched, so tell the user how to get back to it. */
        if (set_e || have_color || set_r || set_s || set_d) {
            char pkbuf[16];
            if (state_read("perkey", pkbuf, sizeof pkbuf) >= 0)
                say("note: leaving per-key mode (state kept; "
                    "restore with: gmk67ctl restore)\n");
        }
        if (ls.effect >= 1)
            save_light_state(&ls);
        else
            clear_effect(); /* -e off: don't remember "off" */
        if (save) {
            int n = save_cli_config(cli_effect, cli_color, set_e, have_color,
                                    set_random, set_b, set_s, set_d, &ls);
            if (n < 0)
                return 1;
            if (!n)
                say("config: nothing to save\n");
        }
        say("light: effect: %d rgb: %d,%d,%d random: %d brightness: %d speed: %d direction: %d\n",
            ls.effect, ls.rgb[0], ls.rgb[1], ls.rgb[2], ls.random,
            ls.brightness, ls.speed, ls.direction);
        return 0;
    }

    if (!strcmp(cmd, "light") && i < argc && !strcmp(argv[i], "per-key")) {
        i++; /* consume the subcommand word */
        int colors[NPERKEY][3] = { 0 }, have[NPERKEY] = { 0 };
        int brightness = 15;
        int have_bright = 0;
        int have_base = 0;
        int base[3] = { 0, 0, 0 };
        int new_keys = 0;
        /* Start from the previously saved per-key state so a new run keeps
         * the colors set by earlier per-key runs; new -k/--all keys
         * overwrite them. */
        int prev_n = 0, prev_bright = 15, prev_has_base = 0;
        int prev_base[3] = { 0 };
        prev_n = load_perkey(colors, have, &prev_bright, &prev_has_base,
                             prev_base);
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
                while (i < argc && argv[i][0] != '-') {
                    char buf[1024];
                    snprintf(buf, sizeof buf, "%s", argv[i]);
                    char *save = NULL;
                    for (char *tok = strtok_r(buf, " \t", &save); tok;
                         tok = strtok_r(NULL, " \t", &save)) {
                        /* split on the LAST '=': the key part comes first */
                        char *eq = strrchr(tok, '=');
                        if (!eq) {
                            fprintf(stderr,
                                    "'%s' needs "
                                    "key[,key...]=R,G,B|#RRGGBB|name\n",
                                    tok);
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
                        while (start < eq) {
                            char *sep = memchr(start, ',', eq - start);
                            char *end = sep ? sep : eq;
                            char key[32];
                            if (end - start >= (int)sizeof key) {
                                fprintf(stderr,
                                        "key name too long in '%s'\n", tok);
                                return 1;
                            }
                            snprintf(key, sizeof key, "%.*s",
                                     (int)(end - start), start);
                            int idx = key_index(key);
                            if (idx < 0) {
                                unknown_key(key);
                                return 1;
                            }
                            memcpy(colors[idx], c, sizeof c);
                            have[idx] = 1;
                            new_keys++;
                            if (!sep)
                                break;
                            start = sep + 1;
                        }
                        got = 1;
                    }
                    i++;
                }
                if (!got) {
                    fprintf(stderr,
                            "-k needs "
                            "key[,key...]=R,G,B|#RRGGBB|name\n");
                    return 1;
                }
                continue;
            } else if (!strcmp(argv[i], "--all")) {
                int c[3];
                if (parse_color(opt_value(&i, argc, argv, "--all"), c))
                    return 1;
                for (int k = 0; k < NKEYS; k++) {
                    memcpy(colors[KEYS[k].idx], c, sizeof c);
                    have[KEYS[k].idx] = 1;
                }
                new_keys = 1;
            } else if (is_opt(argv[i], "-b", "--brightness")) {
                brightness = opt_int(&i, argc, argv, "--brightness");
                have_bright = 1;
            } else if (!strcmp(argv[i], "--base")) {
                /* color the non-custom keys are filled with, overriding
                 * the default (last main light color) */
                int c[3];
                if (parse_color(opt_value(&i, argc, argv, "--base"), c))
                    return 1;
                base[0] = c[0];
                base[1] = c[1];
                base[2] = c[2];
                have_base = 1;
            }
            else {
                /* the subcommand is 'light per-key', but cmd is 'light' */
                return bad_opt("per-key", argv[i]);
            }
            i++;
        }
        if (!new_keys) {
            fprintf(stderr, "per-key needs at least one -k key[,key...]=R,G,B|#RRGGBB|name or --all\n");
            return 1;
        }
        /* Without an explicit --brightness, keep the previous per-key
         * brightness so a new run does not reset it; else fall back to the
         * last main-light brightness. */
        if (!have_bright) {
            if (prev_n > 0)
                brightness = prev_bright;
            else {
                struct light_state st;
                if (load_light_state(&st) == 0)
                    brightness = st.brightness;
            }
        }
        if (brightness < 0) brightness = 0;
        if (brightness > 16) brightness = 16;
        /* keys with no custom color are filled with the base color so
         * the main light stays visible in per-key custom mode (which only
         * lights keys present in the per-key area). Without an explicit
         * --base, keep the previously saved per-key base so a new run
         * stays consistent; else fall back to the last main light color
         * (factory white when no light state is saved). */
        if (!have_base) {
            if (prev_has_base)
                memcpy(base, prev_base, sizeof prev_base);
            else {
                struct light_state st;
                if (load_light_state(&st) == 0)
                    memcpy(base, st.rgb, sizeof st.rgb);
                else
                    base[0] = base[1] = base[2] = 255;
            }
        }
        if (cmd_perkey(colors, have, brightness, base))
            return 1;
        if (save_perkey(colors, have, brightness, base))
            return 1;
        say("per-key: saved and switched to per-key mode\n");
        return 0;
    }

    if (!strcmp(cmd, "remap")) {
        int fn_layer = 0;
        const char *pairs[256];
        int np = 0;
        while (i < argc) {
            if (is_opt(argv[i], "-l", "--layer")) {
                const char *v = opt_value(&i, argc, argv, "-l");
                if (!strcasecmp(v, "fn"))
                    fn_layer = 1;
                else if (!strcasecmp(v, "top"))
                    fn_layer = 0;
                else {
                    fprintf(stderr, "-l needs top|fn\n");
                    return 1;
                }
            } else if (is_opt(argv[i], "-k", "--key")) {
                if (np >= 256) {
                    fprintf(stderr, "too many remap pairs (max 256)\n");
                    return 1;
                }
                pairs[np++] = opt_value(&i, argc, argv, "-k");
            } else {
                return bad_opt(cmd, argv[i]);
            }
            i++;
        }
        if (!np) {
            fprintf(stderr, "remap needs -k key=target\n");
            return 1;
        }
        if (cmd_remap(fn_layer, pairs, np))
            return 1;
        say("remap: %s layer written (%d entries)\n",
            fn_layer ? "fn" : "top", np);
        return 0;
    }

    if (!strcmp(cmd, "macro")) {
        int delays[64] = { 0 }, nslots = 0;
        const char *texts[64] = { 0 };
        while (i < argc) {
            if (is_opt(argv[i], "-k", "--key")) {
                const char *k = opt_value(&i, argc, argv, "-k");
                if (key_index(k) < 0) {
                    unknown_key(k);
                    return 1;
                }
                /* -t must follow */
                if (i + 2 >= argc ||
                    !is_opt(argv[i + 1], "-t", "--text")) {
                    fprintf(stderr,
                            "-k needs a following -t/--text '<text>'\n");
                    return 1;
                }
                if (nslots >= 64) {
                    fprintf(stderr, "too many macros (max 64)\n");
                    return 1;
                }
                texts[nslots] = argv[i + 2];
                delays[nslots] = 0;
                nslots++;
                i += 2;
            } else if (is_opt(argv[i], "-t", "--text")) {
                fprintf(stderr, "-t must follow -k\n");
                return 1;
            } else if (is_opt(argv[i], "-d", "--delay")) {
                if (nslots) {
                    int d = opt_int(&i, argc, argv, "-d");
                    if (d < 0 || d > 65535) {
                        fprintf(stderr, "delay out of range (0-65535)\n");
                        return 1;
                    }
                    delays[nslots - 1] = d;
                }
            }
            i++;
        }
        if (!nslots) {
            fprintf(stderr, "macro needs -k <key> -t '<text>'\n");
            return 1;
        }
        if (cmd_macro(texts, delays, nslots))
            return 1;
        say("macro: %d macro(s) written (slots 0..%d)\n", nslots,
            nslots - 1);
        say("bind a key with: gmk67ctl remap -l top -k <key>=macro:<slot>\n");
        return 0;
    }

    if (!strcmp(cmd, "reset")) {
        int perkey = 0;
        while (i < argc) {
            if (!strcmp(argv[i], "--per-key"))
                perkey = 1;
            else {
                return bad_opt(cmd, argv[i]);
            }
            i++;
        }
        if (perkey) {
            if (!g_quiet)
                fprintf(stderr, "clearing per-key colors...\n");
            uint8_t zero[AREA] = { 0 };
            if (write_perkey_area(zero))
                return 1;
            /* Exit per-key mode by re-applying the last normal lighting, so
             * the main effect/color is preserved (factory defaults if none
             * was saved) rather than being reset to factory defaults. */
            struct light_state ls = {
                .effect = 1, .rgb = { 255, 255, 255 }, .brightness = 16,
                .speed = 11
            };
            (void)load_light_state(&ls);
            if (cmd_light(&ls))
                return 1;
            state_unlink("perkey");
            say("reset: saved per-key state cleared\n");
            return 0;
        }
        return cmd_reset();
    }

    if (!strcmp(cmd, "full-reset")) {
        if (i < argc) {
            return bad_opt(cmd, argv[i]);
        }
        /* Without a keyboard the device half is skipped, but the host-side
         * half (the saved state) still runs. A forced -d that cannot be
         * opened stays a hard error, like every other command. */
        if (fd < 0 && dev)
            return 1; /* open error already printed */
        if (fd >= 0) {
            if (cmd_reset())
                return 1;
        } else {
            fprintf(stderr,
                    "full-reset: no keyboard reachable; "
                    "the keyboard itself was not reset\n");
        }
        state_unlink("effect");
        state_unlink("perkey");
        state_rmdir();
        say("full-reset: saved state in ~/.config/gmk67ctl/ removed\n");
        return 0;
    }

    if (!strcmp(cmd, "restore")) {
        int perkey = 1;
        while (i < argc) {
            if (!strcmp(argv[i], "--no-per-key"))
                perkey = 0;
            else {
                return bad_opt(cmd, argv[i]);
            }
            i++;
        }
        return cmd_restore(perkey);
    }

    return 1; /* unreachable: validated by is_command() */
}
