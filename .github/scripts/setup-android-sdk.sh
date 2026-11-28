#!/usr/bin/env bash
# Install the Android SDK packages the APK build needs and the newest stable NDK of the given major version
# uses the runner's preinstalled SDK when it has sdkmanager, otherwise installs the command-line tools into ~/android-sdk
# exports ANDROID_HOME, ANDROID_SDK_ROOT and ANDROID_NDK through $GITHUB_ENV
#
# Usage: setup-android-sdk.sh <ndk major version> <sdk package>...
set -euo pipefail

NDK_MAJOR="$1"
shift

CMDLINE_TOOLS_ZIP="commandlinetools-linux-11076708_latest.zip"

find_sdkmanager() {
    local sdk="$1" candidate
    for candidate in "$sdk"/cmdline-tools/latest/bin/sdkmanager "$sdk"/cmdline-tools/*/bin/sdkmanager; do
        if [[ -x "$candidate" ]]; then
            echo "$candidate"
            return 0
        fi
    done
    return 1
}

SDK="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}"
SDKMANAGER=""
if [[ -n "$SDK" && -d "$SDK" ]]; then
    SDKMANAGER="$(find_sdkmanager "$SDK" || true)"
fi

if [[ -z "$SDKMANAGER" ]]; then
    SDK="$HOME/android-sdk"
    echo "No preinstalled Android SDK with sdkmanager, installing the command-line tools into $SDK"
    mkdir -p "$SDK/cmdline-tools"
    TMP="$(mktemp -d)"
    curl -fsSL -o "$TMP/tools.zip" "https://dl.google.com/android/repository/$CMDLINE_TOOLS_ZIP"
    unzip -q "$TMP/tools.zip" -d "$TMP"
    rm -rf "$SDK/cmdline-tools/latest"
    mv "$TMP/cmdline-tools" "$SDK/cmdline-tools/latest"
    rm -rf "$TMP"
    SDKMANAGER="$SDK/cmdline-tools/latest/bin/sdkmanager"
fi

echo "Android SDK: $SDK"
echo "sdkmanager:  $SDKMANAGER"
"$SDKMANAGER" --version

# sdkmanager asks once per license, yes answers all of them
yes | "$SDKMANAGER" --sdk_root="$SDK" --licenses >/dev/null || true

# newest stable ndk;<major>.x.y, betas look like ndk;30.0.123-beta1 and are skipped
NDK_PACKAGE="$("$SDKMANAGER" --sdk_root="$SDK" --list 2>/dev/null \
    | awk '{print $1}' \
    | grep -E "^ndk;${NDK_MAJOR}\.[0-9]+\.[0-9]+$" \
    | sort -V -u \
    | tail -n 1 || true)"

if [[ -z "$NDK_PACKAGE" ]]; then
    echo "::error::No stable NDK r${NDK_MAJOR} in sdkmanager --list"
    exit 1
fi

echo "Installing: $NDK_PACKAGE $*"
"$SDKMANAGER" --sdk_root="$SDK" --install "$NDK_PACKAGE" "$@" | grep -vE '^\[=*\s*\]|^\s*$' || true

for pkg in "$NDK_PACKAGE" "$@"; do
    dir="$SDK/${pkg//;//}"
    if [[ ! -d "$dir" ]]; then
        echo "::error::Android SDK package '$pkg' was not installed ($dir missing)"
        exit 1
    fi
done

NDK="$SDK/${NDK_PACKAGE//;//}"
echo "NDK: $NDK"
"$NDK"/toolchains/llvm/prebuilt/linux-x86_64/bin/clang++ --version

if [[ -n "${GITHUB_ENV:-}" ]]; then
    echo "ANDROID_HOME=$SDK" >>"$GITHUB_ENV"
    echo "ANDROID_SDK_ROOT=$SDK" >>"$GITHUB_ENV"
    echo "ANDROID_NDK=$NDK" >>"$GITHUB_ENV"
fi
