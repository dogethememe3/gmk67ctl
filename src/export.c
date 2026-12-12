/* Export/import of the locally saved state (config, effect, per-key).
 * The keyboard cannot report its state, so the only portable backup is the
 * state files in ~/.config/gmk67ctl/. Remap and macros live only in the
 * keyboard's flash (and the stock firmware ignores macros), so they are not
 * included. */
#include "gmk67ctl.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

#define EXPORT_MAX 32768

static const char *sections[3] = { "config", "effect", "perkey" };

/* Read the whole file into buf (nul-terminated). Returns 0 on success, -1
 * when the file cannot be read or is larger than n - 1 bytes. */
static int read_file(const char *path, char *buf, size_t n)
{
    FILE *f = fopen(path, "r");
    if (!f)
        return -1;
    size_t len = fread(buf, 1, n - 1, f);
    fclose(f);
    buf[len] = 0;
    if (len >= n - 1)
        return -1; /* truncated: file too large */
    return 0;
}

int export_state(const char *path)
{
    FILE *f = fopen(path, "w");
    if (!f) {
        err("cannot write %s: %s\n", path, strerror(errno));
        return 1;
    }
    if (fprintf(f, "# gmk67ctl export\n") < 0)
        goto fail;
    for (int i = 0; i < 3; i++) {
        char buf[STATE_MAX] = { 0 };
        if (fprintf(f, "[%s]\n", sections[i]) < 0)
            goto fail;
        if (state_read(sections[i], buf, sizeof buf) >= 0 &&
            fputs(buf, f) == (int)-1)
            goto fail;
    }
    /* fclose closes the only reference to f: the failure path below
     * must not close it again (double fclose is undefined behavior) */
    if (fclose(f) != 0) {
        err("cannot write %s: %s\n", path, strerror(errno));
        return 1;
    }
    say("export: %s (config, effect, per-key; remap and macros are "
        "keyboard-only)\n", path);
    return 0;
fail:
    err("cannot write %s: %s\n", path, strerror(errno));
    fclose(f);
    return 1;
}

int import_state(const char *path)
{
    char file[EXPORT_MAX];
    if (read_file(path, file, sizeof file) < 0) {
        err("cannot read %s: %s\n", path, strerror(errno));
        return 1;
    }

    int found = 0;
    for (int i = 0; i < 3; i++) {
        char header[16];
        snprintf(header, sizeof header, "[%s]\n", sections[i]);
        const char *hdr = strstr(file, header);
        if (!hdr)
            continue; /* section missing: leave the target file alone */
        found = 1;
        /* Content runs from the end of this header to the next known
         * section header (or EOF). */
        const char *start = hdr + strlen(header);
        const char *end = file + strlen(file);
        for (int j = 0; j < 3; j++) {
            char h2[16];
            snprintf(h2, sizeof h2, "[%s]\n", sections[j]);
            const char *h = strstr(start, h2);
            if (h && h < end)
                end = h;
        }
        size_t len = (size_t)(end - start);
        char buf[STATE_MAX] = { 0 };
        if (len > 0) {
            if (len >= STATE_MAX) {
                err("import: %s section too large\n", sections[i]);
                return 1;
            }
            memcpy(buf, start, len);
            buf[len] = 0;
            if (state_write(sections[i], buf))
                return 1;
        } else {
            state_unlink(sections[i]);
        }
    }
    if (!found) {
        err("import: %s is not a gmk67ctl export file\n", path);
        return 1;
    }
    say("import: restored config, effect and per-key state from %s\n", path);
    say("re-apply to the keyboard with: gmk67ctl restore\n");
    return 0;
}

/* export/import take a single file argument (local state files only; no
 * keyboard needed). */
int cmd_export(const char *dev, int argc, char **argv)
{
    (void)dev;
    for (int i = 1; i < argc; i++)
        if (argv[i][0] == '-' && bad_opt("export", argv[i]))
            return 1;
    if (argc < 2) {
        err("export needs a file\n");
        return 1;
    }
    if (argc > 2) {
        err("export takes a single file argument\n");
        return 1;
    }
    return export_state(argv[1]);
}

int cmd_import(const char *dev, int argc, char **argv)
{
    (void)dev;
    for (int i = 1; i < argc; i++)
        if (argv[i][0] == '-' && bad_opt("import", argv[i]))
            return 1;
    if (argc < 2) {
        err("import needs a file\n");
        return 1;
    }
    if (argc > 2) {
        err("import takes a single file argument\n");
        return 1;
    }
    return import_state(argv[1]);
}
