# Changelog

All notable changes to this project will be documented in this file.

## [Unreleased]

### Fixed

- **Config created after startup** - A cat started without a configuration
  now picks one up once it is created: `--watch-config` watches where it
  belongs (`$XDG_CONFIG_HOME/bongocat/bongocat.conf`, else
  `~/.config/bongocat/bongocat.conf`), and `--reload` looks for it again.
  Before, both kept the defaults until a restart.

## [2.2.0] - 2026-11-29

### Added

- **Colors** - `overlay_color` sets the bar color, and `cat_color`,
  `cat_outline_color`, `cat_accent_color` and `cat_impact_color` recolor the
  cat; all are allowed in `[monitor:NAME]` sections.
- **Skins** - `skin_dir` loads replacement SVG artwork. The five poses are
  required, other artwork is optional; `--check-config` validates it and
  `--reload` re-reads it.
- **Mouse and gamepad paws** - `input_sources=keyboard,mouse,gamepad` lets
  mouse buttons and gamepads play the paws; `--list-devices` marks keyboards,
  mice and gamepads.
- **Idle life** - The idle cat blinks, twitches an ear or yawns about every
  `idle_animation_interval` seconds (default 20).
- **Typing frenzy** - At `frenzy_threshold` presses within a second (default
  10) the cat squints and sweats.
- **Emotes and taps** - `bongocat --emote heart|sparkle|surprise|cheer` and
  `bongocat --tap left|right|both` play on the running cat.
- **Live status** - `bongocat --subscribe` prints the state as one JSON line
  per change.

### Changed

- **Held keys keep the paw down** - `keypress_duration` is now the minimum
  time a paw stays down; it stays down while a key on its side is held.
- **JSON status** - `bongocat --status` prints a JSON object instead of the
  `running pid=...` line; scripts parsing the old line must switch.

### Removed

- `test_animation_interval` and `test_animation_duration`, replaced by idle
  animations. Old configurations still load with a warning.

## [2.1.1] - 2026-10-26

### Added

- **Follow the focused monitor** - Without `monitor=`, the cat moves to the
  monitor of the focused window (`follow_active_monitor=1`, the new default).
  On Niri it also follows focus to monitors showing an empty workspace.
- **Instant keyboard hotplug** - The input helper watches `/dev/input` and
  attaches keyboards as soon as they appear, instead of rescanning on a timer.
- `--list-devices` prints `keyboard_name=` and `keyboard_device=` lines for
  each keyboard, replacing the `bongocat-find-devices` script.

### Fixed

- **Fullscreen on multiple monitors** - A fullscreen window keeps its monitor
  covered while focus is on another monitor, and focusing an empty workspace
  uncovers it.
- **Configuration** - Files with Windows line endings load; keys below a
  mistyped section header no longer change the previous section; per-monitor
  settings no longer repeat warnings at runtime; a value containing `#` is
  kept unless the `#` follows whitespace.
- `--check-config` and `--doctor` report missing configuration files as using
  defaults instead of invalid, and `--list-devices` works on setgid installs.
- A second instance reports that bongocat is already running, and `--toggle`
  waits for a stopping instance instead of failing.
- An output whose overlay the compositor closes or cannot allocate no longer
  stops the program or recreates surfaces in a loop.
- With `enable_hand_mapping=0`, every monitor shows the same random paw.

### Changed

- **Lower idle cost** - The renderer only handles the source that woke it,
  redraws only the cat's area, stops drawing while hidden, and wakes for
  scheduled sleep only at its start and end. The helper has no timers.
- The Hyprland `hyprctl` fallback is removed; fullscreen detection uses
  wlr-foreign-toplevel-management, which Hyprland supports.
- `enable_antialiasing` and `hotplug_scan_interval` are obsolete and ignored
  with a warning. The undocumented `keyboard_devices` alias is removed.
- The build honors `CC`, `CFLAGS`, `LDFLAGS` and `PREFIX`; `make install` no
  longer installs `bongocat-find-devices`. The `memcheck`, `tsan`, `profile`,
  `release-local` and `embed-assets` targets are removed; artwork is embedded
  straight from `assets/svg/`.
- Nix options default to the program's defaults, add `followActiveMonitor`,
  and remove `enableAntialiasing` and `hotplugScanInterval`.

## [2.1.0] - 2026-10-17

### Fixed

- **Disconnected input CPU loop** - Remove devices reporting poll hangup,
  error, or invalid-descriptor events instead of repeatedly polling them.
  This fixes a full-core CPU spike when input devices disappear, including
  across sleep/resume or device reconnection. Regression tests cover all
  three terminal events and verify that the next poll can wait normally.
- **Input privacy and privileges** - Stop logging keycodes, restrict input
  access to the helper, and drop inherited setgid privilege in the renderer.
- **Display lifecycle** - Handle output disconnect/reconnect, scale and
  resolution changes, delayed buffer releases, and Wayland queue pressure.
- **Reload reliability** - Watch atomic config replacements and preserve the
  working configuration when a reload is invalid, missing, or unreadable.
- **Rendering and fullscreen** - Correct buffer lifetime, checked geometry,
  multi-output fullscreen tracking, and NanoSVG allocation/geometry errors.

### Added

- Runtime `--hide`, `--show`, `--pause`, `--resume`, `--reload`, and `--status`
  controls over a same-user authenticated Unix socket.
- `--check-config`, `--list-devices`, `--list-monitors`, and `--doctor`
  diagnostics.
- Per-monitor appearance sections with `[monitor:NAME]` and `[global]`,
  including Nix `monitorSettings` and `disableFullscreenHide` options.
- Unit, sanitizer, and isolated Wayland compositor regression coverage.

### Changed

- All overlays share one Wayland event loop and one supervised input helper.
  Idle rendering waits for meaningful events instead of periodic redraws.
- Monitor selection can change on reload without restarting the process;
  missing named outputs wait for reconnection.
- Empty input selectors automatically discover accessible keyboards. Stable
  by-id/by-path aliases are supported and deduplicated; explicit selectors
  never fall back to unrelated devices. No permissions are granted automatically.
- Existing flat configs remain supported. Reloads and `--check-config` are
  strict; startup remains tolerant with warnings. Nix's default input device
  list is now empty instead of a hard-coded event path.

## [2.0.2] - 2026-07-13

### Fixed

- **Fullscreen focus tracking** - The cat becomes visible again after leaving a
  fullscreen window for another window or workspace.

## [2.0.1] - 2026-07-13

### Fixed

- **Concurrent paw animation** - Pressing keys on both sides of the keyboard now
  moves both paws at once (the `both-down` frame). Previously only the
  last-pressed key's paw animated. Per-paw deadlines preserve both input events.
  Fixes #78.
- **HiDPI output placement** - Logical output dimensions, fractional scales,
  transformed outputs, and negative offsets now place overlays correctly. Fixes #75.
- **Layer and hot reload safety** - All layer-shell layers can be configured and
  reloaded safely. Fixes #76.
- **Input and process lifecycle** - Input monitoring restarts after relevant
  configuration changes; child process groups now stop reliably.

### Changed

- **Configuration validation** - Invalid time, boolean, and integer values are
  rejected before they reach runtime.

## [2.0.0] - 2026-04-05

### Breaking Changes

- **PNG → SVG asset migration** - All cat assets are now SVG, rendered via nanosvg. The new artwork has a different aspect ratio (500x277 vs the old 864x360 PNGs, ~1.8:1 vs ~2.4:1). **Users must re-tune their config values** — at the same `cat_height`, the cat will appear narrower than before. Recommended starting point: `cat_height=110`, `overlay_height=120`.
- **`enable_antialiasing`** is now a deprecated no-op. SVG rendering always produces anti-aliased output. The option is accepted but ignored.

### Added

- **SVG Rendering** - Pixel-perfect rendering at any size via nanosvg. No more scaling artifacts or blurry edges.
- **Sleeping Animation** - 5th animation frame. `idle_sleep_timeout` now shows a sleeping cat instead of hiding the overlay.
- **Fast Input Retry** - Input child retries device scanning every 5 seconds until devices are found, then switches to the configured `hotplug_scan_interval`. Fixes #69.

### Changed

- **Default `hotplug_scan_interval`** reduced from 300s to 30s for faster device detection after boot.
- **Build system** - Generated Wayland protocol files are now committed to git. Building from source no longer requires `wayland-scanner` or `wayland-protocols`. Use `make protocols` to regenerate after updating XML sources. `make clean` no longer removes protocol files; use `make distclean` for that.
- **Nix derivation** - Dropped `wayland-scanner` and `wayland-protocols` build dependencies since protocol bindings are pre-generated.

### Fixed

- **Hot-reload crash** (#71) - Changing `overlay_height`, `overlay_position`, or `layer` while running with `-w` no longer crashes. Uses wlr-layer-shell double-buffered properties instead of destroying/recreating surfaces.
- **Build failure** (#73) - Required protocol bindings are committed to git,
  eliminating build-time `wayland-scanner` dependencies.
- **KWin fullscreen detection** (#28) - Relaxed the global fullscreen fallback for compositors (KDE/KWin) that don't send per-toplevel output events. Overlay now auto-hides during fullscreen on KDE.
- **Missing protocol error** (#70) - Error message now names the specific missing protocol instead of a generic failure.
- **SVG edge artifacts** - Premultiplied alpha compositing for correct Wayland ARGB8888 rendering, eliminating dark fringe on anti-aliased edges.

---

## [1.4.0] - 2026-02-14

### Added

- **Multi-monitor CSV** - `monitor` now accepts comma-separated output names; parent process launches dedicated children via `--multi-monitor-child` and CLI docs reflect new flow.
- **Safe hot reload hook** - Config watcher now only signals reloads, the actual reload runs from a Wayland tick callback so Wayland structures stay main-thread bound.

### Changed

- **Config model** - `config_t` now stores per-config device/output arrays, inline comments are stripped, and `monitor` parsing loads multiple names with fallback to automatic output; keyboards hotplug state is rebuilt cleanly on reload.
- **Wayland rendering** - Draw path takes `anim_lock`, surface recreation checks the applied layer/output/size snapshots, and buffer recreation is serialized to avoid tearing/races when configs change.
- **Documentation & packaging** - README/`bongocat.conf.example` demonstrate comma-separated monitors, Makefile installs now ship the example config, and CLI help/version text was refreshed for v1.4.0.

### Fixed

- **Dangling pointers on reload** - `g_config` swap, input device lists, and watcher cleanup now occur only after new config is validated so the old config isn’t left referencing freed memory.
- **Config watcher and animation races** - Atomic flags and mutex coverage were tightened, `config_reload_callback` no longer touches Wayland structures directly, and animation draw/update now handle surface recreation safely.
- **Input hotplug robustness** - Path truncation is guarded, static device comparisons check nulls, and signal handlers close cleanly when the child early-exits.

---

## [1.3.2] - 2025-12-07

### Fixed

- **Monitor Reconnection** - Overlay now survives monitor disconnect/reconnect (fixes #15)
- **Dynamic Overlay Resize** - Changing `overlay_height` via config reload no longer crashes
- **Ghost Process Prevention** - Added SIGQUIT/SIGHUP handlers and parent liveness check in child

### Improved

- **Performance Optimizations**
  - Fast buffer clearing using memset (~4x faster)
  - Skip unchanged frames when idle (~95% fewer redraws)
  - Hoisted loop invariants in image scaling
- **Thread Safety** - Mutex protection during buffer recreation
- **Memory Usage** - Reduced from ~20MB to ~8MB RAM

---

## [1.3.1] - 2025-12-06

### Added

- **Keyboard Hand Mapping** - Left half of keyboard triggers left cat hand, right half triggers right hand
- New config option `enable_hand_mapping=1` (enabled by default)
- Hand mapping respects `mirror_x` - hands flip when cat is mirrored

### Changed

- `enable_hand_mapping` default is now `1` (enabled)
- NixOS module `enableHandMapping` default is now `true`

---

## [1.3.0] - 2025-12-06

### Added

- **Improved Anti-Aliasing** - Box filter for downscaling + proper alpha blending for smooth edges at any size
- **Interactive Keyboard Detection** - New `--interactive` mode in `bongocat-find-devices` listens for actual key presses
- **Hot-Reload Device Changes** - Changing keyboard devices in config now works without restart
- **C23 Modern Codebase** - RAII macros, `[[nodiscard]]` attributes, guard clauses throughout

### Fixed

- **Hot-Reload Bug** - Keyboard device path changes now properly trigger input restart
- **Memory Leaks** - Fixed realloc leaks in config parsing
- **Thread Safety** - Atomic operations for shared state between threads
- **Use-After-Free** - Fixed crash in config reload callback
- **Fullscreen Detection** - Now correctly tracks active window per workspace

### Improved

- **README** - Streamlined documentation with minimal config example
- **Script Reliability** - Device detection script distinguishes actual keyboards from power buttons/hotkeys
- **Code Quality** - Organized headers, consistent naming, comprehensive error handling

## [1.2.5] - 2025-08-26

### Added

- **Enhanced Configuration System** - New config variables for fine-tuning appearance and behavior
- **Sleep Mode** - Scheduled or idle-based sleep mode with customizable timing

### Fixed

- **Fixed Positioning** - Fine-tune position, defaults to center

### Improved

- **Default Values** - Refined default configuration values for better out-of-box experience

## [1.2.4] - 2025-08-08

### Added

- **Multi-Monitor Support** - Choose which monitor to display bongocat on using the `monitor` configuration option
- **Monitor Detection** - Automatic detection of available monitors with fallback to first monitor if specified monitor not found
- **XDG Output Protocol** - Proper Wayland protocol implementation for monitor identification

### Fixed

- **Memory Leaks** - Fixed memory leak in monitor configuration cleanup
- **Process Cleanup** - Resolved child process cleanup warnings during shutdown
- **Segmentation Fault** - Fixed crash during application exit related to Wayland resource cleanup

### Improved

- **Error Handling** - Better error messages when specified monitor is not found
- **Resource Management** - Improved cleanup order for Wayland resources
- **Logging** - Enhanced debug logging for monitor detection and selection

## [1.2.3] - 2025-08-02

### Added

- **Smart Fullscreen Detection** - Automatically hides overlay during fullscreen applications for a cleaner experience
- **Enhanced Artwork** - Custom-drawn bongocat image files by [@Shreyabardia](https://github.com/Shreyabardia)
- **Modular Architecture** - Reorganized codebase into logical modules for better maintainability

### Improved

- **Signal Handling** - Fixed duplicate log messages during shutdown
- **Code Organization** - Separated concerns into core, graphics, platform, config, and utils modules
- **Build System** - Updated to support new modular structure

## [1.2.2] - Previous Release

### Added

- Automatic screen detection for all sizes and orientations
- Enhanced performance optimizations

## [1.2.1] - Previous Release

### Added

- Configuration hot-reload system
- Dynamic device detection

## [1.2.0] - Previous Release

### Added

- Hot-reload configuration support
- Dynamic Bluetooth/USB keyboard detection
- Performance optimizations with adaptive monitoring
- Batch processing for improved efficiency

## [1.1.x] - Previous Releases

### Added

- Multi-device support
- Embedded assets
- Cross-platform compatibility (x86_64 and ARM64)
- Basic configuration
