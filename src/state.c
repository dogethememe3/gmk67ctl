#include "gmk67ctl.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/stat.h>

void state_path(char *buf, size_t n, const char *name)
{
    const char *xdg = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    if (xdg && *xdg)
        snprintf(buf, n, "%s/gmk67ctl/%s", xdg, name);
    else
        snprintf(buf, n, "%s/.config/gmk67ctl/%s",
                 home && *home ? home : "/root", name);
}

static int fail_write(const char *path, const char *tmp)
{
    unlink(tmp);
    err("cannot write %s: %s\n", path, strerror(errno));
    return -1;
}

int state_write(const char *name, const char *val)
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
            err("cannot create %s: %s\n", dir, strerror(errno));
            return -1;
        }
    }
    /* Write to a temp file in the same directory, then rename it into
     * place: an interrupted write leaves only the temp file behind, so
     * the previous state file is never corrupted. mkstemp creates the
     * file exclusively, so a predictable name cannot be pre-seeded as
     * a symlink to make the write land somewhere else. */
    char tmp[320];
    snprintf(tmp, sizeof tmp, "%s.tmpXXXXXX", path);
    int f = mkstemp(tmp);
    if (f < 0) {
        err("cannot write %s: %s\n", path, strerror(errno));
        return -1;
    }
    fchmod(f, 0644); /* mkstemp creates 0600; state files are 0644 */
    int n = (int)strlen(val);
    int w = (int)write(f, val, n);
    int c = close(f);
    if (w != n || c != 0)
        return fail_write(path, tmp);
    if (rename(tmp, path) != 0)
        return fail_write(path, tmp);
    return 0;
}

int state_read(const char *name, char *buf, size_t n)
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

void state_unlink(const char *name)
{
    char path[300];
    state_path(path, sizeof path, name);
    unlink(path); /* -1 when absent, which is fine */
}

/* Remove the config directory, best effort (only succeeds when empty). */
void state_rmdir(void)
{
    char path[300];
    state_path(path, sizeof path, ".");
    size_t len = strlen(path);
    if (len >= 2 && path[len - 1] == '.' && path[len - 2] == '/')
        path[len - 2] = 0;
    rmdir(path);
}
int save_light_state(const struct light_state *s)
{
    char val[64];
    snprintf(val, sizeof val, "%d %d %d %d %d %d %d %d\n",
             s->effect, s->rgb[0], s->rgb[1], s->rgb[2], s->random,
             s->brightness, s->speed, s->direction);
    return state_write("effect", val);
}

void clear_effect(void)
{
    state_unlink("effect");
}

/* Returns 0 on success; nothing is written to *s on failure. Missing fields
 * fall back to the light defaults. Accepts the old single-int format as
 * well. */
int load_light_state(struct light_state *s)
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
        s->rgb[i] = clampi(v[1 + i], 0, 255);
    s->random = clampi(v[4], 0, 1);
    s->brightness = clampi(v[5], 0, 16);
    s->speed = clampi(v[6], 0, 16);
    s->direction = clampi(v[7], 0, 3);
    return 0;
}

int save_perkey(const int colors[NPERKEY][3], const int have[NPERKEY],
                       int brightness, const int base_rgb[3])
{
    /* Sized for the worst case a state file can produce: header + 143 lines
     * of "142 2147483647 2147483647 2147483647" (~5.4k).  The previous
     * 2048-byte buffer overflowed once pos reached sizeof val, because
     * sizeof val - pos then wrapped to a huge size_t; each append below
     * checks the return value so a truncation can never wrap again. */
    char val[STATE_MAX];
    int pos = snprintf(val, sizeof val, "brightness %d\n", brightness);
    if (pos < 0 || (size_t)pos >= sizeof val)
        return -1;
    pos += snprintf(val + pos, sizeof val - pos, "base %d %d %d\n",
                    base_rgb[0], base_rgb[1], base_rgb[2]);
    if (pos < 0 || (size_t)pos >= sizeof val)
        return -1;
    for (int i = 0; i < NPERKEY; i++)
        if (have[i]) {
            int w = snprintf(val + pos, sizeof val - pos, "%d %d %d %d\n",
                             i, colors[i][0], colors[i][1], colors[i][2]);
            if (w < 0 || (size_t)w >= sizeof val - (size_t)pos)
                return -1; /* truncated: buffer too small */
            pos += w;
        }
    return state_write("perkey", val);
}

/* Returns the number of custom keys, or -1 when nothing was set.
 * When the state has a base line, *has_base is set to 1 and base_rgb
 * holds the color the non-custom keys were filled with. */
int load_perkey(int colors[NPERKEY][3], int have[NPERKEY], int *brightness,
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
            int b;
            if (parse_int(line + 11, &b) == 0)
                *brightness = clampi(b, 0, 16);
            /* malformed brightness line: keep the previous value */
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
