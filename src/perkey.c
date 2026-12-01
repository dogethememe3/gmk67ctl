#include "gmk67ctl.h"
#include <stdint.h>

/* perkey: -k key[,key...]=R,G,B|#RRGGBB|name (repeatable),
 * --all R,G,B|#RRGGBB|name, --brightness <0-16> */
int cmd_perkey(int colors[NPERKEY][3], int have[NPERKEY], int brightness,
                      const int base_rgb[3])
{
    uint8_t area[AREA] = { 0 };
    /* Custom mode (0x80) only lights keys that have an entry in the
     * per-key area: every slot is written, using the base color for keys
     * without a custom entry and the custom color for the rest. */
    for (int i = 0; i < NPERKEY; i++) {
        const int *c = have[i] ? colors[i] : base_rgb;
        area[i * 4] = (uint8_t)i;
        area[i * 4 + 1] = c[0];
        area[i * 4 + 2] = c[1];
        area[i * 4 + 3] = c[2];
    }

    if (write_perkey_area(area))
        return 1;

    /* switch to per-key custom mode (0x80) */
    uint8_t page[RS] = { 0 };
    page[0] = 0x80;
    page[8] = 1;
    page[9] = brightness;
    page[10] = 0x0f;
    page[14] = 0xaa;
    page[15] = 0x55;
    return send_light_page(page);
}
