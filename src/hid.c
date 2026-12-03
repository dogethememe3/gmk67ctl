#include "gmk67ctl.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/hidraw.h>

/* ---------------- transport ---------------- */

int report_set(const uint8_t r[RS])
{
    uint8_t buf[RS + 1];
    buf[0] = 0; /* report id */
    memcpy(buf + 1, r, RS);
    if (ioctl(fd, HIDIOCSFEATURE(RS + 1), buf) < 0) {
        err("failed to send HID feature report: %s\n", strerror(errno));
        return -1;
    }
    return 0;
}

int report_get(uint8_t r[RS])
{
    uint8_t buf[RS + 1];
    memset(buf, 0, sizeof buf);
    buf[0] = 0;
    if (ioctl(fd, HIDIOCGFEATURE(RS + 1), buf) < 0) {
        err("failed to get HID feature report: %s\n", strerror(errno));
        return -1;
    }
    memcpy(r, buf + 1, RS);
    return 0;
}

int hid_send(const uint8_t payload[], int len)
{
    if (len < 0 || len > RS) {
        err("internal error: payload length %d out of range\n", len);
        return -1;
    }
    uint8_t buf[RS] = { 0 };
    memcpy(buf, payload, len);
    if (report_set(buf))
        return -1;
    usleep(30000);
    uint8_t resp[RS];
    if (report_get(resp))
        return -1;
    /* the reply always leads with the command's first two bytes; if
     * the device ignored the write, the previous report is returned
     * instead, which never starts the same way in this protocol
     * (headers 04 xx, pages effect/key-index led) */
    if (resp[0] != buf[0] || resp[1] != buf[1]) {
        err("device did not accept the command (no echo); it may not "
            "be supported by this firmware\n");
        return -1;
    }
    return 0;
}

int txn_begin(void) { uint8_t b[] = { 0x04, 0x18 }; return hid_send(b, 2); }
int txn_end(void)   { uint8_t e[] = { 0x04, 0xf0 }; return hid_send(e, 2); }
