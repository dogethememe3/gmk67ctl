# gmk67ctl

CLI utility for controlling the **Zuoya GMK67** mechanical keyboard (USB
`05ac:024f`) on Linux — lighting effects, per-key RGB and key remapping, over
wired USB. No vendor software required.

The protocol was reverse-engineered from the vendor driver's HID traffic
([bitten-security/zuoya-gmk67](https://github.com/bitten-security/zuoya-gmk67),
[yasasgit/gmk67-openrgb](https://github.com/yasasgit/gmk67-openrgb)) and
verified on hardware. Connect the keyboard by USB cable — the 2.4G dongle and
Bluetooth do not accept these commands.

Full option reference: `man gmk67ctl`.

## Commands

```
gmk67ctl                           show device and previously set options
gmk67ctl list                      list detected devices
gmk67ctl keys                      list key names and light indices
gmk67ctl effects                   list lighting effect names/ids
gmk67ctl colors                    list preset color names
gmk67ctl info                      request a state read (best effort)
gmk67ctl light ...                 set lighting (light -h)
gmk67ctl light per-key ...         set per-key colors (light per-key -h)
gmk67ctl remap ...                 remap keys (remap -h)
gmk67ctl macro ...                 write text macros (macro -h)
gmk67ctl reset [--per-key]         restore defaults; --per-key only clears per-key
gmk67ctl restore [--no-per-key]    re-apply last saved lighting state
gmk67ctl full-reset                restore defaults and remove saved state
```

Global flags: `-d /dev/hidrawN` (specific device), `-h` (help), `-q` (quiet,
anywhere on the command line).

Behavior notes:
- Omitted `light` options keep the last value gmk67ctl set (factory defaults
  when nothing was saved).
- `light per-key` keeps colors from earlier runs; only the keys named this run
  change. `--base` fills keys without a custom color.
- A `remap` write replaces the whole layer table — unlisted keys return to
  their default function.

## Examples

```
# lighting
gmk67ctl light -e spectrum -c blue
gmk67ctl light -e off

# per-key colors
gmk67ctl light per-key -k a,s,d,f=blue
gmk67ctl light per-key --all 20,20,20 --brightness 8
gmk67ctl light per-key -k a=red --base blue

# remapping (each write replaces the whole layer table)
gmk67ctl remap -l top -k esc=caps -k caps=esc
gmk67ctl remap -l fn  -k 1=volup -k 2=voldown

# macros (bind a slot with remap)
gmk67ctl macro -k fn -t 'hello {ENTER} world'

# multiple keyboards
gmk67ctl -d /dev/hidraw2 light -e breath
```

## Building

Requirements: a C compiler and kernel headers (for `linux/hidraw.h`):

```
sudo pacman -S base-devel linux-headers
make
sudo make install        # installs to /usr/local/bin + man page + completions
```

or directly:

```
gcc -Wall -Os -o gmk67ctl src/*.c
```

No other dependencies — only libc and the `hidraw` ioctls.

## udev rule

`/dev/hidraw*` devices are root-only by default. Add a rule so the `input`
group can access the keyboard:

```
KERNEL=="hidraw*", SUBSYSTEM=="hidraw", ATTRS{idVendor}=="05ac", \
ATTRS{idProduct}=="024f", MODE="0660", GROUP="input"
```

```
echo 'KERNEL=="hidraw*", SUBSYSTEM=="hidraw", ATTRS{idVendor}=="05ac", ATTRS{idProduct}=="024f", MODE="0660", GROUP="input"' \
  | sudo tee /etc/udev/rules.d/99-gmk67.rules
sudo udevadm control --reload-rules && sudo udevadm trigger
```

Your user must be in the `input` group (`sudo usermod -aG input $USER`, then
re-login); otherwise run with `sudo`. gmk67ctl checks access before opening
the device and exits with an actionable hint when the rule is not in effect or
your user is missing from the `input` group.

## Notes / limitations

- Wired USB only; the 2.4G dongle does not accept these reports.
- The keyboard cannot report its state, so gmk67ctl remembers the last
  `light` / `light per-key` values in `~/.config/gmk67ctl/`.
- The two status LEDs next to Fn and the rotary knob are not addressable.
- The USB polling rate (1000 Hz) cannot be changed.
- **Verified on stock firmware HFD801 V1.00:** lighting, per-key colors and
  key→key remapping work. Media-key entries and macro bindings are written
  but ignored by the firmware (a note is printed).
- The battery level cannot be read over USB; the only indicator is the battery
  LED beside Fn (red = low, green = ok).
- In Windows mode, `Fn+1..12` emits media events instead of F-keys. An
  OS-level workaround is [keyd](https://github.com/rvaiya/keyd) — a ready-made
  GMK67 config lives in this
  [gist](https://gist.github.com/Joao-Peterson/d9b327b17933a128ee6d94c4c418df0c).
