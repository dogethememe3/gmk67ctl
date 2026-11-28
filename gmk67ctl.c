/* gmk67ctl - CLI control for the Zuoya GMK67 keyboard (USB 05ac:024f) on Linux.
 *
 * Protocol reverse-engineered from the vendor driver traffic by
 * bitten-security/zuoya-gmk67 and yasasgit/gmk67-openrgb, and verified on
 * hardware. Transport: 64-byte HID feature reports (no report id) on
 * interface 0; every command is SET_REPORT followed by GET_REPORT (the
 * reply echoes the command). Wired USB only.
 */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <grp.h>
#include <dirent.h>
#include <ctype.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <linux/hidraw.h>

#define VID 0x05ac
#define PID 0x024f
#define RS 64
#define AREA 576     /* 9 pages of RS: one effect/layer/per-key/macro area */
#define NPERKEY 143  /* per-key slots 0..142; slot 143 is the aa 55 trailer */
#define STATE_MAX 8192 /* saved-state buffers; worst case content ~5.4k */

static int fd = -1;
static int g_quiet = 0;

static void say(const char *fmt, ...)
{
    if (g_quiet)
        return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stdout, fmt, ap);
    va_end(ap);
}

/* The value of the option at *i; a clean error (not a crash) when it is
 * missing, e.g. `light -c` with no value. */
static const char *opt_value(int *i, int argc, char **argv, const char *opt)
{
    if (*i + 1 >= argc) {
        fprintf(stderr, "%s needs a value\n", opt);
        exit(1);
    }
    return argv[++*i];
}

/* True when arg is either form of an option. */
static int is_opt(const char *arg, const char *short_form, const char *long_form)
{
    return !strcmp(arg, short_form) || !strcmp(arg, long_form);
}

/* The numeric value of the option at *i (same errors as opt_value). */
static int opt_int(int *i, int argc, char **argv, const char *opt)
{
    return atoi(opt_value(i, argc, argv, opt));
}

/* The standard "unknown option for this command" error; returns 1 so callers
 * can write `return bad_opt(cmd, argv[i]);`. cmd is the command name as it
 * appears in usage ("light", "per-key", ...), so the message is unchanged. */
static int bad_opt(const char *cmd, const char *arg)
{
    fprintf(stderr, "bad %s option %s\n", cmd, arg);
    return 1;
}

/* The standard unknown-key error. */
static void unknown_key(const char *key)
{
    fprintf(stderr, "unknown key '%s' (see: gmk67ctl keys)\n", key);
}

/* ---------------- host-side state ----------------
 *
 * The keyboard exposes no read for anything it applies: the only read
 * command (04 f5) returns an undecodable 36-entry region, not the
 * per-key color area. So gmk67ctl remembers what it last set, and
 * running it without a command shows that, clearly labelled as last-set state.
 *
 * effect: one line "id r g b random brightness speed direction"
 * perkey: "brightness N" then one "idx r g b" line per custom key */

static void state_path(char *buf, size_t n, const char *name)
{
    const char *xdg = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    if (xdg && *xdg)
        snprintf(buf, n, "%s/gmk67ctl/%s", xdg, name);
    else
        snprintf(buf, n, "%s/.config/gmk67ctl/%s",
                 home && *home ? home : "/root", name);
}

static int state_write(const char *name, const char *val)
{
    char path[300], dir[300];
    state_path(path, sizeof path, name);
    const char *sl = strrchr(path, '/');
    snprintf(dir, sizeof dir, "%.*s", (int)(sl - path), path);

    if (access(path, F_OK) != 0) {
        /* first write: create the whole chain (mkdir alone would fail
         * with ENOENT when a parent such as ~/.config is missing) */
        for (char *p = dir + 1; *p; p++)
            if (*p == '/') {
                *p = 0;
                mkdir(dir, 0755); /* EEXIST is fine */
                *p = '/';
            }
        if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
            fprintf(stderr, "cannot create %s: %s\n",
                    dir, strerror(errno));
            return -1;
        }
    }
    int f = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (f < 0) {
        fprintf(stderr, "cannot write %s: %s\n", path, strerror(errno));
        return -1;
    }
    int n = (int)strlen(val);
    int w = (int)write(f, val, n);
    close(f);
    if (w != n) {
        fprintf(stderr, "cannot write %s: %s\n", path, strerror(errno));
        return -1;
    }
    return 0;
}

static int state_read(const char *name, char *buf, size_t n)
{
    char path[300];
    state_path(path, sizeof path, name);
    int f = open(path, O_RDONLY);
    if (f < 0)
        return -1;
    int r = read(f, buf, n - 1);
    close(f);
    if (r < 0)
        return -1;
    buf[r] = 0;
    return r;
}

static void state_unlink(const char *name)
{
    char path[300];
    state_path(path, sizeof path, name);
    unlink(path); /* -1 when absent, which is fine */
}

/* Remove the config directory, best effort (only succeeds when empty). */
static void state_rmdir(void)
{
    char path[300];
    state_path(path, sizeof path, ".");
    size_t len = strlen(path);
    if (len >= 2 && path[len - 1] == '.' && path[len - 2] == '/')
        path[len - 2] = 0;
    rmdir(path);
}

/* The lighting options gmk67ctl remembers and applies as one unit. */
struct light_state {
    int effect;
    int rgb[3];
    int random;
    int brightness;
    int speed;
    int direction;
};

static int save_light_state(const struct light_state *s)
{
    char val[64];
    snprintf(val, sizeof val, "%d %d %d %d %d %d %d %d\n",
             s->effect, s->rgb[0], s->rgb[1], s->rgb[2], s->random,
             s->brightness, s->speed, s->direction);
    return state_write("effect", val);
}

static void clear_effect(void)
{
    state_unlink("effect");
}

/* Returns 0 on success; nothing is written to *s on failure. Missing fields
 * fall back to the light defaults. Accepts the old single-int format as well. */
static int load_light_state(struct light_state *s)
{
    char buf[128] = { 0 };
    if (state_read("effect", buf, sizeof buf) < 0)
        return -1;
    int v[8] = { 1, 255, 255, 255, 0, 16, 11, 0 };
    if (sscanf(buf, "%d %d %d %d %d %d %d %d", &v[0], &v[1], &v[2],
               &v[3], &v[4], &v[5], &v[6], &v[7]) < 1)
        return -1;
    if (v[0] < 1 || v[0] > 19)
        return -1; /* normal effects only */
    s->effect = v[0];
    for (int i = 0; i < 3; i++)
        s->rgb[i] = v[1 + i];
    s->random = v[4];
    s->brightness = v[5];
    s->speed = v[6];
    s->direction = v[7];
    return 0;
}

static int save_perkey(const int colors[NPERKEY][3], const int have[NPERKEY],
                       int brightness, const int base_rgb[3])
{
    /* Sized for the worst case a state file can produce: header + 143 lines
     * of "142 2147483647 2147483647 2147483647" (~5.4k).  The previous
     * 2048-byte buffer overflowed once pos reached sizeof val, because
     * sizeof val - pos then wrapped to a huge size_t. */
    char val[STATE_MAX];
    int pos = snprintf(val, sizeof val, "brightness %d\n", brightness);
    pos += snprintf(val + pos, sizeof val - pos, "base %d %d %d\n",
                    base_rgb[0], base_rgb[1], base_rgb[2]);
    for (int i = 0; i < NPERKEY; i++)
        if (have[i])
            pos += snprintf(val + pos, sizeof val - pos, "%d %d %d %d\n",
                            i, colors[i][0], colors[i][1], colors[i][2]);
    return state_write("perkey", val);
}

/* Returns the number of custom keys, or -1 when nothing was set.
 * When the state has a base line, *has_base is set to 1 and base_rgb
 * holds the color the non-custom keys were filled with. */
static int load_perkey(int colors[NPERKEY][3], int have[NPERKEY], int *brightness,
                       int *has_base, int base_rgb[3])
{
    char buf[STATE_MAX] = { 0 };
    if (state_read("perkey", buf, sizeof buf) < 0)
        return -1;
    *brightness = 15;
    *has_base = 0;
    base_rgb[0] = base_rgb[1] = base_rgb[2] = 0;
    int nset = 0;
    for (char *line = buf; *line; ) {
        char *nl = strchr(line, '\n');
        if (nl)
            *nl = 0;
        if (!strncmp(line, "brightness ", 11)) {
            *brightness = atoi(line + 11);
        } else if (!strncmp(line, "base ", 5)) {
            if (sscanf(line + 5, "%d %d %d", &base_rgb[0], &base_rgb[1],
                       &base_rgb[2]) == 3)
                *has_base = 1;
        } else {
            int v[4];
            if (sscanf(line, "%d %d %d %d", &v[0], &v[1], &v[2], &v[3]) == 4 &&
                v[0] >= 0 && v[0] < NPERKEY) {
                colors[v[0]][0] = v[1];
                colors[v[0]][1] = v[2];
                colors[v[0]][2] = v[3];
                have[v[0]] = 1;
                nset++;
            }
        }
        line = nl ? nl + 1 : line + strlen(line);
    }
    return nset;
}

/* ---------------- device discovery ---------------- */

struct found_dev {
    char path[64];
    char product[64];
    int iface;
};
static struct found_dev g_devs[16];
static int g_ndevs = 0;

static void cb_hidraw(const char *name, int iface)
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
    return n > 0 ? atoi(b) : -1;
}

static void for_each_hidraw(void (*cb)(const char *name, int iface))
{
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
        int bus, ven, prod, iface;
        if (sscanf(p, "%x:%x:%x.%d", &bus, &ven, &prod, &iface) == 4 &&
            ven == VID && prod == PID) {
            int uif = usb_iface_of(e->d_name);
            cb(e->d_name, uif >= 0 ? uif : iface);
        }
    }
    closedir(d);
}

/* Fail early with an actionable message when the current user cannot
 * open the device node: the udev rule from NOTES must be in effect
 * (node owned root:input with group r/w) and the user must be in the
 * input group. Root bypasses both. */
static void check_device_access(const char *path)
{
    if (geteuid() == 0)
        return;
    struct stat st;
    if (stat(path, &st) < 0)
        return; /* let open() report the real error */
    if (access(path, R_OK | W_OK) == 0)
        return;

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
        fprintf(stderr,
                "cannot access %s (owner root:%s, mode %03o): the udev "
                "rule is\n"
                "not in effect; install it (see `man gmk67ctl`, NOTES), "
                "then run:\n"
                "  sudo udevadm control --reload-rules && sudo udevadm "
                "trigger\n",
                path, grp, st.st_mode & 0777);
    } else if (!in_input) {
        fprintf(stderr,
                "cannot access %s: you are not in the 'input' group; add "
                "your\n"
                "user, then log out and back in:\n"
                "  sudo usermod -aG input $USER\n",
                path);
    } else {
        fprintf(stderr,
                "cannot access %s (owner root:%s, mode %03o)\n",
                path, grp, st.st_mode & 0777);
    }
    exit(1);
}

/* Fail-early access check, then open the node. */
static int open_dev(const char *path)
{
    check_device_access(path);
    return open(path, O_RDWR);
}

static int open_keyboard(const char *forced)
{
    if (forced) {
        fd = open_dev(forced);
        if (fd < 0)
            fprintf(stderr, "cannot open %s: %s\n", forced, strerror(errno));
        return fd;
    }
    for_each_hidraw(cb_hidraw);
    for (int i = 0; i < g_ndevs; i++)
        if (g_devs[i].iface == 0) {
            if (strcasestr(g_devs[i].product, "dongle"))
                fprintf(stderr,
                        "warning: %s is the 2.4G dongle; it does not "
                        "accept vendor reports (use the USB cable)\n",
                        g_devs[i].path);
            fd = open_dev(g_devs[i].path);
            return fd;
        }
    if (g_ndevs > 0) {
        fd = open_dev(g_devs[0].path);
        if (fd >= 0)
            fprintf(stderr, "warning: opened %s (no interface 0 found)\n",
                    g_devs[0].path);
        return fd;
    }
    fprintf(stderr, "no GMK67 (05ac:024f) found\n");
    return -1;
}

/* ---------------- transport ---------------- */

static int report_set(const uint8_t r[RS])
{
    uint8_t buf[RS + 1];
    buf[0] = 0; /* report id */
    memcpy(buf + 1, r, RS);
    if (ioctl(fd, HIDIOCSFEATURE(RS + 1), buf) < 0) {
        fprintf(stderr, "failed to send HID feature report: %s\n",
                strerror(errno));
        return -1;
    }
    return 0;
}

static int report_get(uint8_t r[RS])
{
    uint8_t buf[RS + 1];
    memset(buf, 0, sizeof buf);
    buf[0] = 0;
    if (ioctl(fd, HIDIOCGFEATURE(RS + 1), buf) < 0) {
        fprintf(stderr, "failed to get HID feature report: %s\n",
                strerror(errno));
        return -1;
    }
    memcpy(r, buf + 1, RS);
    return 0;
}

static int send(const uint8_t payload[], int len)
{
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
        fprintf(stderr,
                "device did not accept the command (no echo); it may not "
                "be supported by this firmware\n");
        return -1;
    }
    return 0;
}

static int txn_begin(void) { uint8_t b[] = { 0x04, 0x18 }; return send(b, 2); }
static int txn_end(void)   { uint8_t e[] = { 0x04, 0xf0 }; return send(e, 2); }

/* ---------------- tables ---------------- */

static const struct { const char *name; int idx; } KEYS[] = {
    { "esc", 1 },
    { "1", 20 }, { "2", 21 }, { "3", 22 }, { "4", 23 }, { "5", 24 },
    { "6", 25 }, { "7", 26 }, { "8", 27 }, { "9", 28 }, { "0", 29 },
    { "-", 30 }, { "=", 31 }, { "backspace", 103 },
    { "tab", 37 },
    { "q", 38 }, { "w", 39 }, { "e", 40 }, { "r", 41 }, { "t", 42 },
    { "y", 43 }, { "u", 44 }, { "i", 45 }, { "o", 46 }, { "p", 47 },
    { "[", 48 }, { "]", 49 }, { "\\", 67 }, { "del", 119 },
    { "caps", 55 },
    { "a", 56 }, { "s", 57 }, { "d", 58 }, { "f", 59 }, { "g", 60 },
    { "h", 61 }, { "j", 62 }, { "k", 63 }, { "l", 64 }, { ";", 65 },
    { "'", 66 }, { "enter", 85 }, { "pgup", 118 },
    { "lshift", 73 },
    { "z", 74 }, { "x", 75 }, { "c", 76 }, { "v", 77 }, { "b", 78 },
    { "n", 79 }, { "m", 80 }, { ",", 81 }, { ".", 82 }, { "/", 83 },
    { "rshift", 84 }, { "up", 101 }, { "pgdn", 121 },
    { "lctrl", 91 }, { "win", 92 }, { "lalt", 93 }, { "space", 94 },
    { "ralt", 95 }, { "fn", 96 },
    { "left", 99 }, { "down", 100 }, { "right", 102 },
};
static const int NKEYS = sizeof KEYS / sizeof KEYS[0];

struct effect_def { const char *name; int id; };
static const struct effect_def EFFECTS[] = {
    { "static", 1 }, { "single-on", 2 }, { "single-off", 3 },
    { "glittering", 4 }, { "falling", 5 }, { "colorful", 6 },
    { "breath", 7 }, { "spectrum", 8 }, { "outward", 9 },
    { "scrolling", 10 }, { "rolling", 11 }, { "rotating", 12 },
    { "explode", 13 }, { "launch", 14 }, { "ripples", 15 },
    { "flowing", 16 }, { "pulsating", 17 }, { "tilt", 18 },
    { "shuttle", 19 }, { "off", 0 },
};
static const int NEFFECTS = sizeof EFFECTS / sizeof EFFECTS[0];

/* HID usages for remap targets (same set the vendor app offers) */
struct usage_def { const char *name; int usage; int media; };
static const struct usage_def USAGES[] = {
    { "esc", 0x29, 0 }, { "tab", 0x2b, 0 }, { "enter", 0x28, 0 },
    { "space", 0x2c, 0 }, { "backspace", 0x2a, 0 }, { "delete", 0x4c, 0 },
    { "insert", 0x49, 0 }, { "home", 0x4a, 0 }, { "end", 0x4d, 0 },
    { "pgup", 0x4b, 0 }, { "pgdn", 0x4e, 0 }, { "printscreen", 0x46, 0 },
    { "scrolllock", 0x47, 0 }, { "pause", 0x48, 0 }, { "caps", 0x39, 0 },
    { "up", 0x52, 0 }, { "down", 0x51, 0 }, { "left", 0x50, 0 },
    { "right", 0x4f, 0 },
    { "lctrl", 0xe0, 0 }, { "lshift", 0xe1, 0 }, { "lalt", 0xe2, 0 },
    { "win", 0xe3, 0 }, { "rctrl", 0xe4, 0 }, { "rshift", 0xe5, 0 },
    { "ralt", 0xe6, 0 }, { "menu", 0x65, 0 },
    { "f1", 0x3a, 0 }, { "f2", 0x3b, 0 }, { "f3", 0x3c, 0 }, { "f4", 0x3d, 0 },
    { "f5", 0x3e, 0 }, { "f6", 0x3f, 0 }, { "f7", 0x40, 0 }, { "f8", 0x41, 0 },
    { "f9", 0x42, 0 }, { "f10", 0x43, 0 }, { "f11", 0x44, 0 }, { "f12", 0x45, 0 },
    { "volup", 0xe9, 1 }, { "voldown", 0xea, 1 }, { "mute", 0xe2, 1 },
    { "playpause", 0xcd, 1 }, { "stop", 0xb7, 1 },
    { "prev", 0xb6, 1 }, { "next", 0xb5, 1 }, { "calc", 0x192, 1 },
    { "email", 0x18a, 1 }, { "mediaplayer", 0x183, 1 },
    { "browserhome", 0x223, 1 }, { "browserrefresh", 0x227, 1 },
    { "browserstop", 0x226, 1 }, { "browserback", 0x224, 1 },
    { "browserforward", 0x225, 1 }, { "favorites", 0x22a, 1 },
    { "search", 0x221, 1 },
    { "a", 0x04, 0 }, { "b", 0x05, 0 }, { "c", 0x06, 0 }, { "d", 0x07, 0 },
    { "e", 0x08, 0 }, { "f", 0x09, 0 }, { "g", 0x0a, 0 }, { "h", 0x0b, 0 },
    { "i", 0x0c, 0 }, { "j", 0x0d, 0 }, { "k", 0x0e, 0 }, { "l", 0x0f, 0 },
    { "m", 0x10, 0 }, { "n", 0x11, 0 }, { "o", 0x12, 0 }, { "p", 0x13, 0 },
    { "q", 0x14, 0 }, { "r", 0x15, 0 }, { "s", 0x16, 0 }, { "t", 0x17, 0 },
    { "u", 0x18, 0 }, { "v", 0x19, 0 }, { "w", 0x1a, 0 }, { "x", 0x1b, 0 },
    { "y", 0x1c, 0 }, { "z", 0x1d, 0 },
    { "1", 0x1e, 0 }, { "2", 0x1f, 0 }, { "3", 0x20, 0 }, { "4", 0x21, 0 },
    { "5", 0x22, 0 }, { "6", 0x23, 0 }, { "7", 0x24, 0 }, { "8", 0x25, 0 },
    { "9", 0x26, 0 }, { "0", 0x27, 0 },
};
static const int NUSAGES = sizeof USAGES / sizeof USAGES[0];

static int key_index(const char *name)
{
    for (int i = 0; i < NKEYS; i++)
        if (!strcasecmp(KEYS[i].name, name))
            return KEYS[i].idx;
    return -1;
}

static const char *key_name_by_index(int idx)
{
    for (int i = 0; i < NKEYS; i++)
        if (KEYS[i].idx == idx)
            return KEYS[i].name;
    return NULL;
}

static const struct effect_def *effect_by_name(const char *name)
{
    for (int i = 0; i < NEFFECTS; i++)
        if (!strcasecmp(EFFECTS[i].name, name))
            return &EFFECTS[i];
    return NULL;
}

static const char *effect_name_by_id(int id)
{
    for (int i = 0; i < NEFFECTS; i++)
        if (EFFECTS[i].id == id)
            return EFFECTS[i].name;
    return NULL;
}

static const struct usage_def *usage_by_name(const char *name)
{
    for (int i = 0; i < NUSAGES; i++)
        if (!strcasecmp(USAGES[i].name, name))
            return &USAGES[i];
    return NULL;
}

/* ---------------- commands ---------------- */

static void cmd_list(void)
{
    for_each_hidraw(cb_hidraw);
    if (!g_ndevs) {
        say("no GMK67 devices found\n");
        return;
    }
    for (int i = 0; i < g_ndevs; i++)
        say("%s  (interface %d%s%s)\n", g_devs[i].path, g_devs[i].iface,
            g_devs[i].iface == 0 ? ", vendor channel" : "",
            g_devs[i].product[0] ? " - " : "");
    for (int i = 0; i < g_ndevs; i++)
        say("      %s\n", g_devs[i].product);
}

static void cmd_keys(void)
{
    for (int i = 0; i < NKEYS; i++)
        say("%-10s %d\n", KEYS[i].name, KEYS[i].idx);
}

static void cmd_effects(void)
{
    for (int i = 0; i < NEFFECTS; i++)
        say("%-10s %d\n", EFFECTS[i].name, EFFECTS[i].id);
}

/* Preset colors — the vendor app palette (what FN+-> cycles through).
   -c accepts one of these names, #RRGGBB, or an explicit R,G,B. */
struct color_def { const char *name; int rgb[3]; };
static const struct color_def COLORS[] = {
    { "red",     { 255,   0,   0 } },  /* #ff0000 */
    { "orange",  { 255, 122,   0 } },  /* #ff7a00 */
    { "yellow",  { 255, 208,   0 } },  /* #ffd000 */
    { "green",   {   0, 255,   0 } },  /* #00ff00 */
    { "cyan",    {   0, 255, 208 } },  /* #00ffd0 */
    { "blue",    {   0, 162, 255 } },  /* #00a2ff */
    { "indigo",  {   0,   0, 255 } },  /* #0000ff */
    { "purple",  { 128,   0, 255 } },  /* #8000ff */
    { "magenta", { 255,   0, 255 } },  /* #ff00ff */
    { "pink",    { 255,   0, 128 } },  /* #ff0080 */
    { "white",   { 255, 255, 255 } },  /* #ffffff */
    { "black",   {   0,   0,   0 } },  /* #000000 */
};
static const int NCOLORS = sizeof COLORS / sizeof COLORS[0];

static void cmd_colors(void)
{
    for (int i = 0; i < NCOLORS; i++)
        say("%-10s %d,%d,%d\n", COLORS[i].name, COLORS[i].rgb[0],
            COLORS[i].rgb[1], COLORS[i].rgb[2]);
}

static const struct color_def *color_by_name(const char *name)
{
    for (int i = 0; i < NCOLORS; i++)
        if (!strcasecmp(COLORS[i].name, name))
            return &COLORS[i];
    return NULL;
}

static const char *color_name_by_rgb(int r, int g, int b)
{
    for (int i = 0; i < NCOLORS; i++)
        if (COLORS[i].rgb[0] == r && COLORS[i].rgb[1] == g &&
            COLORS[i].rgb[2] == b)
            return COLORS[i].name;
    return NULL;
}

/* One lighting page: begin, 0x13 header, the page, end.  Used for the main
 * light effect and for the per-key custom-mode switch. */
static int send_light_page(const uint8_t page[RS])
{
    if (txn_begin())
        return 1;
    uint8_t hdr[] = { 0x04, 0x13, 0, 0, 0, 0, 0, 0, 1 };
    if (send(hdr, 9))
        return 1;
    if (send(page, RS))
        return 1;
    return txn_end();
}

static int cmd_light(const struct light_state *s)
{
    uint8_t page[RS] = { 0 };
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
    return send_light_page(page);
}

static void light_help(void)
{
    puts(
        "gmk67ctl light [-e|--effect <effect>] [-c|--color R,G,B|#RRGGBB|name] "
        "[-r|--random]"
        "\n"
        "                  [-b|--brightness <0-16>] [-s|--speed <0-16>] "
        "[-d|--direction <0-3>]"
        "\n"
        "gmk67ctl light per-key -k <key>[,<key>...]=R,G,B|#RRGGBB|name ... [...]\n"
        "\n"
        "  -e, --effect <effect>     effect name or id (see `gmk67ctl effects`); "
        "`off` turns the light off\n"
        "  -c, --color <color>       preset name (see `gmk67ctl colors`), #RRGGBB, "
        "or R,G,B\n"
        "  -r, --random              random/rainbow color (overridden by -c)\n"
        "  -b, --brightness <0-16>   brightness; 0 turns the light off\n"
        "  -s, --speed <0-16>        speed; 0 freezes the animation\n"
        "  -d, --direction <0-3>     direction\n"
        "  -h, --help                show this help\n"
        "\n"
        "  Any option omitted keeps the last value set by gmk67ctl\n"
        "  (factory defaults when nothing was set yet).\n"
        "  -b alone (no -e/-c/-r/-s/-d) updates the per-key brightness\n"
        "  when a per-key state is saved, without leaving per-key mode.\n"
        "\n"
        "  per-key:      set per-key colors and switch to per-key mode\n"
        "                (see `gmk67ctl light per-key -h`)\n");
}

static void perkey_help(void)
{
    puts(
        "gmk67ctl light per-key -k <key>[,<key>...]=R,G,B|#RRGGBB|name ... "
        "[--all R,G,B|#RRGGBB|name] [--brightness <0-16>] [--base <color>]\n"
        "\n"
        "  -k <key>[,<key>...]=<color>  set one or more keys (list "
        "separated by ',') to a color;\n"
        "                                <color>: preset name (see "
        "`colors`), #RRGGBB, or R,G,B\n"
        "  --all <color>            set every key to a color\n"
        "  --brightness <0-16>       per-key brightness (defaults to the\n"
        "                                previous per-key brightness, else\n"
        "                                the last main light brightness)\n"
        "  --base <color>           color the non-custom keys are filled\n"
        "                                with (defaults to the previously\n"
        "                                saved per-key base, else the last\n"
        "                                main light color)\n"
        "  -h, --help                show this help\n"
        "\n"
        "  Sets per-key colors and switches to per-key mode. Colors set\n"
        "  by earlier per-key runs are kept; only the keys named in this\n"
        "  run change. --base fills only keys without a custom entry, so\n"
        "  earlier custom keys keep their colors; use --all or\n"
        "  `reset --per-key` to clear them.\n");
}

static void cmd_help(const char *cmd)
{
    if (!strcmp(cmd, "light")) {
        light_help();
    } else if (!strcmp(cmd, "list")) {
        puts("gmk67ctl list\n\n  List the GMK67 devices detected on the system.");
    } else if (!strcmp(cmd, "keys")) {
        puts("gmk67ctl keys\n\n  List all key names and their per-key light indices.");
    } else if (!strcmp(cmd, "effects")) {
        puts("gmk67ctl effects\n\n  List the lighting effect names and ids.");
    } else if (!strcmp(cmd, "colors")) {
        puts("gmk67ctl colors\n\n  List the preset color names usable with -c / -k / --all.");
    } else if (!strcmp(cmd, "info")) {
        puts("gmk67ctl info\n\n  Request a state read from the device (best effort).");
    } else if (!strcmp(cmd, "remap")) {
        puts(
            "gmk67ctl remap [-l|--layer <top|fn>] [-k|--key <key>=<target>] ...\n"
            "\n"
            "  -l, --layer <top|fn>   which layer to write (default top)\n"
            "  -k, --key <key>=<target>  remap a key; target is a key name, a "
            "media name, macro:<slot>, or empty (none)\n"
            "  -h, --help             show this help\n"
            "\n"
            "  NOTE: replaces the whole layer table; unlisted keys return "
            "to their default function.\n");
    } else if (!strcmp(cmd, "macro")) {
        puts(
            "gmk67ctl macro [-k|--key <key>] [-t|--text '<text>'] "
            "[-d|--delay <ms>] ...\n"
            "               (repeat -k/-t pairs)\n"
            "\n"
            "  -k, --key <key>       key the macro is bound to\n"
            "  -t, --text '<text>'   the macro text; letters/digits/symbols "
            "plus\n"
            "                        {ENTER} {TAB} {ESC} etc.\n"
            "  -d, --delay <ms>      delay in ms after the preceding macro\n"
            "  -h, --help            show this help\n"
            "\n"
            "  Slots are assigned 0..n-1 in order; replaces all macros.\n"
            "  Bind a key afterwards with: gmk67ctl remap -l top "
            "-k <key>=macro:<slot>\n");
    } else if (!strcmp(cmd, "reset")) {
        puts("gmk67ctl reset [--per-key]\n\n  Restore the default keymap, clear all macros, and reset the\n  lighting to factory defaults (static white). Saved state in\n  ~/.config/gmk67ctl/ is kept; use `restore` to re-apply it.\n\n  --per-key           only clear the per-key colors: the per-key area on the keyboard (and exit per-key mode) plus the saved per-key state; the main lighting is re-applied from the last `light` state (factory defaults if none), and keymaps, macros and the effect state are untouched\n  -h, --help          show this help");
    } else if (!strcmp(cmd, "full-reset")) {
        puts("gmk67ctl full-reset\n\n  Same as `reset`, but also removes all saved state in\n  ~/.config/gmk67ctl/ (effect and per-key state files and their\n  directory), so the status output goes back to \"none set\".\n\n  Works without a keyboard: the keyboard is only reset when one\n  is found; the saved state is removed either way.\n\n  -h, --help          show this help");
    } else if (!strcmp(cmd, "restore")) {
        puts("gmk67ctl restore [--no-per-key]\n\n  Re-apply the last lighting state saved in\n  ~/.config/gmk67ctl/ to the keyboard, including per-key\n  colors (applied last, so the keyboard ends up in per-key mode\n  when per-key state is saved).\n\n  --no-per-key        restore the lighting only, skip per-key colors\n  -h, --help          show this help");
    }
}

static int parse_color(const char *s, int rgb[3])
{
    const struct color_def *c = color_by_name(s);
    if (c) {
        rgb[0] = c->rgb[0];
        rgb[1] = c->rgb[1];
        rgb[2] = c->rgb[2];
        return 0;
    }
    if (s[0] == '#') {
        const char *h = s + 1;
        size_t n = strlen(h);
        unsigned int r, g, b;
        if (n == 6 && sscanf(h, "%02x%02x%02x", &r, &g, &b) == 3) {
            rgb[0] = r;
            rgb[1] = g;
            rgb[2] = b;
            return 0;
        }
        if (n == 3 && sscanf(h, "%1x%1x%1x", &r, &g, &b) == 3) {
            rgb[0] = r * 17;
            rgb[1] = g * 17;
            rgb[2] = b * 17;
            return 0;
        }
    }
    if (sscanf(s, "%d,%d,%d", &rgb[0], &rgb[1], &rgb[2]) != 3)
        goto bad;
    for (int i = 0; i < 3; i++)
        if (rgb[i] < 0 || rgb[i] > 255)
            goto bad;
    return 0;
bad:
    fprintf(stderr, "bad color '%s' (use R,G,B, #RRGGBB, or a name from `gmk67ctl colors`)\n", s);
    return -1;
}

/* The 9 x 64-byte pages of a 576-byte area: header, then the pages. */
static int send_pages(uint8_t cmd, const uint8_t area[AREA])
{
    uint8_t hdr[] = { 0x04, cmd, 0, 0, 0, 0, 0, 0, 9 };
    if (send(hdr, 9))
        return 1;
    for (int i = 0; i < 9; i++)
        if (send(&area[i * RS], RS))
            return 1;
    return 0;
}

/* Trailer + begin/end transaction + send_pages: the shared write path of the
 * per-key area (0x23) and both layer tables (0x11 top, 0x27 fn). */
static int write_area(uint8_t cmd, uint8_t area[AREA])
{
    area[AREA - 2] = 0xaa;
    area[AREA - 1] = 0x55;
    if (txn_begin())
        return 1;
    if (send_pages(cmd, area))
        return 1;
    return txn_end();
}

static int write_perkey_area(uint8_t area[AREA])
{
    return write_area(0x23, area);
}

/* perkey: -k key[,key...]=R,G,B|#RRGGBB|name (repeatable),
 * --all R,G,B|#RRGGBB|name, --brightness <0-16> */
static int cmd_perkey(int colors[NPERKEY][3], int have[NPERKEY], int brightness,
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

static void fill_table(uint8_t table[AREA], int idx, uint8_t type,
                       uint8_t a, uint8_t b)
{
    table[idx * 4] = type;
    table[idx * 4 + 1] = a;
    table[idx * 4 + 2] = b;
    table[idx * 4 + 3] = 0;
}

/* remap: -l top|fn, -k key=target (repeatable)
 * target: key name | media name | macro:N | none
 * NOTE: writing a layer table replaces the whole table; unlisted keys
 * go back to default. */
static int write_layer(int cmd_byte, uint8_t table[AREA])
{
    return write_area((uint8_t)cmd_byte, table);
}

static int cmd_remap(int fn_layer, const char *pairs[], int np)
{
    uint8_t table[AREA] = { 0 };
    int nmedia = 0, nmacro = 0;
    for (int p = 0; p < np; p++) {
        const char *eq = strrchr(pairs[p], '=');
        if (!eq)
            continue;
        char key[32];
        snprintf(key, sizeof key, "%.*s", (int)(eq - pairs[p]), pairs[p]);
        int idx = key_index(key);
        if (idx < 0) {
            unknown_key(key);
            return 1;
        }
        const char *target = eq + 1;
        if (!strcasecmp(target, "none")) {
            /* leave zeroed = default */
            continue;
        }
        if (!strncasecmp(target, "macro:", 6)) {
            int slot = atoi(target + 6);
            if (slot < 0 || slot > 199) {
                fprintf(stderr, "macro slot out of range (0-199)\n");
                return 1;
            }
            fill_table(table, idx, 6, 0, (uint8_t)slot);
            nmacro++;
            continue;
        }
        const struct usage_def *u =
            usage_by_name(target);
        if (u) {
            if (u->media) {
                fill_table(table, idx, 3, (uint8_t)(u->usage & 0xff),
                           (uint8_t)(u->usage >> 8));
                nmedia++;
            } else
                fill_table(table, idx, 2, 0, (uint8_t)u->usage);
        } else {
            fprintf(stderr, "unknown target '%s' (key, media, macro:N)\n",
                    target);
            return 1;
        }
    }
    if (write_layer(fn_layer ? 0x27 : 0x11, table))
        return 1;
    if (nmedia)
        fprintf(stderr, "note: media entries are ignored by stock firmware "
                "HFD801 V1.00 (only key->key remap is effective)\n");
    if (nmacro)
        fprintf(stderr, "note: macro bindings are ignored by stock firmware "
                "HFD801 V1.00 (only key->key remap is effective)\n");
    return 0;
}

/* ---- macros ----
 * 576-byte area: bytes 0..399 = 200 u16 LE offsets (slot -> body),
 * bodies start at 400, end before the aa 55 trailer (174 bytes total).
 * Body: [n_items, 0 x 9] then items: event [usage, 0xb0 down / 0x30 up],
 * delay [lo, hi, 0, 0x50, 0, 0] ms; events and delays must alternate. */

#define MACRO_BASE 400
#define MACRO_END 574
#define MIN_DELAY 10

static int text_to_events(const char *text, uint8_t ev[1024][2], int *n)
{
    *n = 0;
    int i = 0;
    const char *T = text;
    while (T[i]) {
        unsigned char ch = T[i];
        int usage = 0, shift = 0;
        if (ch == '{') {
            const char *c = strchr(T + i + 1, '}');
            if (c) {
                char name[32];
                int len = (int)(c - T - i - 1);
                if (len >= 0 && len < (int)sizeof name) {
                    for (int k = 0; k < len; k++)
                        name[k] = toupper((unsigned char)T[i + 1 + k]);
                    name[len] = 0;
                    static const struct { const char *n; int u; } SP[] = {
                        { "ENTER", 0x28 }, { "TAB", 0x2b }, { "ESC", 0x29 },
                        { "BACKSPACE", 0x2a }, { "SPACE", 0x2c },
                        { "DEL", 0x4c }, { "UP", 0x52 }, { "DOWN", 0x51 },
                        { "LEFT", 0x50 }, { "RIGHT", 0x4f },
                        { "CTRL", 0xe0 }, { "SHIFT", 0xe1 }, { "ALT", 0xe2 },
                        { "WIN", 0xe3 },
                    };
                    for (int k = 0; k < 14; k++)
                        if (!strcmp(name, SP[k].n)) {
                            usage = SP[k].u;
                            i = (int)(c - T);
                            goto tap;
                        }
                }
            }
            fprintf(stderr, "bad macro token at '%s'\n", T + i);
            return -1;
        }
        if (ch >= 'a' && ch <= 'z') {
            usage = 0x04 + (ch - 'a');
            shift = 0;
        } else if (ch >= 'A' && ch <= 'Z') {
            usage = 0x04 + (ch - 'A');
            shift = 1;
        } else if (ch >= '1' && ch <= '9')
            usage = 0x1e + (ch - '1');
        else if (ch == '0')
            usage = 0x27;
        else {
            static const struct { char c; int u; int sh; } P[] = {
                { ' ', 0x2c, 0 }, { '-', 0x2d, 0 }, { '=', 0x2e, 0 },
                { '[', 0x2f, 0 }, { ']', 0x30, 0 }, { '\\', 0x31, 0 },
                { ';', 0x33, 0 }, { '\'', 0x34, 0 }, { '`', 0x35, 0 },
                { ',', 0x36, 0 }, { '.', 0x37, 0 }, { '/', 0x38, 0 },
                { '!', 0x1e, 1 }, { '@', 0x1f, 1 }, { '#', 0x20, 1 },
                { '$', 0x21, 1 }, { '%', 0x22, 1 }, { '^', 0x23, 1 },
                { '&', 0x24, 1 }, { '*', 0x26, 1 }, { '(', 0x27, 1 },
                { ')', 0x27, 1 }, { '_', 0x2d, 1 }, { '+', 0x2e, 1 },
                { '{', 0x2f, 1 }, { '}', 0x30, 1 }, { '|', 0x31, 1 },
                { ':', 0x33, 1 }, { '"', 0x34, 1 }, { '~', 0x35, 1 },
                { '<', 0x36, 1 }, { '>', 0x37, 1 }, { '?', 0x38, 1 },
            };
            int found = 0;
            for (int k = 0; k < 33; k++)
                if (P[k].c == ch) {
                    usage = P[k].u;
                    shift = P[k].sh;
                    found = 1;
                    break;
                }
            if (!found) {
                fprintf(stderr, "cannot encode char '%c' in macro\n", ch);
                return -1;
            }
        }
tap:
        if (*n + 4 > 1024) {
            fprintf(stderr, "macro too long\n");
            return -1;
        }
        if (shift) {
            ev[(*n)++][0] = 0xe1; ev[(*n) - 1][1] = 0xb0;
        }
        ev[(*n)++][0] = usage; ev[(*n) - 1][1] = 0xb0;
        ev[(*n)++][0] = usage; ev[(*n) - 1][1] = 0x30;
        if (shift) {
            ev[(*n)++][0] = 0xe1; ev[(*n) - 1][1] = 0x30;
        }
        i++;
    }
    return 0;
}

static int build_macro_area(uint8_t area[AREA], const char *texts[64],
                            int delays[64], int nslots)
{
    memset(area, 0, AREA);
    int pos = MACRO_BASE;
    for (int s = 0; s < nslots; s++) {
        uint8_t ev[1024][2];
        int n = 0;
        if (text_to_events(texts[s], ev, &n))
            return -1;
        int items = 0, len = 10;
        for (int k = 0; k < n; k++) {
            if (k) {
                len += 6;
                items++;
            }
            len += 2;
            items++;
        }
        if (items > 255) {
            fprintf(stderr, "macro %d: too many items\n", s);
            return -1;
        }
        if (pos + len > MACRO_END) {
            fprintf(stderr, "macro space full (174 bytes)\n");
            return -1;
        }
        area[s * 2] = pos & 0xff;
        area[s * 2 + 1] = (pos >> 8) & 0xff;
        area[pos] = (uint8_t)items;
        pos++;
        for (int k = 0; k < n; k++) {
            if (k) {
                int d = delays[s] > MIN_DELAY ? delays[s] : MIN_DELAY;
                area[pos++] = d & 0xff;
                area[pos++] = (d >> 8) & 0xff;
                area[pos++] = 0;
                area[pos++] = 0x50;
                area[pos++] = 0;
                area[pos++] = 0;
            }
            area[pos++] = ev[k][0];
            area[pos++] = ev[k][1];
        }
    }
    area[AREA - 2] = 0xaa;
    area[AREA - 1] = 0x55;
    return 0;
}

static int cmd_macro(const char *texts[64], int delays[64], int nslots)
{
    uint8_t area[AREA];
    if (build_macro_area(area, texts, delays, nslots))
        return 1;
    if (send((const uint8_t[]){ 0x04, 0x19 }, 2))
        return 1;
    if (send_pages(0x15, area))
        return 1;
    return send((const uint8_t[]){ 0x04, 0x02 }, 2);
}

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

static int cmd_reset(void)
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
static int cmd_restore(int perkey)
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

/* The one read the keyboard offers: 04 f5 + 9 pages = the 576-byte
 * per-key color area (144 slots x [index, r, g, b]; slot 143 is the
 * aa 55 trailer, not a key). No effect/layer/macro reads exist. */
static int read_perkey_area(uint8_t area[AREA])
{
    if (txn_begin())
        return 1;
    /* A read request is not acknowledged with an echo: the reply to the
     * header already carries data page 0 (the write commands all echo,
     * but 04 f5 is a read request — probe on HFD801). So write the
     * header directly and consume the 9 pages ourselves; send() would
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

static int cmd_info(void)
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

static int cmd_status(const char *dev)
{
    if (dev) {
        /* a forced device must be openable, like every other command */
        int f = open_dev(dev);
        if (f < 0) {
            fprintf(stderr, "cannot open %s: %s\n", dev, strerror(errno));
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

/* ---------------- main ---------------- */

static void usage(void)
{
    puts(
        "gmk67ctl - Zuoya GMK67 (05ac:024f) CLI control\n"
        "\n"
        "usage: gmk67ctl [options] command\n"
        "\n"
        "options:\n"
        "  -d, --device /dev/hidrawN   open this device instead of auto-detect\n"
        "  -q, --quiet       suppress informational output (anywhere; errors shown)\n"
        "  -h, --help        show this help; after a command, that\n"
        "                    command's help\n"
        "\n"
        "commands:\n"
        "  list                          list detected devices\n"
        "  keys                          list key names and light indices\n"
        "  effects                       list lighting effect names/ids\n"
        "  colors                        list preset color names\n"
        "  info                          request a state read (best effort)\n"
        "\n"
        "  light [-e|--effect <effect>] [-c|--color R,G,B|#RRGGBB|name] [-r|--random]\n"
        "        [-b|--brightness <0-16>] [-s|--speed <0-16>] [-d|--direction <0-3>] [-h]\n"
        "          set lighting; -c takes a name (see `colors`), #RRGGBB, or R,G,B;\n"
        "          -b 0 turns the light off, -s 0 freezes the animation;\n"
        "          any option omitted keeps the last value set by gmk67ctl\n"
        "          (factory defaults when none)\n"
        "\n"
        "  light per-key [-k|--key <key>[,<key>...]=R,G,B|#RRGGBB|name] ... [--all R,G,B|#RRGGBB|name]\n"
        "              [-b|--brightness <0-16>] [--base <color>] [-h]\n"
        "          set per-key colors and switch to per-key mode; --base sets\n"
        "          the color the non-custom keys are filled with\n"
        "\n"
        "  remap [-l|--layer <top|fn>] [-k|--key <key>=<target>] ... [-h]\n"
        "          target: key name, media name, macro:<slot>, or none\n"
        "          NOTE: replaces the whole layer table; unlisted keys\n"
        "          return to their default function\n"
        "\n"
        "  macro [-k|--key <key>] [-t|--text '<text>'] [-d|--delay <ms>] ... [-h]\n"
        "        (repeat -k/-t pairs)\n"
        "          text macros: letters/digits/symbols + {ENTER} {TAB} etc.\n"
        "          slots are assigned 0..n-1 in order; replaces all macros\n"
        "\n"
        "  reset [--per-key]             restore default keymap, macros and\n"
        "                                lighting to factory defaults;\n"
        "                                --per-key only clears the per-key\n"
        "                                colors (keyboard and saved\n"
        "                                state)\n"
        "  full-reset                    same as `reset`, plus remove all\n"
        "                                saved state in ~/.config/gmk67ctl/\n"
        "  restore [--no-per-key]        re-apply the last lighting state\n"
        "                                saved in ~/.config/gmk67ctl/, including\n"
        "                                per-key colors; --no-per-key skips the\n"
        "                                per-key colors\n"
        "\n"
        "notes:\n"
        "  The keyboard cannot report its lighting state, so gmk67ctl\n"
        "  remembers the last values set with `light` in\n"
        "  ~/.config/gmk67ctl/effect; options omitted from a `light` call\n"
        "  reuse them.\n");
}

static int is_command(const char *c)
{
    return !strcmp(c, "list") || !strcmp(c, "keys") || !strcmp(c, "effects") ||
           !strcmp(c, "colors") || !strcmp(c, "info") ||
           !strcmp(c, "light") || !strcmp(c, "remap") ||
           !strcmp(c, "macro") || !strcmp(c, "reset") ||
           !strcmp(c, "full-reset") || !strcmp(c, "restore");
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
            } else if (is_opt(argv[i], "-c", "--color")) {
                if (parse_color(opt_value(&i, argc, argv, "-c"), ls.rgb))
                    return 1;
                have_color = 1;
                /* an explicit color wins over -r (and over the saved
                 * random flag): -c means a solid color */
                ls.random = 0;
                set_r = 1;
            } else if (is_opt(argv[i], "-r", "--random")) {
                ls.random = 1;
                set_r = 1;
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
         * (the keyboard cannot report its own state). */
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
                save_perkey(pcolors, phave, ls.brightness, pbase);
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
        save_perkey(colors, have, brightness, base);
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
                if (np < 256)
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
                if (nslots < 64) {
                    texts[nslots] = argv[i + 2];
                    delays[nslots] = 0;
                    nslots++;
                }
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
