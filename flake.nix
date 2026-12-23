{
  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    flake-utils.url = "github:numtide/flake-utils";
  };

  outputs =
    {
      self,
      nixpkgs,
      flake-utils,
    }:
    flake-utils.lib.eachDefaultSystem (
      system:
      let
        pkgs = import nixpkgs { inherit system; };
        nativeBuildInputs = [ ];
        buildInputs = with pkgs; [
          cmake
          ninja
        ];
      in
      {
        devShells.default = pkgs.mkShell.override { stdenv = pkgs.llvmPackages_22.libcxxStdenv; } {
          packages =
            with pkgs;
            [
              llvmPackages_22.clang-tools
              lldb
              cppcheck
              sdl3
            ]
            ++ buildInputs
            ++ nativeBuildInputs
            ++ pkgs.lib.optionals pkgs.stdenv.isLinux (
              with pkgs;
              [
                valgrind-light
              ]
            );
        };
      }
    );
}
