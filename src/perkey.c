#include "gmk67ctl.h"
#include <stdint.h>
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

/* perkey: -k key[,key...]=R,G,B|#RRGGBB|name (repeatable),
 * --all R,G,B|#RRGGBB|name, --brightness <0-16> */
int cmd_perkey(int colors[NPERKEY][3], int have[NPERKEY], int brightness,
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
