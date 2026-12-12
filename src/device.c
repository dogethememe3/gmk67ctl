#include "gmk67ctl.h"
#include <dirent.h>
#include <grp.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <linux/hidraw.h>

/* ---------------- device discovery ---------------- */

struct found_dev g_devs[16];
int g_ndevs = 0;

void cb_hidraw(const char *name, int iface)
{
    if (g_ndevs < 16) {
        snprintf(g_devs[g_ndevs].path, sizeof g_devs[0].path,
                 "/dev/%s", name);
        g_devs[g_ndevs].iface = iface;
        char prod_path[300], prod[64] = { 0 };
        snprintf(prod_path, sizeof prod_path,
                 "/sys/class/hidraw/%s/device/product", name);
        int pfd = open(prod_path, O_RDONLY);
        int pn = pfd >= 0 ? read(pfd, prod, sizeof prod - 1) : -1;
        if (pfd >= 0)
            close(pfd);
        if (pn > 0) {
            if (prod[pn - 1] == '\n')
                prod[pn - 1] = 0;
            else
                prod[pn] = 0;
        }
        snprintf(g_devs[g_ndevs].product, sizeof g_devs[0].product,
                 "%s", prod);
        g_ndevs++;
    }
}

/* The HID bus id (.0004/.0005) is not the USB interface number; read the
 * real one from the parent USB interface directory in sysfs. */
static int usb_iface_of(const char *hidraw_name)
{
    char path[320];
    snprintf(path, sizeof path,
             "/sys/class/hidraw/%s/device/../bInterfaceNumber", hidraw_name);
    int f = open(path, O_RDONLY);
    if (f < 0)
        return -1;
    char b[8] = { 0 };
    int n = read(f, b, sizeof b - 1);
    close(f);
    if (n > 0 && b[n - 1] == '\n')
        b[n - 1] = 0;
    int v;
    if (n > 0 && parse_int(b, &v) == 0)
        return v;
    return -1;
}

void for_each_hidraw(void (*cb)(const char *name, int iface))
{
    g_ndevs = 0; /* the list is rebuilt on every call */
    DIR *d = opendir("/sys/class/hidraw");
    if (!d)
        return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (strncmp(e->d_name, "hidraw", 6))
            continue;
        char link[256], target[256];
        if (snprintf(link, sizeof link, "/sys/class/hidraw/%s/device",
                     e->d_name) >= (int)sizeof link)
            continue;
        int n = readlink(link, target, sizeof target - 1);
        if (n < 0)
            continue;
        target[n] = 0;
        const char *p = strrchr(target, '/');
        p = p ? p + 1 : target;
        int bus, ven, prod;
        /* the bus-id instance is hex and not the USB interface number;
         * report -1 (unknown) when sysfs has no answer, so the device
         * is never mistaken for the vendor channel (interface 0) */
        if (sscanf(p, "%x:%x:%x.%*d", &bus, &ven, &prod) == 3 &&
            ven == VID && prod == PID)
            cb(e->d_name, usb_iface_of(e->d_name));
    }
    closedir(d);
}

/* Fail early with an actionable message when the current user cannot
 * open the device node: the udev rule from NOTES must be in effect
 * (node owned root:input with group r/w) and the user must be in the
 * input group. Root bypasses both. Returns 1 when the node is not
 * accessible (message printed via err()), 0 otherwise. */
static int check_device_access(const char *path)
{
    if (geteuid() == 0)
        return 0;
    struct stat st;
    if (stat(path, &st) < 0)
        return 0; /* let open() report the real error */
    if (access(path, R_OK | W_OK) == 0)
        return 0;

    char grp[64] = "?";
    struct group *g = getgrgid(st.st_gid);
    if (g && g->gr_name)
        snprintf(grp, sizeof grp, "%s", g->gr_name);

    int in_input = 0;
    struct group *ig = getgrnam("input");
    if (ig) {
        int n = getgroups(0, NULL);
        if (n >= 0) {
            gid_t *gids = malloc((size_t)n * sizeof *gids);
            if (gids && getgroups(n, gids) == n) {
                for (int i = 0; i < n; i++)
                    if (gids[i] == ig->gr_gid) {
                        in_input = 1;
                        break;
                    }
            }
            free(gids);
        }
    }

    if (strcmp(grp, "input") != 0) {
        err("cannot access %s (owner root:%s, mode %03o): the udev "
            "rule is\n"
            "not in effect; install it (see `man gmk67ctl`, NOTES), "
            "then run:\n"
            "  sudo udevadm control --reload-rules && sudo udevadm "
            "trigger\n",
            path, grp, st.st_mode & 0777);
    } else if (!in_input) {
        err("cannot access %s: you are not in the 'input' group; add "
            "your\n"
            "user, then log out and back in:\n"
            "  sudo usermod -aG input $USER\n",
            path);
    } else {
        err("cannot access %s (owner root:%s, mode %03o)\n",
            path, grp, st.st_mode & 0777);
    }
    errno = EACCES; /* so callers report "Permission denied" on open */
    return 1;
}

/* Fail-early access check, then open the node. */
int open_dev(const char *path)
{
    if (check_device_access(path))
        return -1;
    return open(path, O_RDWR);
}

int open_keyboard(const char *forced)
{
    if (forced) {
        fd = open_dev(forced);
        if (fd < 0)
            err("cannot open %s: %s\n", forced, strerror(errno));
        return fd;
    }
    for_each_hidraw(cb_hidraw);
    for (int i = 0; i < g_ndevs; i++)
        if (g_devs[i].iface == 0) {
            if (strcasestr(g_devs[i].product, "dongle"))
                say("warning: %s is the 2.4G dongle; it does not "
                    "accept vendor reports (use the USB cable)\n",
                    g_devs[i].path);
            fd = open_dev(g_devs[i].path);
            return fd;
        }
    if (g_ndevs > 0) {
        fd = open_dev(g_devs[0].path);
        if (fd >= 0)
            say("warning: opened %s (no interface 0 found)\n",
                g_devs[0].path);
        return fd;
    }
    err("no GMK67 (05ac:024f) found\n");
    return -1;
}
