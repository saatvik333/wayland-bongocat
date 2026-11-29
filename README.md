<div align="center">

# Bongo Cat for Wayland

A bongo cat that lives on your screen edge and drums along as you type, click
and play.

[![CI](https://img.shields.io/github/actions/workflow/status/saatvik333/wayland-bongocat/ci.yml?branch=main&style=flat-square&label=CI&labelColor=313244&color=a6e3a1)](https://github.com/saatvik333/wayland-bongocat/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/saatvik333/wayland-bongocat?style=flat-square&label=release&labelColor=313244&color=b4befe)](https://github.com/saatvik333/wayland-bongocat/releases)
[![AUR](https://img.shields.io/aur/version/bongocat?style=flat-square&label=AUR&labelColor=313244&color=cba6f7)](https://aur.archlinux.org/packages/bongocat)
[![License](https://img.shields.io/badge/license-MIT-f9e2af?style=flat-square&labelColor=313244)](LICENSE)

<img src="assets/preview.gif" width="720" alt="Bongo cat drumming to key presses, sweating through a typing frenzy, playing the heart, sparkle, surprise and cheer emotes, then switching between Tokyo Night, Gruvbox and Catppuccin colors">

<img src="assets/idle.gif" width="360" alt="Idle bongo cat blinking, twitching an ear and yawning, then falling asleep">
<img src="assets/themes.gif" width="360" alt="Bongo cat recolored live in five palettes: default, Tokyo Night, Gruvbox, Nord and Catppuccin">

<sub>Left: blinks, ear twitches and yawns while idle, then sleep. Right: one
config reload per palette.</sub>

</div>

## Features

- **Plays along with every input.** Each keyboard drives the paws as soon as
  you plug it in. Mice and gamepads can join in too. The left half of the
  keyboard plays the left paw, and a held key keeps its paw down.
- **Has a life of its own.** When you stop typing, the cat blinks, twitches
  an ear and yawns. Type fast enough and it sweats. It can also fall asleep
  after a while without input, or on a schedule you set.
- **Takes cues from scripts.** Send hearts, sparkles, surprise or cheer from a
  keybind or chat command. Status bars and stream overlays can follow the cat
  through a JSON status stream.
- **Stays out of the way.** The cat follows your focused monitor and hides
  under fullscreen windows. It's event-driven, so nothing polls in the
  background.
- **Fits your look.** Recolor the cat and the bar, change size and position
  per monitor, or swap in your own SVG skin. The art stays sharp at any size
  and scale.
- **Respects your privacy.** Key codes never leave the small input helper and
  never appear in logs.

Bongo Cat needs a compositor with `wlr-layer-shell`, such as Sway, Hyprland,
Niri, river or Wayfire. GNOME doesn't support this protocol.

## Install

**Arch Linux** ([AUR](https://aur.archlinux.org/packages/bongocat)):

```bash
yay -S bongocat
```

**Nix:**

```bash
nix run github:saatvik333/wayland-bongocat
```

NixOS and Home Manager modules are documented in
[nix/NIXOS.md](nix/NIXOS.md).

**From source** (needs `wayland-client`, `make` and a C23 compiler):

```bash
git clone https://github.com/saatvik333/wayland-bongocat.git
cd wayland-bongocat && make && sudo make install
```

Bongo Cat reads input devices from `/dev/input`, so your user must be in the
`input` group:

```bash
sudo usermod -aG input "$USER"   # then log out and back in
```

## Quick start

```bash
bongocat --doctor         # check configuration, devices and compositor support
bongocat --watch-config   # run it and reload when the configuration changes
```

To start the cat when you log in, add it to your compositor's startup
commands:

| Compositor | Configuration line                                |
| ---------- | ------------------------------------------------- |
| Niri       | `spawn-at-startup "bongocat" "--watch-config"`    |
| Hyprland   | `exec-once = bongocat --watch-config`             |
| Sway       | `exec bongocat --watch-config`                    |

On NixOS, set `programs.wayland-bongocat.autostart = true` instead.

## Configuration

Bongo Cat reads `$XDG_CONFIG_HOME/bongocat/bongocat.conf`,
`~/.config/bongocat/bongocat.conf` or `./bongocat.conf`, or the file you pass
with `-c FILE`. Every setting is optional, and
[`bongocat.conf.example`](bongocat.conf.example) documents each one.

For example, this puts a large cat on a transparent bar at the bottom of the
screen:

```ini
cat_height=110
overlay_height=120
overlay_opacity=0
overlay_position=bottom
cat_x_offset=0
cat_y_offset=0
```

### Appearance

| Setting                   | Values                        | Default   | Description                                   |
| ------------------------- | ----------------------------- | --------- | --------------------------------------------- |
| `cat_height`              | 10-200                        | 40        | Cat height in pixels                          |
| `cat_align`               | left/center/right             | center    | Horizontal alignment                          |
| `cat_x_offset`            | integer                       | 100       | Horizontal offset from the alignment          |
| `cat_y_offset`            | integer                       | 10        | Vertical offset from the bar center           |
| `overlay_height`          | 20-300                        | 50        | Bar height in pixels                          |
| `overlay_opacity`         | 0-255                         | 150       | Bar background opacity (0 is transparent)     |
| `overlay_position`        | top/bottom                    | top       | Screen edge                                   |
| `layer`                   | background/bottom/top/overlay | top       | Layer-shell layer                             |
| `mirror_x`, `mirror_y`    | 0/1                           | 0         | Flip the cat horizontally or vertically       |
| `disable_fullscreen_hide` | 0/1                           | 0         | Stay visible over fullscreen windows          |
| `overlay_color`           | `#RRGGBB`                     | `#000000` | Bar color; its opacity is `overlay_opacity`   |
| `cat_color`               | `#RRGGBB`                     | `#ffffff` | Replaces the cat's white                      |
| `cat_outline_color`       | `#RRGGBB`                     | `#000000` | Replaces the outline black                    |
| `cat_accent_color`        | `#RRGGBB`                     | `#f0abab` | Replaces the pink of paw pads and hearts      |
| `cat_impact_color`        | `#RRGGBB`                     | `#db3636` | Replaces the red of impact lines              |
| `skin_dir`                | absolute or `~/` path         | built-in  | Directory of replacement artwork; see [Skins](#skins) |

### Monitors and input

| Setting                   | Values                 | Default   | Description                                   |
| ------------------------- | ---------------------- | --------- | --------------------------------------------- |
| `monitor`                 | comma-separated names  | automatic | Monitors to show the cat on                   |
| `follow_active_monitor`   | 0/1                    | 1         | In automatic mode, follow the focused monitor |
| `input_sources`           | keyboard,mouse,gamepad | keyboard  | Devices whose keys and buttons play the paws  |
| `keyboard_device`         | path in `/dev/input/`  | all       | Device to read; repeatable                    |
| `keyboard_name`           | text                   | all       | Read devices whose name contains it; repeatable |
| `enable_hand_mapping`     | 0/1                    | 1         | Left keyboard half, left mouse buttons and the gamepad's left side play the left paw; 0 picks a random paw and ignores holds |

### Behavior

| Setting                   | Values       | Default | Description                                   |
| ------------------------- | ------------ | ------- | --------------------------------------------- |
| `fps`                     | 1-120        | 60      | Maximum frame changes per second              |
| `keypress_duration`       | 10-5000 ms   | 100     | Minimum time a paw stays down; held keys keep it down |
| `idle_frame`              | 0-4          | 0       | Frame shown while idle                        |
| `idle_animation_interval` | 0-3600 s     | 20      | Average time between blinks, ear twitches and yawns while idle; 0 disables |
| `frenzy_threshold`        | 0-100        | 10      | Presses within a second that make the cat sweat and squint; 0 disables |
| `idle_sleep_timeout`      | 0-3600 s     | 0       | Sleep after this long without input; 0 disables |
| `enable_scheduled_sleep`  | 0/1          | 0       | Sleep between `sleep_begin` and `sleep_end`   |
| `sleep_begin`, `sleep_end`| HH:MM        | 00:00   | Daily sleep window; may cross midnight        |
| `enable_debug`            | 0/1          | 0       | Debug logging (never logs keys)               |

### Choosing input devices

Bongo Cat reads every keyboard by default. Add
`input_sources=keyboard,mouse,gamepad` to let mouse buttons and gamepads play
too. Touchpads count as mice, but only physical clicks play a paw, because the
compositor synthesizes tap-to-click and it never reaches the device.

`bongocat --list-devices` lists each input device and marks keyboards, mice
and gamepads. For each one it prints `keyboard_name=` and `keyboard_device=`
lines that you can paste into the configuration to use only those devices.

### Monitors

Without `monitor=`, one cat follows the focused monitor. Bongo Cat gets focus
from the `wlr-foreign-toplevel-management` protocol, or on Niri from its event
stream, which also reports monitors showing an empty workspace. Without focus
information the cat stays where it is, and `follow_active_monitor=0` keeps it
on the first monitor.

`monitor=eDP-1,HDMI-A-1` or `--monitor eDP-1` shows a cat on each named
monitor and waits for any that are disconnected. `bongocat --list-monitors`
lists the names.

A `[monitor:NAME]` section overrides the appearance settings, from
`cat_height` to `cat_impact_color`, for one monitor. `[global]` switches back
to global settings:

```ini
monitor=eDP-1,HDMI-A-1
cat_height=40

[monitor:HDMI-A-1]
cat_height=60
mirror_x=1
```

### Fullscreen

A cat hides while the window most recently focused on its monitor is
fullscreen, even after focus moves to another monitor. Switching that monitor
to an empty workspace shows the cat again. Niri reports where the empty
workspace is; on other compositors, Bongo Cat assumes the switch happened on
the monitor that had focus. A cat on the `overlay` layer, or with
`disable_fullscreen_hide=1`, always stays visible.

### Skins

`skin_dir=~/.config/bongocat/skin` replaces the artwork with SVG files named
like those in [`assets/svg/`](assets/svg/):

- The five poses are required: `bongo-both-up.svg`, `bongo-left-down.svg`,
  `bongo-right-down.svg`, `bongo-both-down.svg` and `bongo-sleeping.svg`.
- Faces, effects and the ear twitch are optional. Missing ones aren't drawn.
- Every file must be the same size as `bongo-both-up.svg` and under 1 MiB.
  Faces and effects are drawn over the pose in the same coordinates.
- White, black, `#f0abab` and `#db3636` follow the color settings.

`bongocat --check-config` validates the skin, and `bongocat --reload` reloads
it. If the skin is broken at startup, the built-in cat is used instead.

### Reloading

With `--watch-config`, saving the file reloads it. This includes editors that
save by replacing the file and symlinks that change targets.
`bongocat --reload` does the same on demand. At startup, invalid lines are
skipped with a warning. Reloads and `--check-config` are strict, so a single
invalid line keeps the running configuration.

## Scripting

Bind emotes and taps to keys, chat commands or anything else that can run a
command:

```bash
bongocat --emote heart    # heart, sparkle, surprise or cheer
bongocat --tap both       # left, right or both
```

While the cat is paused or in scheduled sleep, these commands reply
`ignored: paused` or `ignored: asleep` and still exit successfully, so a
binding never fails.

`--status` prints the cat's state as one JSON object. `--subscribe` prints it
again, one line per change, until the cat stops, which makes it useful for
status bars and stream overlays:

```json
{"pid":123,"hidden":false,"paused":false,"sleeping":false,"input":"connected",
 "devices":2,"config":"/home/me/.config/bongocat/bongocat.conf",
 "monitors":[{"name":"DP-1","visible":true}],"emote":null,"frenzy":false}
```

`config` is `null` when the cat runs on defaults, and `sleeping` covers both
scheduled and idle sleep.

Only one cat runs per user. Control commands reach it through a socket in
`$XDG_RUNTIME_DIR` that only the same user can use. Hidden and paused states
reset when the cat restarts.

## Command line

```
bongocat [OPTIONS]
  -c, --config FILE    Configuration path (searched by default)
  -w, --watch-config   Reload when the configuration changes
  -m, --monitor NAME   Show the cat only on this monitor
  -t, --toggle         Stop the running cat, or start one
  --hide, --show       Hide or show every overlay
  --pause, --resume    Show the idle frame and ignore input, or resume
  --reload             Reload the configuration
  --status             Print the running cat's state as JSON
  --subscribe          Print the state as JSON again on every change
  --emote NAME         Play heart, sparkle, surprise or cheer
  --tap PAW            Tap the left, right or both paws
  --check-config       Strictly validate the configuration
  --list-devices       List input devices and their settings
  --list-monitors      List monitors, sizes and scales
  --doctor             Check configuration, devices and compositor support
  -h, --help           Show help
  -v, --version        Show version
```

The [man page](man/bongocat.1) (`man bongocat`) covers the same ground.

## Troubleshooting

Start with `bongocat --doctor`, which checks the configuration, device access
and compositor support at once.

- **Permission denied on input devices:** add yourself to the `input` group
  as shown in [Install](#install), then log in again.
  `bongocat --list-devices` shows which devices it can't read.
- **The cat ignores the keyboard:** check the device count in
  `bongocat --status`, and that any `keyboard_device` or `keyboard_name`
  matches your keyboard.
- **The cat is on the wrong monitor:** set `monitor=` to a name from
  `bongocat --list-monitors`.
- **The cat stays over fullscreen windows:** use a layer other than `overlay`
  and leave `disable_fullscreen_hide=0`.

## Building and contributing

```bash
make                  # release build: build/bongocat
make debug            # AddressSanitizer and UBSan build
make test             # unit tests
make test-runtime     # tests against a private compositor; needs
                      # wayland-server, wayland-scanner and python3
sudo make install     # PREFIX=/usr/local by default; DESTDIR supported
```

The build honors `CC`, `CFLAGS` and `LDFLAGS`. Read
[ARCHITECTURE.md](ARCHITECTURE.md) for how the pieces fit together and
[CONTRIBUTING.md](CONTRIBUTING.md) before opening a pull request. Changes are
listed in the [changelog](CHANGELOG.md).

## License

[MIT](LICENSE)
