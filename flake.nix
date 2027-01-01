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
        androidSupported = builtins.elem system [
          "x86_64-linux"
          "aarch64-linux"
          "aarch64-darwin"
        ];
        pkgs = import nixpkgs {
          inherit system;
          config = {
            allowUnfree = true;
            android_sdk.accept_license = true;
          };
        };
        ndkVersion = "29.0.14206865";
        android = if androidSupported then pkgs.androidenv.composeAndroidPackages {
          platformVersions = [ "35" ];
          buildToolsVersions = [ "35.0.0" ];
          includeCmake = false;
          includeEmulator = false;
          includeSources = false;
          includeSystemImages = false;
          includeNDK = true;
          ndkVersions = [ ndkVersion ];
          abiVersions = [ "arm64-v8a" "x86_64" ];
        } else null;
        androidSdk = if androidSupported then "${android.androidsdk}/libexec/android-sdk" else null;
        androidNdk = if androidSupported then "${androidSdk}/ndk/${ndkVersion}" else null;
        nativeBuildInputs = [ ];
        buildInputs = with pkgs; [
          cmake
          ninja
        ];
        desktopPackages = with pkgs; [
          llvmPackages_22.clang-tools
          lldb
          cppcheck
          sdl3
        ] ++ buildInputs ++ nativeBuildInputs
          ++ pkgs.lib.optionals pkgs.stdenv.hostPlatform.isLinux [ valgrind-light ]
          ++ pkgs.lib.optionals pkgs.stdenv.hostPlatform.isDarwin [ create-dmg ];
        mkClangShell = pkgs.mkShell.override { stdenv = pkgs.llvmPackages_22.libcxxStdenv; };
      in
      {
        devShells.desktop = mkClangShell {
          packages = desktopPackages;
        };
        devShells.default = mkClangShell ({
          packages =
            desktopPackages
            ++ pkgs.lib.optionals androidSupported [
              android.androidsdk pkgs.jdk17 pkgs.gradle pkgs.git pkgs.android-tools pkgs.findutils
            ];
        } // pkgs.lib.optionalAttrs androidSupported {
          ANDROID_HOME = androidSdk;
          ANDROID_SDK_ROOT = androidSdk;
          ANDROID_NDK_HOME = androidNdk;
          ANDROID_NDK_ROOT = androidNdk;
          JAVA_HOME = "${pkgs.jdk17}";
          SDL3_SOURCE_DIR = "${pkgs.sdl3.src}";
          shellHook = ''
            ndk_toolchain_bin="$(find "$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt" \
              -mindepth 2 -maxdepth 2 -type d -name bin -print -quit)"
            if [ -n "$ndk_toolchain_bin" ]; then
              export PATH="$PATH:$ndk_toolchain_bin"
            else
              echo "warning: unable to locate Android NDK LLVM toolchain" >&2
            fi
            export PATH="$PATH:$ANDROID_SDK_ROOT/platform-tools:$ANDROID_SDK_ROOT/build-tools/35.0.0"
          '';
        });
      }
    );
}
