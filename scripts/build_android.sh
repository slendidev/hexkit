#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
mode=debug
abi=arm64-v8a
for arg in "$@"; do
    case "$arg" in
        debug|release) mode=$arg ;;
        arm64|arm64-v8a) abi=arm64-v8a ;;
        x86_64) abi=x86_64 ;;
        *) echo "Usage: $0 [debug|release] [arm64|x86_64]" >&2; exit 2 ;;
    esac
done
: "${ANDROID_HOME:?Set ANDROID_HOME to the Android SDK}"
: "${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to an NDK with C++26 and module scanning support}"
: "${SDL3_SOURCE_DIR:?Set SDL3_SOURCE_DIR to an SDL3 source checkout}"
export SDL3_SOURCE_DIR=$(cd "$SDL3_SOURCE_DIR" && pwd)
export HEXKIT_ABI=$abi
build="$root/build-android/$abi/$mode"
export HEXKIT_JNI_DIR="$build/jni"
case "$mode" in debug) config=Debug; task=assembleDebug;; release) config=Release; task=assembleRelease;; esac
if [[ "$mode" == release ]]; then
    : "${HEXKIT_VERSION_NAME:?Set HEXKIT_VERSION_NAME to YY.M.I}"
    : "${HEXKIT_KEYSTORE:?Set HEXKIT_KEYSTORE to the release keystore}"
    : "${HEXKIT_KEYSTORE_PASSWORD:?Set HEXKIT_KEYSTORE_PASSWORD}"
    : "${HEXKIT_KEY_ALIAS:?Set HEXKIT_KEY_ALIAS}"
    : "${HEXKIT_KEY_PASSWORD:?Set HEXKIT_KEY_PASSWORD}"
    if [[ ! "$HEXKIT_VERSION_NAME" =~ ^([0-9][0-9])\.([1-9]|1[0-2])\.([1-9][0-9]?)$ ]]; then
        echo "Version must have the form YY.M.I" >&2
        exit 2
    fi
    year=$((10#${BASH_REMATCH[1]}))
    month=$((10#${BASH_REMATCH[2]}))
    iteration=$((10#${BASH_REMATCH[3]}))
    if (( month < 1 || month > 12 || iteration < 1 )); then
        echo "Version must have a valid month and an iteration starting at 1" >&2
        exit 2
    fi
    export HEXKIT_VERSION_CODE=$((year * 1200 + month * 100 + iteration))
fi
cmake -S "$root" -B "$build" -G Ninja \
    -DPLATFORM=Android -DCMAKE_BUILD_TYPE="$config" \
    -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-30 -DANDROID_STL=c++_shared \
    -DSDL3_SOURCE_DIR="$SDL3_SOURCE_DIR" -DCMAKE_LIBRARY_OUTPUT_DIRECTORY="$HEXKIT_JNI_DIR/$abi"
cmake --build "$build" --target main SDL3-shared
runtime=$(find "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt" -path "*/sysroot/usr/lib/$(case "$abi" in arm64-v8a) echo aarch64-linux-android;; *) echo x86_64-linux-android;; esac)/libc++_shared.so" -print -quit)
rm -f "$HEXKIT_JNI_DIR/$abi/libc++_shared.so"
install -m 755 "$runtime" "$HEXKIT_JNI_DIR/$abi/libc++_shared.so"
gradle -p "$root/platform/Android" "$task"
