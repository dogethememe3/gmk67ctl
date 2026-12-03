# fish completion for gmk67ctl (Zuoya GMK67 keyboard control)

# First column of `gmk67ctl <cmd>`; falls back to a built-in list when the
# binary is missing or fails, so completion always offers candidates.
function __gmk67ctl_names
    set -l out
    if command -q gmk67ctl
        set out (gmk67ctl $argv[1] 2>/dev/null | awk '{print $1}')
    end
    if test -n "$out"
        printf '%s\n' $out
        return
    end
    switch $argv[1]
        case effects
            printf '%s\n' static single-on single-off glittering falling \
                colorful breath spectrum outward scrolling rolling \
                rotating explode launch ripples flowing pulsating tilt \
                shuttle off
        case keys
            printf '%s\n' esc 1 2 3 4 5 6 7 8 9 0 - = backspace tab \
                q w e r t y u i o p [ ] "\\" del caps a s d f g h j k l ';' \
                "'" enter pgup lshift z x c v b n m , . / rshift up pgdn \
                lctrl win lalt space ralt fn left down right
    end
end

# Preset color names with the vendor hex value (Zuoya theme palette) as a
# description: prints "name<TAB>hex" so fish shows the hex next to each name.
function __gmk67ctl_colors
    set -l names
    if command -q gmk67ctl
        set names (gmk67ctl colors 2>/dev/null | awk '{print $1}')
    end
    if test (count $names) -eq 0
        set names red orange yellow green cyan blue indigo purple \
            magenta pink white black
    end
    for n in $names
        switch $n
        case red
            printf '%s\t%s\n' $n '#ff0000'
        case orange
            printf '%s\t%s\n' $n '#ff7a00'
        case yellow
            printf '%s\t%s\n' $n '#ffd000'
        case green
            printf '%s\t%s\n' $n '#00ff00'
        case cyan
            printf '%s\t%s\n' $n '#00ffd0'
        case blue
            printf '%s\t%s\n' $n '#00a2ff'
        case indigo
            printf '%s\t%s\n' $n '#0000ff'
        case purple
            printf '%s\t%s\n' $n '#8000ff'
        case magenta
            printf '%s\t%s\n' $n '#ff00ff'
        case pink
            printf '%s\t%s\n' $n '#ff0080'
        case white
            printf '%s\t%s\n' $n '#ffffff'
        case black
            printf '%s\t%s\n' $n '#000000'
        case '*'
            printf '%s\n' $n
        end
    end
end

# -f (no-files) on every line below keeps fish from falling back to generic
# file completion, so <TAB> only ever offers gmk67ctl options.
# one complete call per candidate: fish keeps only the LAST -a of a call
complete -c gmk67ctl -n "__fish_use_subcommand" -f -a list   -d "List detected devices"
complete -c gmk67ctl -n "__fish_use_subcommand" -f -a keys   -d "List key names and light indices"
complete -c gmk67ctl -n "__fish_use_subcommand" -f -a effects -d "List lighting effect names/ids"
complete -c gmk67ctl -n "__fish_use_subcommand" -f -a colors -d "List preset color names"
complete -c gmk67ctl -n "__fish_use_subcommand" -f -a info   -d "Request a state read"
complete -c gmk67ctl -n "__fish_use_subcommand" -f -a light  -d "Set lighting effect"
complete -c gmk67ctl -n "__fish_use_subcommand" -f -a remap  -d "Remap keys"
complete -c gmk67ctl -n "__fish_use_subcommand" -f -a macro  -d "Write text macros"
complete -c gmk67ctl -n "__fish_use_subcommand" -f -a reset  -d "Restore defaults, clear macros"
complete -c gmk67ctl -n "__fish_use_subcommand" -f -a full-reset -d "Restore factory defaults and remove all saved state"
complete -c gmk67ctl -n "__fish_use_subcommand" -f -a restore -d "Re-apply last saved lighting state"
complete -c gmk67ctl -n "__fish_use_subcommand" -f -a export -d "Export saved state to a file"
complete -c gmk67ctl -n "__fish_use_subcommand" -f -a import -d "Import saved state from a file"

# global flags
complete -c gmk67ctl -s d -l device -d "Open this device" -r -a "(__fish_complete_path /dev/hidraw*)"
complete -c gmk67ctl -f -s q -l quiet  -d "Suppress informational output"
complete -c gmk67ctl -f -s h -l help   -d "Show usage"

# gmk67ctl takes no file arguments anywhere except export/import (the device
# path is handled by the -d option above), so disable file completion globally:
# with zero word candidates fish would otherwise fall back to inserting file
# paths. export/import re-enable file completion for their <file> argument.
complete -c gmk67ctl -f

# True when the line has `light` but not `per-key`. A `complete -n` condition
# string can't express `A and not B`: fish parses the whole string as a single
# command, so `and` is swallowed into the argument list. Inside a function
# body `and` is a real keyword, so the logic only works there.
function __gmk67ctl_in_light
    __fish_seen_subcommand_from light
    and not __fish_seen_subcommand_from per-key
end

# light
# -r (require-parameter) on every value-taking option: fish only completes the
# spaced form "-e <TAB>" when the option requires a parameter.
# `per-key` is deliberately NOT offered as a word candidate: fish auto-inserts
# a lone candidate on <TAB>, which would jam `per-key` into the line.
complete -c gmk67ctl -n "__gmk67ctl_in_light" -f -r \
    -s e -l effect -d "Effect" -a "(__gmk67ctl_names effects)"
complete -c gmk67ctl -n "__gmk67ctl_in_light" -f -r \
    -s c -l color -d "Color (name, #RRGGBB, or R,G,B)" -a "(__gmk67ctl_colors)"
complete -c gmk67ctl -n "__gmk67ctl_in_light" -f \
    -s r -l random -d "Random/rainbow color"
complete -c gmk67ctl -n "__gmk67ctl_in_light" -f -r \
    -s b -l brightness -d "Brightness 0-16" -a "(seq 0 16)"
complete -c gmk67ctl -n "__gmk67ctl_in_light" -f -r \
    -s s -l speed -d "Speed 0-16" -a "(seq 0 16)"
complete -c gmk67ctl -n "__gmk67ctl_in_light" -f -r \
    -s d -l direction -d "Direction 0-3" -a "(seq 0 3)"
complete -c gmk67ctl -n "__gmk67ctl_in_light" -f \
    -s h -l help -d "Show light options"

# per-key (subcommand of light); only active once `per-key` itself has been
# typed, so plain `light` options never mix in per-key ones.
complete -c gmk67ctl -n "__fish_seen_subcommand_from per-key" -f -r \
    -s k -l key -d "key[,key...]=R,G,B|#RRGGBB|name" -a "(__gmk67ctl_names keys)"
complete -c gmk67ctl -n "__fish_seen_subcommand_from per-key" -f -r \
    -l all -d "Set every key to one color" -a "(__gmk67ctl_colors)"
complete -c gmk67ctl -n "__fish_seen_subcommand_from per-key" -f -r \
    -s b -l brightness -d "Brightness 0-16" -a "(seq 0 16)"
complete -c gmk67ctl -n "__fish_seen_subcommand_from per-key" -f -r \
    -l base -d "Color the non-custom keys are filled with" \
    -a "(__gmk67ctl_colors)"
complete -c gmk67ctl -n "__fish_seen_subcommand_from per-key" -f \
    -s h -l help -d "Show per-key options"

# remap
complete -c gmk67ctl -n "__fish_seen_subcommand_from remap" -f -r -s l -l layer -d "Layer" -a top
complete -c gmk67ctl -n "__fish_seen_subcommand_from remap" -f -r -s l -l layer -d "Layer" -a fn
complete -c gmk67ctl -n "__fish_seen_subcommand_from remap" -f -r \
    -s k -l key -d "key=target" -a "(__gmk67ctl_names keys)"
complete -c gmk67ctl -n "__fish_seen_subcommand_from remap" -f \
    -s h -l help -d "Show remap options"

# macro
complete -c gmk67ctl -n "__fish_seen_subcommand_from macro" -f -r \
    -s k -l key -d "Key" -a "(__gmk67ctl_names keys)"
complete -c gmk67ctl -n "__fish_seen_subcommand_from macro" -f -r \
    -s t -l text -d "Macro text"
complete -c gmk67ctl -n "__fish_seen_subcommand_from macro" -f -r \
    -s d -l delay -d "Delay in ms"
complete -c gmk67ctl -n "__fish_seen_subcommand_from macro" -f \
    -s h -l help -d "Show macro options"

# reset
complete -c gmk67ctl -n "__fish_seen_subcommand_from reset" -f \
    -l per-key -d "Clear per-key colors (keyboard and saved state)"
complete -c gmk67ctl -n "__fish_seen_subcommand_from reset" -f \
    -s h -l help -d "Show reset options"

# restore
complete -c gmk67ctl -n "__fish_seen_subcommand_from restore" -f \
    -l per-key -d "Also restore per-key colors"
complete -c gmk67ctl -n "__fish_seen_subcommand_from restore" -f \
    -s h -l help -d "Show restore options"

# export / import: take a single <file> argument (no other options; -q and
# -h are global flags defined above). The <file> completes as a path.
complete -c gmk67ctl -n "__fish_seen_subcommand_from export" -f \
    -a "(__fish_complete_path)"
complete -c gmk67ctl -n "__fish_seen_subcommand_from export" -f \
    -s h -l help -d "Show export options"
complete -c gmk67ctl -n "__fish_seen_subcommand_from import" -f \
    -a "(__fish_complete_path)"
complete -c gmk67ctl -n "__fish_seen_subcommand_from import" -f \
    -s h -l help -d "Show import options"
