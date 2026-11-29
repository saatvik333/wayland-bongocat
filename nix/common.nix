# Shared implementation of the NixOS and Home Manager modules.
# `platform` is either "nixos" or "home-manager"; the result is a module.
platform:
{
  lib,
  config,
  pkgs,
  ...
}:
let
  cfg = config.programs.wayland-bongocat;
  types = lib.types;

  # Every setting defaults to null; null settings are not written to the
  # generated config, so the binary's built-in defaults apply.
  setting =
    type: description:
    lib.mkOption {
      type = types.nullOr type;
      default = null;
      inherit description;
    };

  timeType = types.strMatching "([01][0-9]|2[0-3]):[0-5][0-9]";
  colorType = types.strMatching "#?[0-9A-Fa-f]{6}";

  # Options valid both globally and inside `[monitor:NAME]` sections.
  # name = [ configKey type binaryDefault description ]
  appearanceSettings = {
    catHeight = [ "cat_height" (types.ints.between 10 200) "40" "Height of the cat in pixels." ];
    overlayHeight = [ "overlay_height" (types.ints.between 20 300) "50" "Height of the overlay bar in pixels." ];
    overlayOpacity = [ "overlay_opacity" (types.ints.between 0 255) "150" "Overlay background opacity, 0 is transparent." ];
    catXOffset = [ "cat_x_offset" types.int "100" "Horizontal offset of the cat in pixels." ];
    catYOffset = [ "cat_y_offset" types.int "10" "Vertical offset of the cat in pixels." ];
    layer = [ "layer" (types.enum [ "background" "bottom" "top" "overlay" ]) "top" "Layer-shell layer of the overlay." ];
    overlayPosition = [ "overlay_position" (types.enum [ "top" "bottom" ]) "top" "Screen edge the overlay is anchored to." ];
    catAlign = [ "cat_align" (types.enum [ "left" "center" "right" ]) "center" "Horizontal alignment of the cat." ];
    mirrorX = [ "mirror_x" types.bool "false" "Flip the cat horizontally." ];
    mirrorY = [ "mirror_y" types.bool "false" "Flip the cat vertically." ];
    disableFullscreenHide = [ "disable_fullscreen_hide" types.bool "false" "Keep the overlay visible over fullscreen windows." ];
    overlayColor = [ "overlay_color" colorType "#000000" "Overlay background color (#RRGGBB); its opacity is overlayOpacity." ];
    catColor = [ "cat_color" colorType "#ffffff" "Color replacing the cat's white (#RRGGBB)." ];
    catOutlineColor = [ "cat_outline_color" colorType "#000000" "Color replacing the cat's black outline (#RRGGBB)." ];
    catAccentColor = [ "cat_accent_color" colorType "#f0abab" "Color replacing the pink of paw pads and hearts (#RRGGBB)." ];
    catImpactColor = [ "cat_impact_color" colorType "#db3636" "Color replacing the red of impact lines (#RRGGBB)." ];
  };

  # Options valid only globally.
  globalSettings = {
    followActiveMonitor = [ "follow_active_monitor" types.bool "true" "With automatic monitor selection, move the overlay to the focused output." ];
    fps = [ "fps" (types.ints.between 1 120) "60" "Animation frame rate." ];
    keypressDuration = [ "keypress_duration" (types.ints.between 10 5000) "100" "Minimum milliseconds a paw stays down after a press; held keys keep it down." ];
    idleFrame = [ "idle_frame" (types.ints.between 0 4) "0" "Frame shown while idle." ];
    idleAnimationInterval = [ "idle_animation_interval" (types.ints.between 0 3600) "20" "Average seconds between idle animations (blink, ear twitch, yawn), 0 disables them." ];
    frenzyThreshold = [ "frenzy_threshold" (types.ints.between 0 100) "10" "Key presses within one second that make the cat frantic, 0 disables it." ];
    skinDir = [ "skin_dir" types.str "built-in" "Directory of replacement SVG artwork (absolute or ~/)." ];
    inputSources = [ "input_sources" (types.nonEmptyListOf (types.enum [ "keyboard" "mouse" "gamepad" ])) "keyboard" "Devices whose keys and buttons play the paws." ];
    enableHandMapping = [ "enable_hand_mapping" types.bool "true" "Map left/right keyboard halves to the left/right paw." ];
    enableScheduledSleep = [ "enable_scheduled_sleep" types.bool "false" "Sleep between sleepBegin and sleepEnd." ];
    sleepBegin = [ "sleep_begin" timeType "00:00" "Scheduled sleep start time (HH:MM)." ];
    sleepEnd = [ "sleep_end" timeType "00:00" "Scheduled sleep end time (HH:MM)." ];
    idleSleepTimeout = [ "idle_sleep_timeout" (types.ints.between 0 3600) "0" "Seconds without input before the cat sleeps, 0 disables it." ];
    enableDebug = [ "enable_debug" types.bool "false" "Enable debug logging." ];
  };

  mkSettingOptions = lib.mapAttrs (
    _: spec:
    setting (builtins.elemAt spec 1) "${builtins.elemAt spec 3} Unset uses the binary default (${builtins.elemAt spec 2})."
  );

  renderValue =
    value:
    if builtins.isBool value then
      (if value then "1" else "0")
    else if builtins.isList value then
      lib.concatStringsSep "," value
    else
      toString value;

  # Render the non-null entries of `values` as `key=value` lines.
  renderSettings =
    values: lib.mapAttrsToList (key: value: "${key}=${renderValue value}") (lib.filterAttrs (_: v: v != null) values);

  globalLines =
    renderSettings (
      lib.mapAttrs' (name: spec: lib.nameValuePair (builtins.head spec) cfg.${name}) (appearanceSettings // globalSettings)
    )
    ++ lib.optional (cfg.monitor != "") "monitor=${cfg.monitor}"
    ++ map (device: "keyboard_device=${device}") cfg.inputDevices
    ++ map (name: "keyboard_name=${name}") cfg.inputDeviceNames;

  monitorSections = lib.mapAttrsToList (
    name: settings: lib.concatStringsSep "\n" ([ "[monitor:${name}]" ] ++ renderSettings settings)
  ) cfg.monitorSettings;

  configFile = pkgs.writeText "bongocat.conf" (
    lib.concatStringsSep "\n" (
      [ "# Generated by the wayland-bongocat Nix module" ]
      ++ globalLines
      ++ monitorSections
      # Return to the global section so extraConfig is not applied to the last monitor.
      ++ lib.optional (cfg.extraConfig != "") (
        lib.optionalString (cfg.monitorSettings != { }) "[global]\n" + cfg.extraConfig
      )
    )
    + "\n"
  );

  execStart = "${cfg.package}/bin/bongocat --config ${configFile}";

  # Starts bongocat with the config generated by this module.
  execScript = pkgs.writeShellScriptBin "bongocat-exec" "exec ${execStart}";

  description = "Wayland Bongo Cat Overlay";
  sessionTarget = "graphical-session.target";
  serviceConfig = {
    Type = "exec";
    ExecStart = execStart;
    Restart = "on-failure";
    RestartSec = "5s";
  };

  removed =
    name: reason:
    lib.mkRemovedOptionModule [
      "programs"
      "wayland-bongocat"
      name
    ] reason;
in
{
  imports = [
    (removed "enableAntialiasing" "It had no effect.")
    (removed "hotplugScanInterval" "Input hotplug is detected instantly via inotify.")
    (removed "testAnimationDuration" "Replaced by idleAnimationInterval.")
    (removed "testAnimationInterval" "Replaced by idleAnimationInterval.")
  ];

  options.programs.wayland-bongocat = mkSettingOptions (appearanceSettings // globalSettings) // {
    enable = lib.mkEnableOption "the wayland-bongocat overlay";

    autostart = lib.mkOption {
      type = types.bool;
      default = false;
      example = true;
      description = "Start bongocat on login through a systemd user service bound to graphical-session.target.";
    };

    package = lib.mkOption {
      type = types.package;
      default = pkgs.callPackage ./default.nix { };
      defaultText = lib.literalMD "the package built from this repository";
      description = "The wayland-bongocat package to use.";
    };

    monitor = lib.mkOption {
      type = types.str;
      default = "";
      example = "eDP-1,HDMI-A-1";
      description = "Comma-separated output names to show the cat on. Empty selects the output automatically (see followActiveMonitor).";
    };

    inputDevices = lib.mkOption {
      type = types.listOf types.str;
      default = [ ];
      example = [ "/dev/input/by-id/usb-Example_Keyboard-event-kbd" ];
      description = "Explicit input device paths (must start with /dev/input/; by-id and by-path aliases work). With no devices and no names, every accessible device of the inputSources kinds is used. Run `bongocat --list-devices` to see candidates.";
    };

    inputDeviceNames = lib.mkOption {
      type = types.listOf types.str;
      default = [ ];
      example = [ "KW75 Keyboard" ];
      description = "Input device name substrings to match. `bongocat --list-devices` prints a suggested value.";
    };

    monitorSettings = lib.mkOption {
      type = types.attrsOf (
        types.submodule {
          options = lib.mapAttrs' (
            _: spec: lib.nameValuePair (builtins.head spec) (setting (builtins.elemAt spec 1) "${builtins.elemAt spec 3} Unset inherits the global value.")
          ) appearanceSettings;
        }
      );
      default = { };
      example = {
        "HDMI-A-1" = {
          cat_height = 60;
          mirror_x = true;
        };
      };
      description = "Per-output appearance overrides, keyed by output name and using snake_case config keys. Overrides do not select outputs; use `monitor` for that.";
    };

    extraConfig = lib.mkOption {
      type = types.str;
      default = "";
      description = "Extra lines appended to the global section of bongocat.conf.";
    };
  };

  config = lib.mkIf cfg.enable (
    if platform == "nixos" then
      {
        environment.systemPackages = [
          cfg.package
          execScript
        ];
        systemd.user.services.wayland-bongocat = lib.mkIf cfg.autostart {
          inherit description serviceConfig;
          wantedBy = [ sessionTarget ];
          partOf = [ sessionTarget ];
          after = [ sessionTarget ];
        };
      }
    else
      {
        home.packages = [
          cfg.package
          execScript
        ];
        systemd.user.services.wayland-bongocat = lib.mkIf cfg.autostart {
          Unit = {
            Description = description;
            PartOf = [ sessionTarget ];
            After = [ sessionTarget ];
          };
          Install.WantedBy = [ sessionTarget ];
          Service = serviceConfig;
        };
      }
  );
}
