{
  description = "Screenshot+ - powerful yet simple to use screenshot software (based on Flameshot)";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    systems.url = "github:nix-systems/default";
    flake-parts.url = "github:hercules-ci/flake-parts";
    flake-compat.url = "https://flakehub.com/f/edolstra/flake-compat/1.tar.gz";
    treefmt-nix.url = "github:numtide/treefmt-nix";
  };

  outputs =
    inputs@{
      flake-parts,
      systems,
      ...
    }:
    flake-parts.lib.mkFlake { inherit inputs; } {
      systems = import systems;
      imports = [
        inputs.treefmt-nix.flakeModule
      ];

      perSystem =
        {
          pkgs,
          lib,
          ...
        }:
        let
          qtcolorwidgets = pkgs.fetchFromGitLab {
            owner = "mattbas";
            repo = "Qt-Color-Widgets";
            rev = "3.0.0"; # NOTE: CMakeLists.txt pins commit 5d52e907e50dc88cf969b41cea44665ff6c475b1; update rev+hash together
            hash = "sha256-77G1NU7079pvqhQnSTmMdkd2g1R2hoJxn183WcsWq8c=";
          };

          kdsingleapplication = pkgs.fetchFromGitHub {
            owner = "KDAB";
            repo = "KDSingleApplication";
            rev = "v1.2.1";
            hash = pkgs.lib.fakeHash; # TODO: update for KDSingleApplication v1.2.1 (nix build prints the real hash)
          };

          enableWlrSupport = true;

          # Build time
          nativeBuildInputs =
            with pkgs;
            [
              cmake
              qt6.qttools
              qt6.wrapQtAppsHook
              makeBinaryWrapper
            ]
            ++ lib.optionals stdenv.hostPlatform.isDarwin [
              imagemagick
              libicns
            ];

          # Run time
          buildInputs = with pkgs; [
            qt6.qtbase
            qt6.qtsvg
            qt6.qtwayland
            kdePackages.kguiaddons
          ];

          screenshot-plus = pkgs.stdenv.mkDerivation {
            pname = "screenshot-plus";
            version = "1.0.0";

            src = ./.;

            inherit nativeBuildInputs;
            inherit buildInputs;

            cmakeFlags = [
              (lib.cmakeBool "DISABLE_UPDATE_CHECKER" true)
              (lib.cmakeBool "USE_WAYLAND_CLIPBOARD" true)
              "-DFETCHCONTENT_FULLY_DISCONNECTED=ON"
              "-DFETCHCONTENT_SOURCE_DIR_QTCOLORWIDGETS=${qtcolorwidgets}"
              "-DFETCHCONTENT_SOURCE_DIR_KDSINGLEAPPLICATION=${kdsingleapplication}"
            ];

            dontWrapQtApps = true;

            postFixup = ''
              wrapProgram $out/bin/screenshot-plus \
                ${lib.optionalString enableWlrSupport "--prefix PATH : ${lib.makeBinPath [ pkgs.grim ]}"} \
                ''${qtWrapperArgs[@]}
            '';

            meta = {
              description = "Screenshot+ - powerful yet simple to use screenshot software (based on Flameshot)";
              homepage = "https://github.com/paultmhai-cyber/screenshot-plus";
              license = pkgs.lib.licenses.gpl3Plus;
              maintainers = [ ];
              platforms = pkgs.lib.platforms.unix ++ pkgs.lib.platforms.darwin;
              mainProgram = "screenshot-plus";
            };
          };
        in
        {
          packages = {
            default = screenshot-plus;
            inherit screenshot-plus;
          };

          devShells.default = pkgs.mkShell {
            name = "screenshot-plus-dev";

            inputsFrom = [ screenshot-plus ];

            buildInputs = with pkgs; [
              gdb
            ];
          };

          treefmt = {
            programs.nixfmt.enable = pkgs.lib.meta.availableOn pkgs.stdenv.buildPlatform pkgs.nixfmt-rfc-style.compiler;
            programs.nixfmt.package = pkgs.nixfmt-rfc-style;
          };
        };
    };
}
