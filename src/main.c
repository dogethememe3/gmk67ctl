#include "gmk67ctl.h"
#include <stdio.h>
#include <string.h>

/* gmk67ctl - CLI control for the Zuoya GMK67 keyboard (USB 05ac:024f) on Linux.
 *
 * Protocol reverse-engineered from the vendor driver traffic by
 * bitten-security/zuoya-gmk67 and yasasgit/gmk67-openrgb, and verified on
 * hardware. Transport: 64-byte HID feature reports (no report id) on
 * interface 0; every command is SET_REPORT followed by GET_REPORT (the
 * reply echoes the command). Wired USB only. */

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
                err("-d needs a device path (e.g. /dev/hidraw1)\n");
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
    config_load();
    if (!dev && config()->have_device)
        dev = config()->device;
    if (i >= argc)
        return cmd_status(dev); /* no command: show status */
    const char *cmd = argv[i++];

    const struct command_def *c = command_by_name(cmd);
    if (!c) {
        err("unknown command '%s' (try gmk67ctl --help)\n", cmd);
        return 1;
    }

    // -h/--help on a command shows that command's help; scanned before
    // dispatch so help never needs the device.
    for (int j = i; j < argc; j++)
        if (is_opt(argv[j], "-h", "--help")) {
            if (!strcmp(cmd, "light") && i < argc &&
                !strcmp(argv[i], "per-key"))
                perkey_help();
            else
                cmd_help(cmd);
            return 0;
        }

    // argv[0] of the handler is the command name itself, so the slice
    // starts at the command word.
    return c->run(dev, argc - i + 1, argv + i - 1);
}
