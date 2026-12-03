#include "gmk67ctl.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>

int send_light_page(const uint8_t page[RS])
{
    if (txn_begin())
        return 1;
    uint8_t hdr[] = { 0x04, 0x13, 0, 0, 0, 0, 0, 0, 1 };
    if (hid_send(hdr, 9))
        return 1;
    if (hid_send(page, RS))
        return 1;
    return txn_end();
}
int send_pages(uint8_t cmd, const uint8_t area[AREA])
{
    uint8_t hdr[] = { 0x04, cmd, 0, 0, 0, 0, 0, 0, 9 };
    if (hid_send(hdr, 9))
        return 1;
    for (int i = 0; i < 9; i++)
        if (hid_send(&area[i * RS], RS))
            return 1;
    return 0;
}

/* Trailer + begin/end transaction + send_pages: the shared write path of the
 * per-key area (0x23) and both layer tables (0x11 top, 0x27 fn). */
int write_area(uint8_t cmd, uint8_t area[AREA])
{
    area[AREA - 2] = 0xaa;
    area[AREA - 1] = 0x55;
    if (txn_begin())
        return 1;
    if (send_pages(cmd, area))
        return 1;
    return txn_end();
}

int write_perkey_area(uint8_t area[AREA])
{
    return write_area(0x23, area);
}
int read_perkey_area(uint8_t area[AREA])
{
    if (txn_begin())
        return 1;
    /* A read request is not acknowledged with an echo: the reply to the
     * header already carries data page 0 (the write commands all echo,
     * but 04 f5 is a read request — probe on HFD801). So write the
     * header directly and consume the 9 pages ourselves; hid_send() would
     * reject the non-echoing reply and eat page 0. */
    uint8_t hdr[RS] = { 0 };
    hdr[0] = 0x04;
    hdr[1] = 0xf5;
    hdr[8] = 9;
    if (report_set(hdr))
        return 1;
    usleep(30000);
    for (int i = 0; i < 9; i++)
        if (report_get(&area[i * RS]))
            return 1;
    return txn_end();
}
