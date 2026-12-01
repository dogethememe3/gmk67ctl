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
    struct light_state white = {
        .effect = 1, .rgb = { 255, 255, 255 }, .brightness = 16, .speed = 11
    };
    return cmd_light(&white);
}

int cmd_reset(void)
{
    uint8_t zero[AREA] = { 0 };
    if (!g_quiet)
        fprintf(stderr, "resetting keymap layers, macros and lighting to defaults...\n");
    if (write_layer(0x11, zero))
        return 1;
    if (write_layer(0x27, zero))
        return 1;
    const char *texts[64] = { "" };
    int delays[64] = { 0 };
    if (cmd_macro(texts, delays, 1))
        return 1;
    /* clear the per-key color area and restore factory-default lighting */
    return reset_perkey();
}

/* Re-apply the last lighting state saved in ~/.config/gmk67ctl/ to the
 * keyboard. With perkey, also restore per-key colors afterwards, so the
 * keyboard ends up in per-key custom mode. */
int cmd_restore(int perkey)
{
    int applied = 0;

    struct light_state st;
    if (load_light_state(&st) == 0) {
        if (cmd_light(&st))
            return 1;
        say("restored lighting: effect: %d rgb: %d,%d,%d brightness: %d speed: %d direction: %d\n",
            st.effect, st.rgb[0], st.rgb[1], st.rgb[2], st.brightness,
            st.speed, st.direction);
        applied = 1;
    }

    if (perkey) {
        int colors[143][3] = { 0 }, have[143] = { 0 }, pb = 15;
        int has_base = 0, base[3] = { 0 };
        int nkeys = load_perkey(colors, have, &pb, &has_base, base);
        if (nkeys > 0) {
            if (cmd_perkey(colors, have, pb, base))
                return 1;
            say("restored per-key colors: %d key(s), brightness %d\n", nkeys, pb);
            applied = 1;
        } else
            say("note: no saved per-key state in ~/.config/gmk67ctl/\n");
    }

    if (!applied)
        say("nothing to restore: no saved lighting state in "
            "~/.config/gmk67ctl/\n");
    return 0;
}
