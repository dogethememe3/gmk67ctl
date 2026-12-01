#include "gmk67ctl.h"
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

/* The value of the option at *i; a clean error (not a crash) when it is
 * missing, e.g. `light -c` with no value. */
const char *opt_value(int *i, int argc, char **argv, const char *opt)
{
    if (*i + 1 >= argc) {
        fprintf(stderr, "%s needs a value\n", opt);
        exit(1);
    }
    return argv[++*i];
}

/* True when arg is either form of an option. */
int is_opt(const char *arg, const char *short_form, const char *long_form)
{
    return !strcmp(arg, short_form) || !strcmp(arg, long_form);
}

/* The numeric value of the option at *i (same errors as opt_value). */
int opt_int(int *i, int argc, char **argv, const char *opt)
{
    return atoi(opt_value(i, argc, argv, opt));
}

/* The standard "unknown option for this command" error; returns 1 so callers
 * can write `return bad_opt(cmd, argv[i]);`. cmd is the command name as it
 * appears in usage ("light", "per-key", ...), so the message is unchanged. */
int bad_opt(const char *cmd, const char *arg)
{
    fprintf(stderr, "bad %s option %s\n", cmd, arg);
    return 1;
}

/* The standard unknown-key error. */
void unknown_key(const char *key)
{
    fprintf(stderr, "unknown key '%s' (see: gmk67ctl keys)\n", key);
}
