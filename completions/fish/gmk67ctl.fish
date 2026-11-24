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
                colourful breath spectrum outward scrolling rolling \
                rotating explode launch ripples flowing pulsating tilt \
                shuttle off perkey
        case colors
            printf '%s\n' red orange yellow green cyan blue indigo purple \
                magenta pink white black
        case keys
            printf '%s\n' esc 1 2 3 4 5 6 7 8 9 0 - = backspace tab \
                q w e r t y u i o p [ ] "\\" del caps a s d f g h j k l ';' \
                "'" enter pgup lshift z x c v b n m , . / rshift up pgdn \
                lctrl win lalt space ralt fn left down right
    end
end

complete -c gmk67ctl -n "__fish_use_subcommand" \
    -a list   -d "List detected devices" \
    -a keys   -d "List key names and light indices" \
    -a effects -d "List lighting effect names/ids" \
    -a colors -d "List preset colour names" \
    -a info   -d "Request a state read" \
    -a light  -d "Set lighting effect" \
    -a perkey -d "Set per-key colours" \
    -a remap  -d "Remap keys" \
    -a macro  -d "Write text macros" \
    -a reset  -d "Restore defaults, clear macros"

# global flags
complete -c gmk67ctl -s d -l device -d "Open this device" -r -a "(__fish_complete_path /dev/hidraw*)"
complete -c gmk67ctl -s q -l quiet  -d "Suppress informational output"

# light
complete -c gmk67ctl -n "__fish_seen_subcommand_from light" \
    -s e -d "Effect" -a "(__gmk67ctl_names effects)"
complete -c gmk67ctl -n "__fish_seen_subcommand_from light" \
    -s c -d "Colour (name or R,G,B)" -a "(__gmk67ctl_names colors)"
complete -c gmk67ctl -n "__fish_seen_subcommand_from light" \
    -s r -d "Random/rainbow colour"
complete -c gmk67ctl -n "__fish_seen_subcommand_from light" \
    -s b -d "Brightness 1-16" -a "(seq 1 16)"
complete -c gmk67ctl -n "__fish_seen_subcommand_from light" \
    -s s -d "Speed 1-16" -a "(seq 1 16)"
complete -c gmk67ctl -n "__fish_seen_subcommand_from light" \
    -s d -d "Direction 0-3" -a "(seq 0 3)"

# perkey
complete -c gmk67ctl -n "__fish_seen_subcommand_from perkey" \
    -s k -d "key=R,G,B" -a "(__gmk67ctl_names keys)"
complete -c gmk67ctl -n "__fish_seen_subcommand_from perkey" \
    -l all -d "Set every key to one colour" -a "(__gmk67ctl_names colors)"
complete -c gmk67ctl -n "__fish_seen_subcommand_from perkey" \
    -l brightness -d "Brightness 1-16" -a "(seq 1 16)"

# remap
complete -c gmk67ctl -n "__fish_seen_subcommand_from remap" \
    -s l -d "Layer" -a "top fn"
complete -c gmk67ctl -n "__fish_seen_subcommand_from remap" \
    -s k -d "key=target" -a "(__gmk67ctl_names keys)"

# macro
complete -c gmk67ctl -n "__fish_seen_subcommand_from macro" \
    -s k -d "Key" -a "(__gmk67ctl_names keys)"
complete -c gmk67ctl -n "__fish_seen_subcommand_from macro" \
    -s t -d "Macro text"
complete -c gmk67ctl -n "__fish_seen_subcommand_from macro" \
    -s d -d "Delay in ms"
