#include "gmk67ctl.h"
#include <stdio.h>
#include <string.h>

static void light_help(void)
{
    puts(
        "gmk67ctl light [-e|--effect <effect>] [-c|--color R,G,B|#RRGGBB|name] "
        "[-r|--random]"
        "\n"
        "                  [-b|--brightness <0-16>] [-s|--speed <0-16>] "
        "[-d|--direction <0-3>] [--save]"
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
        "  --save                save the options given on this run to the\n"
        "                        config file as new defaults\n"
        "  -h, --help                show this help\n"
        "\n"
        "  Any option omitted keeps the last value set by gmk67ctl\n"
        "  (factory defaults when nothing was set yet).\n"
        "  -b alone (no -e/-c/-r/-s/-d) updates the per-key brightness\n"
        "  when a per-key state is saved, without leaving per-key mode.\n"
        "  --save writes only the options given on this run to the\n"
        "  config file (~/.config/gmk67ctl/config); other keys are\n"
        "  left untouched.\n"
        "\n"
        "  per-key:      set per-key colors and switch to per-key mode\n"
        "                (see `gmk67ctl light per-key -h`)\n");
}

void perkey_help(void)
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

void cmd_help(const char *cmd)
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
    } else if (!strcmp(cmd, "export")) {
        puts("gmk67ctl export <file>\n\n  Export the saved state (config, effect and per-key colors)\n"
             "to a file. Remap and macros live only in the keyboard and\n"
             "are not included.\n\n  -h, --help          show this help");
    } else if (!strcmp(cmd, "import")) {
        puts("gmk67ctl import <file>\n\n  Import the saved state (config, effect and per-key colors)\n"
             "from a file. Remap and macros live only in the keyboard and\n"
             "are not included. Re-apply to the keyboard with `gmk67ctl restore`.\n\n  -h, --help          show this help");
    }
}
void usage(void)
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
        "        [-b|--brightness <0-16>] [-s|--speed <0-16>] [-d|--direction <0-3>] [--save] [-h]\n"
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
        "  export <file>                 export saved state (config, effect and\n"
        "                                per-key colors) to a file\n"
        "  import <file>                 import saved state from a file\n"
        "\n"
        "notes:\n"
        "  The keyboard cannot report its lighting state, so gmk67ctl\n"
        "  remembers the last values set with `light` in\n"
        "  ~/.config/gmk67ctl/effect; options omitted from a `light` call\n"
        "  reuse them.\n");
}

int is_command(const char *c)
{
    return !strcmp(c, "list") || !strcmp(c, "keys") || !strcmp(c, "effects") ||
           !strcmp(c, "colors") || !strcmp(c, "info") ||
           !strcmp(c, "light") || !strcmp(c, "remap") ||
           !strcmp(c, "macro") || !strcmp(c, "reset") ||
           !strcmp(c, "full-reset") || !strcmp(c, "restore") ||
           !strcmp(c, "export") || !strcmp(c, "import");
}
