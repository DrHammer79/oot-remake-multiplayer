{
  # NixOS: `nix run github:daurosk/oot-remake-multiplayer` in the unzipped Linux kit's folder starts that kit
  # (docs/setup-linux.md, "NixOS"). The kit's scripts stay the one install path: this flake only gives them the common
  # Linux they expect (/lib64/ld-linux-x86-64.so.2, /usr/lib, their programs). It downloads nothing of the kit, of
  # Longshot or of the game, holds none of their hashes, and puts no game file in /nix/store: the kit does all of that in
  # its own folder, as on any Linux. Nothing here changes with a release.
  description = "Runs the Squadala! Linux kit on NixOS";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-26.11";

  outputs =
    { self, nixpkgs }:
    let
      system = "x86_64-linux";
      pkgs = nixpkgs.legacyPackages.${system};
      inherit (pkgs) lib;

      # The programs the kit's scripts call: "<program> <nixpkgs attribute>" a line ("-": only the player's own).
      # tools/release/tests/nix_programs_test.sh compares the list with the scripts.
      programs =
        let
          words = line: lib.filter (w: w != "") (lib.splitString " " line);
          rows = map words (lib.splitString "\n" (builtins.readFile ./tools/release/linux-programs.txt));
          attrs = map (row: lib.elemAt row 1) (lib.filter (row: row != [ ] && lib.head row != "#") rows);
        in
        map (attr: pkgs.${attr}) (lib.unique (lib.filter (attr: attr != "-" && attr != "python3") attrs));

      # What the downloaded programs and the built game load at run time. The graphics driver itself is the system's
      # (/run/opengl-driver, which buildFHSEnv puts on the library and Vulkan driver paths).
      libraries = with pkgs; [
        zlib
        vulkan-loader
        libglvnd
        libgbm
        libdrm
        libx11
        libxcb
        libxcursor
        libxext
        libxfixes
        libxi
        libxinerama
        libxrandr
        libxrender
        libxscrnsaver
        libxkbcommon
        wayland
        libdecor
        dbus
        udev
        alsa-lib
        libpulseaudio
        pipewire
        fontconfig
        freetype
      ];

      # What the kit's menu entries start with, so that they too run in here (scripts/start.sh kit_menu_entry). Written
      # as a desktop entry's Exec= takes it. A value the player has set already stays.
      launchPrefix = ''nix --extra-experimental-features "nix-command flakes" run "github:daurosk/oot-remake-multiplayer#squadala-env" --'';

      squadala-env = pkgs.buildFHSEnv {
        name = "squadala-env";
        targetPkgs =
          _:
          programs
          ++ libraries
          # zstandard: the puppet pack; numpy: Character Select's voices
          ++ [ (pkgs.python3.withPackages (p: [ p.zstandard p.numpy ])) ];
        profile = ''
          if [ -z "''${SQUADALA_LAUNCH_PREFIX-}" ]; then
            export SQUADALA_LAUNCH_PREFIX=${lib.escapeShellArg launchPrefix}
          fi
        '';
        # squadala-env COMMAND ARGS...: runs it inside; alone: a shell inside.
        runScript = pkgs.writeShellScript "squadala-env-run" ''
          [ "$#" -gt 0 ] || set -- bash
          exec "$@"
        '';
        meta.description = "A common Linux environment for the Squadala! Linux kit";
      };

      # The kit's own start file, from the current folder or $SQUADALA_KIT, with every argument passed on.
      start =
        file: description:
        let
          script = pkgs.writeShellScript "squadala-start" ''
            kit=''${SQUADALA_KIT:-$PWD}
            if [ ! -f "$kit/${file}" ]; then
              echo "There is no Squadala kit in $kit (no ${file}). Unzip the Linux zip of the latest release (https://github.com/daurosk/oot-remake-multiplayer/releases/latest) to a folder of your own and run this in that folder, or set SQUADALA_KIT to it." >&2
              exit 1
            fi
            exec ${lib.getExe squadala-env} bash "$kit/${file}" "$@"
          '';
        in
        {
          type = "app";
          program = "${script}";
          meta = { inherit description; };
        };
    in
    {
      packages.${system} = {
        inherit squadala-env;
        default = squadala-env;
      };
      apps.${system} = {
        default = start "start-squadala.sh" "Start the Squadala! Linux kit in this folder";
        local-coop = start "start-squadala-local-coop.sh" "Start the kit's local co-op (2 to 4 players on one PC)";
      };
    };
}
