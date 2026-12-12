#include "gmk67ctl.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>

/* Clear the per-key color area and switch the keyboard out of per-key
 * custom mode (0x80) by sending factory-default lighting (static white,
 * brightness 16, speed 11). */
static int reset_perkey(void)
{
    uint8_t zero[AREA] = { 0 };
    if (write_perkey_area(zero))
        return 1;
    struct light_state white = LIGHT_FACTORY;
    return send_light(&white);
}

int reset_keyboard(void)
{
    uint8_t zero[AREA] = { 0 };
    say("resetting keymap layers, macros and lighting to "
        "defaults...\n");
    if (write_layer(0x11, zero))
        return 1;
    if (write_layer(0x27, zero))
        return 1;
    const char *texts[64] = { "" };
    int delays[64] = { 0 };
    if (send_macro(texts, delays, 1))
        return 1;
    /* clear the per-key color area and restore factory-default lighting */
    return reset_perkey();
}

/* Re-apply the last lighting state saved in ~/.config/gmk67ctl/ to the
 * keyboard. With perkey, also restore per-key colors afterwards, so the
 * keyboard ends up in per-key custom mode. */
int restore_state(int perkey)
{
    int applied = 0;

    struct light_state st;
    if (load_light_state(&st) == 0) {
        if (send_light(&st))
            return 1;
        say("restored lighting: effect: %d rgb: %d,%d,%d brightness: %d "
            "speed: %d direction: %d\n",
            st.effect, st.rgb[0], st.rgb[1], st.rgb[2], st.brightness,
            st.speed, st.direction);
        applied = 1;
    }

    if (perkey) {
        int colors[NPERKEY][3] = { 0 }, have[NPERKEY] = { 0 }, pb = 15;
        int has_base = 0, base[3] = { 0 };
        int nkeys = load_perkey(colors, have, &pb, &has_base, base);
        if (nkeys > 0) {
            if (send_perkey(colors, have, pb, base))
                return 1;
            say("restored per-key colors: %d key(s), brightness %d\n",
                nkeys, pb);
            applied = 1;
        } else
            say("note: no saved per-key state in ~/.config/gmk67ctl/\n");
    }

    if (!applied)
        say("nothing to restore: no saved lighting state in "
            "~/.config/gmk67ctl/\n");
    return 0;
}

int cmd_reset(const char *dev, int argc, char **argv)
{
    int perkey = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--per-key"))
            perkey = 1;
        else
            return bad_opt("reset", argv[i]);
    }
    fd = open_keyboard(dev);
    if (fd < 0)
        return 1;
    if (perkey) {
        say("clearing per-key colors...\n");
        uint8_t zero[AREA] = { 0 };
        if (write_perkey_area(zero))
            return 1;
        /* Exit per-key mode by re-applying the last normal lighting, so
         * the main effect/color is preserved (factory defaults if none
         * was saved) rather than being reset to factory defaults. */
        struct light_state ls = LIGHT_FACTORY;
        (void)load_light_state(&ls);
        if (send_light(&ls))
            return 1;
        state_unlink("perkey");
        say("reset: saved per-key state cleared\n");
        return 0;
    }
    return reset_keyboard();
}

int cmd_full_reset(const char *dev, int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
        if (bad_opt("full-reset", argv[i]))
            return 1;
    fd = -1;
    if (dev) {
        /* a forced -d that cannot be opened stays a hard error, like
         * every other command */
        fd = open_keyboard(dev);
        if (fd < 0)
            return 1; /* open error already printed */
    } else {
        /* Without a keyboard the device half is skipped, but the
         * host-side half (the saved state) still runs; enumerate
         * first so a simply-absent keyboard is not reported as an
         * error by open_keyboard. */
        for_each_hidraw(cb_hidraw);
        if (!g_ndevs)
            say("full-reset: no keyboard reachable; "
                "the keyboard itself was not reset\n");
        else if ((fd = open_keyboard(NULL)) < 0)
            return 1; /* open error already printed */
    }
    if (fd >= 0) {
        if (reset_keyboard())
            return 1;
    }
    state_unlink("effect");
    state_unlink("perkey");
    state_rmdir();
    say("full-reset: saved state in ~/.config/gmk67ctl/ removed\n");
    return 0;
}

int cmd_restore(const char *dev, int argc, char **argv)
{
    int perkey = 1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--no-per-key"))
            perkey = 0;
        else
            return bad_opt("restore", argv[i]);
    }
    fd = open_keyboard(dev);
    if (fd < 0)
        return 1;
    return restore_state(perkey);
}
