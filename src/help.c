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
        "  left untouched (a -c run also records random = 0).\n"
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

static void list_help(void)
{
    puts("gmk67ctl list\n\n  List the GMK67 devices detected on the system.");
}

static void keys_help(void)
{
    puts("gmk67ctl keys\n\n  List all key names and their per-key light indices.");
}

static void effects_help(void)
{
    puts("gmk67ctl effects\n\n  List the lighting effect names and ids.");
}

static void colors_help(void)
{
    puts("gmk67ctl colors\n\n  List the preset color names usable with -c / -k / --all.");
}

static void info_help(void)
{
    puts("gmk67ctl info\n\n  Request a state read from the device (best effort).");
}

static void remap_help(void)
{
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
}

static void macro_help(void)
{
    puts(
        "gmk67ctl macro [-k|--key <key>] [-t|--text '<text>'] "
        "[-d|--delay <ms>] ...\n"
        "               (repeat -k/-t pairs)\n"
        "\n"
        "  -k, --key <key>       key the macro is bound to\n"
        "  -t, --text '<text>'   the macro text; letters/digits/symbols "
        "plus\n"
        "                        {ENTER} {TAB} {ESC} etc.; \\{ types a\n"
        "                        literal brace\n"
        "  -d, --delay <ms>      delay in ms after the preceding macro\n"
        "  -h, --help            show this help\n"
        "\n"
        "  Slots are assigned 0..n-1 in order; replaces all macros.\n"
        "  Bind a key afterwards with: gmk67ctl remap -l top "
        "-k <key>=macro:<slot>\n"
        "  Modifier tokens ({CTRL} {SHIFT} {ALT} {WIN}) are tapped\n"
        "  alone: held combinations such as Ctrl+C cannot be\n"
        "  written.\n");
}

static void reset_help(void)
{
    puts("gmk67ctl reset [--per-key]\n\n  Restore the default keymap, clear all macros, and reset the\n  lighting to factory defaults (static white). Saved state in\n  ~/.config/gmk67ctl/ is kept; use `restore` to re-apply it.\n\n  --per-key           only clear the per-key colors: the per-key area on the keyboard (and exit per-key mode) plus the saved per-key state; the main lighting is re-applied from the last `light` state (factory defaults if none), and keymaps, macros and the effect state are untouched\n  -h, --help          show this help");
}

static void fullreset_help(void)
{
    puts("gmk67ctl full-reset\n\n  Same as `reset`, but also removes all saved state in\n  ~/.config/gmk67ctl/ (effect and per-key state files and their\n  directory), so the status output goes back to \"none set\".\n\n  Works without a keyboard: the keyboard is only reset when one\n  is found; the saved state is removed either way.\n\n  -h, --help          show this help");
}

static void restore_help(void)
{
    puts("gmk67ctl restore [--no-per-key]\n\n  Re-apply the last lighting state saved in\n  ~/.config/gmk67ctl/ to the keyboard, including per-key\n  colors (applied last, so the keyboard ends up in per-key mode\n  when per-key state is saved).\n\n  --no-per-key        restore the lighting only, skip per-key colors\n  -h, --help          show this help");
}

static void export_help(void)
{
    puts("gmk67ctl export <file>\n\n  Export the saved state (config, effect and per-key colors)\n"
         "to a file. Remap and macros live only in the keyboard and\n"
         "are not included.\n\n  -h, --help          show this help");
}

static void import_help(void)
{
    puts("gmk67ctl import <file>\n\n  Import the saved state (config, effect and per-key colors)\n"
         "from a file. Remap and macros live only in the keyboard and\n"
         "are not included. Re-apply to the keyboard with `gmk67ctl restore`.\n\n  -h, --help          show this help");
}

void cmd_help(const char *cmd)
{
    const struct command_def *c = command_by_name(cmd);
    if (c)
        c->help();
}

void usage(void)
{
    printf(
        "gmk67ctl - Zuoya GMK67 (05ac:024f) CLI control\n"
        "\n"
        "usage: gmk67ctl [options] command\n"
        "\n"
        "options:\n"
        "  -d, --device /dev/hidrawN   open this device instead of auto-detect\n"
        "  -q, --quiet       suppress all output (anywhere)\n"
        "  -h, --help        show this help; after a command, that\n"
        "                    command's help\n"
        "\n"
        "commands:\n");
    for (int i = 0; i < ncommands; i++)
        printf("%s", commands[i].summary);
    puts(
        "notes:\n"
        "  The keyboard cannot report its lighting state, so gmk67ctl\n"
        "  remembers the last values set with `light` in\n"
        "  ~/.config/gmk67ctl/effect; options omitted from a `light` call\n"
        "  reuse them.\n");
}

/* The command table: the single source of truth for the command list. The
 * order here is the order of the commands in usage(). The summary of each
 * entry is the full block it occupies in the "commands:" section of usage
 * (first line "  <name> ...", continuation lines, and the blank line after
 * the block where there is one). */
const struct command_def commands[] = {
    { "list",
      "  list                          list detected devices\n",
      list_help, cmd_list },
    { "keys",
      "  keys                          list key names and light indices\n",
      keys_help, cmd_keys },
    { "effects",
      "  effects                       list lighting effect names/ids\n",
      effects_help, cmd_effects },
    { "colors",
      "  colors                        list preset color names\n",
      colors_help, cmd_colors },
    { "info",
      "  info                          request a state read (best effort)\n\n",
      info_help, cmd_info },
    { "light",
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
      "\n",
      light_help, cmd_light },
    { "remap",
      "  remap [-l|--layer <top|fn>] [-k|--key <key>=<target>] ... [-h]\n"
      "          target: key name, media name, macro:<slot>, or none\n"
      "          NOTE: replaces the whole layer table; unlisted keys\n"
      "          return to their default function\n"
      "\n",
      remap_help, cmd_remap },
    { "macro",
      "  macro [-k|--key <key>] [-t|--text '<text>'] [-d|--delay <ms>] ... [-h]\n"
      "        (repeat -k/-t pairs)\n"
      "          text macros: letters/digits/symbols + {ENTER} {TAB} etc.\n"
      "          slots are assigned 0..n-1 in order; replaces all macros\n"
      "\n",
      macro_help, cmd_macro },
    { "reset",
      "  reset [--per-key]             restore default keymap, macros and\n"
      "                                lighting to factory defaults;\n"
      "                                --per-key only clears the per-key\n"
      "                                colors (keyboard and saved\n"
      "                                state)\n",
      reset_help, cmd_reset },
    { "full-reset",
      "  full-reset                    same as `reset`, plus remove all\n"
      "                                saved state in ~/.config/gmk67ctl/\n",
      fullreset_help, cmd_full_reset },
    { "restore",
      "  restore [--no-per-key]        re-apply the last lighting state\n"
      "                                saved in ~/.config/gmk67ctl/, including\n"
      "                                per-key colors; --no-per-key skips the\n"
      "                                per-key colors\n",
      restore_help, cmd_restore },
    { "export",
      "  export <file>                 export saved state (config, effect and\n"
      "                                per-key colors) to a file\n",
      export_help, cmd_export },
    { "import",
      "  import <file>                 import saved state from a file\n"
      "\n",
      import_help, cmd_import },
};
const int ncommands = sizeof commands / sizeof commands[0];

const struct command_def *command_by_name(const char *name)
{
    for (int i = 0; i < ncommands; i++)
        if (!strcmp(commands[i].name, name))
            return &commands[i];
    return NULL;
}

int is_command(const char *c)
{
    return command_by_name(c) != NULL;
}
