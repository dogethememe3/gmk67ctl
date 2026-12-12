#include "gmk67ctl.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>

void list_devices(void)
{
    for_each_hidraw(cb_hidraw);
    if (!g_ndevs) {
        say("no GMK67 devices found\n");
        return;
    }
    for (int i = 0; i < g_ndevs; i++) {
        if (g_devs[i].iface < 0)
            say("%s  (interface unknown)%s%s\n", g_devs[i].path,
                g_devs[i].product[0] ? "  " : "", g_devs[i].product);
        else
            say("%s  (interface %d%s)%s%s\n", g_devs[i].path,
                g_devs[i].iface,
                g_devs[i].iface == 0 ? ", vendor channel" : "",
                g_devs[i].product[0] ? "  " : "", g_devs[i].product);
    }
}

void list_keys(void)
{
    for (int i = 0; i < NKEYS; i++)
        say("%-10s %d\n", KEYS[i].name, KEYS[i].idx);
}

void list_effects(void)
{
    for (int i = 0; i < NEFFECTS; i++)
        say("%-10s %d\n", EFFECTS[i].name, EFFECTS[i].id);
}

void list_colors(void)
{
    for (int i = 0; i < NCOLORS; i++)
        say("%-10s %d,%d,%d\n", COLORS[i].name, COLORS[i].rgb[0],
            COLORS[i].rgb[1], COLORS[i].rgb[2]);
}

int show_info(void)
{
    /* best-effort read: the vendor app polls 04 f5 + 9 pages */
    uint8_t area[AREA];
    if (read_perkey_area(area))
        return 1;
    say("state read (best effort, no reliable decode known):\n");
    for (int i = 0; i < 9; i++) {
        say("page %d:", i);
        for (int j = 0; j < 16; j++)
            say(" %02x", area[i * RS + j]);
        say("\n");
    }
    return 0;
}

int cmd_list(const char *dev, int argc, char **argv)
{
    (void)dev;
    for (int i = 1; i < argc; i++)
        if (bad_opt("list", argv[i]))
            return 1;
    list_devices();
    return 0;
}

int cmd_keys(const char *dev, int argc, char **argv)
{
    (void)dev;
    for (int i = 1; i < argc; i++)
        if (bad_opt("keys", argv[i]))
            return 1;
    list_keys();
    return 0;
}

int cmd_effects(const char *dev, int argc, char **argv)
{
    (void)dev;
    for (int i = 1; i < argc; i++)
        if (bad_opt("effects", argv[i]))
            return 1;
    list_effects();
    return 0;
}

int cmd_colors(const char *dev, int argc, char **argv)
{
    (void)dev;
    for (int i = 1; i < argc; i++)
        if (bad_opt("colors", argv[i]))
            return 1;
    list_colors();
    return 0;
}

int cmd_info(const char *dev, int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
        if (bad_opt("info", argv[i]))
            return 1;
    fd = open_keyboard(dev);
    if (fd < 0)
        return 1;
    return show_info();
}

int cmd_status(const char *dev)
{
    if (dev) {
        /* a forced device must be openable, like every other command */
        int f = open_dev(dev);
        if (f < 0) {
            err("cannot open %s: %s\n", dev, strerror(errno));
            return 1;
        }
        close(f);
    }
    say("note: the values below are the last ones gmk67ctl applied; the "
        "keyboard cannot report its own state\n");
    for_each_hidraw(cb_hidraw);
    if (dev) {
        say("device: %s\n", dev);
    } else {
        int shown = 0;
        for (int i = 0; i < g_ndevs; i++)
            if (g_devs[i].iface == 0) {
                if (g_devs[i].product[0])
                    say("device: %s (%s)\n", g_devs[i].path,
                        g_devs[i].product);
                else
                    say("device: %s\n", g_devs[i].path);
                shown = 1;
                break;
            }
        if (!shown)
            say("device: none found\n");
    }

    /* The keyboard cannot report the applied options (no effect, layer,
     * macro or per-key read exists), so this is what gmk67ctl last set. */
    struct light_state st;
    if (load_light_state(&st) == 0) {
        say("effect: %s (%d)\n", effect_name_by_id(st.effect), st.effect);
        const char *cn = color_name_by_rgb(st.rgb[0], st.rgb[1], st.rgb[2]);
        say("color: #%02x%02x%02x", st.rgb[0], st.rgb[1], st.rgb[2]);
        if (cn)
            say(" (%s)", cn);
        say("%s  brightness: %d/16  speed: %d/16  direction: %d/3\n",
            st.random ? "  random" : "", st.brightness, st.speed,
            st.direction);
    } else {
        say("effect: none set\n");
    }

    int pcolors[NPERKEY][3] = { 0 }, phave[NPERKEY] = { 0 }, pb = 15;
    int has_base = 0, pbase[3] = { 0 };
    int nset = load_perkey(pcolors, phave, &pb, &has_base, pbase);
    if (nset > 0) {
        say("per-key: %d key(s) custom, brightness %d/16\n", nset, pb);
        if (has_base)
            say("  base: #%02x%02x%02x\n",
                pbase[0], pbase[1], pbase[2]);
        for (int i = 0; i < NPERKEY; i++)
            if (phave[i]) {
                const char *n = key_name_by_index(i);
                const char *cn = color_name_by_rgb(pcolors[i][0],
                                                  pcolors[i][1],
                                                  pcolors[i][2]);
                say("  %s: #%02x%02x%02x", n ? n : "?",
                    pcolors[i][0], pcolors[i][1], pcolors[i][2]);
                if (cn)
                    say(" (%s)", cn);
                say("\n");
            }
    } else {
        say("per-key: none set\n");
    }
    return 0;
}
