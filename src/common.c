#include "gmk67ctl.h"
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

int fd = -1;
int g_quiet = 0;
void say(const char *fmt, ...)
{
    if (g_quiet)
        return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stdout, fmt, ap);
    va_end(ap);
}

/* Like say(), but for errors: written to stderr and also suppressed by -q
 * (the -q policy: silence everything). Returns 1 so callers can write
 * `return err("...");`. */
int err(const char *fmt, ...)
{
    if (!g_quiet) {
        va_list ap;
        va_start(ap, fmt);
        vfprintf(stderr, fmt, ap);
        va_end(ap);
    }
    return 1;
}

/* The value of the option at *i; NULL when it is missing, e.g. `light -c`
 * with no value (the error is printed via err()). */
const char *opt_value(int *i, int argc, char **argv, const char *opt)
{
    if (*i + 1 >= argc) {
        err("%s needs a value\n", opt);
        return NULL;
    }
    return argv[++*i];
}

/* True when arg is either form of an option. */
int is_opt(const char *arg, const char *short_form, const char *long_form)
{
    return !strcmp(arg, short_form) || !strcmp(arg, long_form);
}

/* Parse s as a base-10 integer. Returns 0 on success, -1 when s is not a
 * complete integer (e.g. "", "12abc", "1.5" or out of int range), so a
 * trailing "abc" or an out-of-range number is never silently truncated. */
int parse_int(const char *s, int *out)
{
    char *end;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (end == s || *end != 0 || errno == ERANGE || v < INT_MIN || v > INT_MAX)
        return -1;
    *out = (int)v;
    return 0;
}

/* Clamp v to [lo, hi]. */
int clampi(int v, int lo, int hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

/* Parse the option at *i as a base-10 integer into *out. Returns 1 when
 * the option is missing its value or the value is not a whole integer
 * (the error is printed via err()). */
int opt_int(int *i, int argc, char **argv, const char *opt, int *out)
{
    const char *v = opt_value(i, argc, argv, opt);
    if (!v)
        return 1;
    if (parse_int(v, out)) {
        err("%s needs an integer, got '%s'\n", opt, v);
        return 1;
    }
    return 0;
}

/* The standard "unknown option for this command" error; returns 1 so
 * callers can write `return bad_opt(cmd, argv[i]);`. cmd is the command
 * name as it appears in usage ("light", "per-key", ...), so the message
 * is unchanged. */
int bad_opt(const char *cmd, const char *arg)
{
    return err("bad %s option %s\n", cmd, arg);
}

/* The standard unknown-key error. */
int unknown_key(const char *key)
{
    return err("unknown key '%s' (see: gmk67ctl keys)\n", key);
}
