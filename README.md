# gmk67ctl

CLI utility for controlling the **Zuoya GMK67** mechanical keyboard (USB
`05ac:024f`) on Linux — lighting effects, per-key RGB and key remapping,
over wired USB. Media-key and macro targets are implemented too, but the
stock firmware (HFD801 V1.00) ignores them — see *Notes / limitations*.

No vendor software required. The protocol was reverse-engineered from the
vendor driver's HID traffic (see `bitten-security/zuoya-gmk67` and
`yasasgit/gmk67-openrgb` for the full write-ups) and verified on hardware.
The keyboard talks 64-byte HID feature reports (no report ID) on interface
0; every command is a `SET_REPORT` followed by a `GET_REPORT`.

The 2.4G dongle and Bluetooth do not accept these commands — connect the
keyboard by USB cable.

## Commands

```
gmk67ctl list                          list detected devices
gmk67ctl keys                          list key names and light indices
gmk67ctl effects                       list lighting effect names/ids
gmk67ctl colors                       list preset colour names
gmk67ctl info                          request a state read (best effort)

gmk67ctl light [-e <effect>] [-c R,G,B|name] [-r] [-b <1-16>] [-s <1-16>] [-d <0-3>]
gmk67ctl perkey -k <key>=R,G,B ... [--all R,G,B] [--brightness <1-16>]
gmk67ctl remap -l <top|fn> -k <key>=<target> ...
gmk67ctl macro -k <key> -t '<text>' [-d <ms>] ...
gmk67ctl reset                         restore default keymap, clear macros
```

- `light`: effects are `static`, `breath`, `spectrum`, `ripples`, ...
  (`-e off` turns the backlight off); `-c` takes a preset name (`red`,
  `blue`, `white`, ... — see `gmk67ctl colors`) or an explicit `R,G,B`;
  `-r` = random/rainbow colour. The keyboard cannot report its active
  effect, so the last effect set with `-e` is remembered in
  `~/.config/gmk67ctl/effect` and reused when `-c` is given without `-e`
  (falls back to `static` if nothing was set; cleared by `reset`).
- `perkey`: saves per-key colours and switches the keyboard into per-key
  mode (effect `0x80`).
- `remap`: `<target>` is a key name, a media name (`volup`, `mute`,
  `playpause`, ...), `macro:<slot>` or `none`. Writing a layer replaces the
  whole table — unlisted keys return to their default function.
- `macro`: text macros (`hello {ENTER} world`); slots are assigned in order.
  Bind one with `remap -k <key>=macro:<slot>`.
- `-d /dev/hidrawN`: open a specific device instead of auto-detect.
- `-q` / `--quiet`: suppress informational output (summaries, progress,
  lists); errors and warnings are still printed. Accepted anywhere on the
  command line.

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
names, preset colours, brightness/speed ranges and `/dev/hidraw*`
devices. Effect, key and colour candidates are read live from the binary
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
then re-login). Without the rule, run the tool with `sudo`.

## Notes / limitations

- Wired USB only; the 2.4G dongle does not accept these reports.
- The two status LEDs next to Fn and the rotary knob are not addressable.
- The USB polling rate (1000 Hz) cannot be changed — the vendor app has no
  such setting either.
- Writing a keymap layer or the macro area replaces the whole table/area.
- **Verified on stock firmware HFD801 V1.00:** lighting effects, per-key
  colours and key→key remapping all work. Media-key entries and macro
  bindings are accepted by the device (writes succeed) but the firmware
  ignores them on both layers — the tool prints a note when you write them.
  For media keys, an OS-level tool such as `input-remapper` works around
  this.
