# gmk67ctl

CLI utility for controlling the **Zuoya GMK67** mechanical keyboard (USB
`05ac:024f`) on Linux — lighting effects, per-key RGB and key remapping,
over wired USB. Media-key and macro targets are implemented too, but the
stock firmware (HFD801 V1.00) ignores them — see *Notes / limitations*.

No vendor software required. The protocol was reverse-engineered from the
vendor driver's HID traffic (see
[bitten-security/zuoya-gmk67](https://github.com/bitten-security/zuoya-gmk67)
and [yasasgit/gmk67-openrgb](https://github.com/yasasgit/gmk67-openrgb)
for the full write-ups) and verified on hardware.
The keyboard talks 64-byte HID feature reports (no report ID) on interface
0; every command is a `SET_REPORT` followed by a `GET_REPORT`.

The 2.4G dongle and Bluetooth do not accept these commands — connect the
keyboard by USB cable.

## Commands

```
gmk67ctl                               show device and previously set options
gmk67ctl list                          list detected devices
gmk67ctl keys                          list key names and light indices
gmk67ctl effects                       list lighting effect names/ids
gmk67ctl colors                        list preset color names
gmk67ctl info                          request a state read (best effort)

gmk67ctl light [-e|--effect <effect>] [-c|--color R,G,B|#RRGGBB|name] [-r|--random] [-b|--brightness <0-16>] [-s|--speed <0-16>] [-d|--direction <0-3>] [-h]
gmk67ctl light per-key [-k|--key <key>[,<key>...]=R,G,B|#RRGGBB|name] ... [--all R,G,B|#RRGGBB|name] [-b|--brightness <0-16>] [--base <color>] [-h]
gmk67ctl remap [-l|--layer <top|fn>] [-k|--key <key>=<target>] ... [-h]
gmk67ctl macro [-k|--key <key>] [-t|--text '<text>'] [-d|--delay <ms>] ... [-h]
gmk67ctl reset [--per-key]              restore default keymap, macros and lighting;
                                        --per-key only clears the per-key colors
                                        (keyboard and saved state)
gmk67ctl restore [--no-per-key]         re-apply last saved lighting state,
                                        including per-key colors;
                                        --no-per-key skips the per-key colors
gmk67ctl full-reset                     restore factory defaults and remove
                                        all saved state in ~/.config/gmk67ctl/
```

- `light`: effects are `static`, `breath`, `spectrum`, `ripples`, ...
  (`-e off` turns the backlight off); `-c` takes a preset name (`red`,
  `blue`, `white`, ... — see `gmk67ctl colors`), a hex value like
  `#ff8000`, or an explicit `R,G,B`;
  `-r` = random/rainbow color; `-b 0` turns the light off, `-s 0` freezes
  the animation in place. Every option is optional: any omitted value keeps
  the last value set by gmk67ctl (factory defaults when nothing was set),
  so `light -b 10` only changes the brightness. With a saved per-key
  state, `light -b` alone (no other option) updates the per-key
  brightness in place — the keyboard stays in per-key mode. `light -h`
  prints all options.
- `light per-key`: `-k` takes `<key>[,<key>...]` (a `,`-separated list sharing one
  color — e.g. `a,c=red`) and `--all` a preset name, `#RRGGBB`, or
  `R,G,B`; saves per-key colors, sets the per-key brightness
  (`--brightness 0` turns the key lights off; omitted, it keeps the
  previous per-key brightness, else the last main light brightness) and
  switches the keyboard into per-key mode (effect `0x80`).
  Colors set by earlier `light per-key` runs are kept; only the keys named in
  this run change. Keys without a custom color are filled with the base
  color (`--base`; default: the previously saved per-key base, else the
  last main light color, factory white if none is saved). `--base` only
  affects keys without a custom entry — earlier custom keys keep their
  colors; use `--all` or `reset --per-key` to clear them.
- `remap`: `<target>` is a key name, a media name (`volup`, `mute`,
  `playpause`, ...), `macro:<slot>` or `none`. Writing a layer replaces the
  whole table — unlisted keys return to their default function.
- `macro`: text macros (`hello {ENTER} world`); slots are assigned in order.
  Bind one with `remap -k <key>=macro:<slot>`.
- `full-reset`: same as `reset`, but also removes all saved state in
  ~/.config/gmk67ctl/ (state files and their directory), so the status
  output goes back to "none set". Works without a keyboard: the
  keyboard is only reset when one is found; the saved state is
  removed either way.
- `-d /dev/hidrawN` / `--device`: open a specific device instead of auto-detect.
- `-h` / `--help`: show usage (before the command name).
- `-q` / `--quiet`: suppress informational output (summaries, progress,
  lists); errors and warnings are still printed. Accepted anywhere on the
  command line.

## Examples

```
# lighting
gmk67ctl light -e spectrum -c blue     # blue spectrum
gmk67ctl light -c #ff8000              # change only the color
gmk67ctl light -e breath -b 10 -s 5    # breath, dimmer, faster
gmk67ctl light -r                      # random/rainbow color
gmk67ctl light -e off                  # backlight off
gmk67ctl light -b 0                    # also off (brightness 0)

# per-key colors
gmk67ctl light per-key -k a=red               # one key
gmk67ctl light per-key -k a,s,d,f=blue        # several keys, one color
gmk67ctl light per-key -k caps=white -k enter=green
gmk67ctl light per-key --all 20,20,20 --brightness 8   # dim every key
gmk67ctl light per-key -k a=red --base blue      # rest filled with blue

# remapping (each write replaces the whole layer table)
gmk67ctl remap -l top -k esc=caps -k caps=esc   # swap Esc/Caps
gmk67ctl remap -l top -k lctrl=none             # kill a key
gmk67ctl remap -l fn  -k 1=volup -k 2=voldown   # Fn row to media keys
gmk67ctl remap -l top -k fn=macro:0             # bind a macro slot

# macros (slots assigned in order; bind one with remap)
gmk67ctl macro -k fn -t 'hello {ENTER} world'
gmk67ctl macro -k lalt -t '{CTRL}{C}' -d 100    # 100 ms pause after

# multiple keyboards
gmk67ctl -d /dev/hidraw2 light -e breath
```

## Compiling (Arch Linux)

Requirements: a C compiler and the kernel headers (for `linux/hidraw.h`):

```
sudo pacman -S base-devel linux-headers
```

Build with make:

```
make
sudo make install        # installs to /usr/local/bin + man page + completions
```

or directly:

```
gcc -Wall -Os -o gmk67ctl gmk67ctl.c
```

No other dependencies — it uses only libc and the `hidraw` ioctls. After
installing, read the manual with `man gmk67ctl`.

## Shell completion

Bash, zsh and fish completions are installed by `make install` into the
standard auto-loaded locations:

```
$(PREFIX)/share/bash-completion/completions/gmk67ctl
$(PREFIX)/share/zsh/site-functions/_gmk67ctl
$(PREFIX)/share/fish/vendor_completions.d/gmk67ctl.fish
```

They complete subcommands, flags and their values — effect names, key
names, preset colors, brightness/speed ranges and `/dev/hidraw*`
devices. Effect, key and color candidates are read live from the binary
(`gmk67ctl effects`, `keys`, `colors`), so they always match what the
tool accepts. No manual sourcing is needed; the shells pick the files up
automatically on the next login (bash requires the `bash-completion`
package).

## udev rule

`/dev/hidraw*` devices are root-only by default. Add a rule so the
`input` group can access the keyboard:

```
KERNEL=="hidraw*", SUBSYSTEM=="hidraw", ATTRS{idVendor}=="05ac", \
ATTRS{idProduct}=="024f", MODE="0660", GROUP="input"
```

e.g.:

```
echo 'KERNEL=="hidraw*", SUBSYSTEM=="hidraw", ATTRS{idVendor}=="05ac", ATTRS{idProduct}=="024f", MODE="0660", GROUP="input"' \
  | sudo tee /etc/udev/rules.d/99-gmk67.rules
sudo udevadm control --reload-rules && sudo udevadm trigger
```

Your user must be in the `input` group (`sudo usermod -aG input $USER`,
then re-login). Without the rule, run the tool with `sudo`. gmk67ctl
checks access before opening the device and exits with an actionable
hint when the rule is not in effect (the node is not owned root:input)
or your user is missing from the `input` group; running as root
bypasses the check.

## Notes / limitations

- Wired USB only; the 2.4G dongle does not accept these reports.
- The two status LEDs next to Fn and the rotary knob are not addressable.
- The battery level cannot be read over USB — there is no protocol
  command and the device exposes no HID battery profile (no
  `power_supply` node, `upower` shows nothing). The only indicator is
  the battery LED beside Fn (red = low, green = ok); over USB the
  keyboard charges while connected.
- The USB polling rate (1000 Hz) cannot be changed — the vendor app has no
  such setting either.
- Writing a keymap layer or the macro area replaces the whole table/area.
- **Verified on stock firmware HFD801 V1.00:** lighting effects, per-key
  colors and key→key remapping all work. Media-key entries and macro
  bindings are accepted by the device (writes succeed) but the firmware
  ignores them on both layers — the tool prints a note when you write them.
- In Windows mode, `Fn+1..12` emits media events (screen brightness,
  volume, ...) instead of F-keys; the macOS-mode switch fixes the F-keys
  but breaks the modifier keys. An OS-level workaround is
  [keyd](https://github.com/rvaiya/keyd) — a ready-made GMK67 config
  (media keys → F1–F12, capslock overload, volume knob via `Meta+knob`)
  lives in this
  [gist](https://gist.github.com/Joao-Peterson/d9b327b17933a128ee6d94c4c418df0c).
