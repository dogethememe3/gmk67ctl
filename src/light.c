#include "gmk67ctl.h"
#include <stdint.h>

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

int cmd_light(const struct light_state *s)
{
    uint8_t page[RS] = { 0 };
    build_light_page(s, page);
    return send_light_page(page);
}
