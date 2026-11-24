# fish completion for gmk67ctl (Zuoya GMK67 keyboard control)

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
    -s e -d "Effect" -a "(gmk67ctl effects | awk '{print \$1}')"
complete -c gmk67ctl -n "__fish_seen_subcommand_from light" \
    -s c -d "Colour (name or R,G,B)" -a "(gmk67ctl colors | awk '{print \$1}')"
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
    -s k -d "key=R,G,B" -a "(gmk67ctl keys | awk '{print \$1}')"
complete -c gmk67ctl -n "__fish_seen_subcommand_from perkey" \
    -l all -d "Set every key to one colour" -a "(gmk67ctl colors | awk '{print \$1}')"
complete -c gmk67ctl -n "__fish_seen_subcommand_from perkey" \
    -l brightness -d "Brightness 1-16" -a "(seq 1 16)"

# remap
complete -c gmk67ctl -n "__fish_seen_subcommand_from remap" \
    -s l -d "Layer" -a "top fn"
complete -c gmk67ctl -n "__fish_seen_subcommand_from remap" \
    -s k -d "key=target" -a "(gmk67ctl keys | awk '{print \$1}')"

# macro
complete -c gmk67ctl -n "__fish_seen_subcommand_from macro" \
    -s k -d "Key" -a "(gmk67ctl keys | awk '{print \$1}')"
complete -c gmk67ctl -n "__fish_seen_subcommand_from macro" \
    -s t -d "Macro text"
complete -c gmk67ctl -n "__fish_seen_subcommand_from macro" \
    -s d -d "Delay in ms"
