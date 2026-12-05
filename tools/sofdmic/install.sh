#!/bin/bash
# Install or uninstall IntelSOFDMIC (v0.3.1) — Intel cAVS 2.5 SOF IPC4 DMIC driver
# with RNNoise v0.1.1 neural noise suppression and native AppleHDA built-in mic ('imic') localization.
#
# Usage:
#   sudo ./tools/sofdmic/install.sh            # install (uses prebuilt kext or local build/Release)
#   sudo ./tools/sofdmic/install.sh uninstall  # remove kext, CLI, firmware, LaunchDaemon & AuxKC entry
set -euo pipefail

[ "$(id -u)" = 0 ] || { echo "Please run with sudo: sudo $0 $*" >&2; exit 1; }

DIR="$(cd "$(dirname "$0")" && pwd)"
KEXT_DST="/Library/Extensions/IntelSOFDMIC.kext"
CLI_DST="/usr/local/bin/sofdmic-ctl"
FW_DST="/Library/Application Support/IntelSOFDMIC"
PLIST_DST="/Library/LaunchDaemons/com.lggram.sofdmic.plist"
LABEL="com.lggram.sofdmic"

if [ "${1:-}" = "uninstall" ]; then
    echo "Uninstalling IntelSOFDMIC..."
    launchctl bootout "system/$LABEL" 2>/dev/null || true
    rm -f "$PLIST_DST" "$CLI_DST"
    rm -rf "$FW_DST" "$KEXT_DST"
    echo "Rebuilding AuxiliaryKernelExtensions.kc..."
    kmutil create -z --arch x86_64 --allow-missing-kdk 2>/dev/null || \
        kmutil load -z 2>/dev/null || true
    echo "Uninstalled IntelSOFDMIC. Reboot to complete removal."
    exit 0
fi

# Pick newly built kext if present, otherwise use the verified prebuilt v0.3.1 kext
if [ -d "$DIR/build/Release/IntelSOFDMIC.kext" ]; then
    KEXT_SRC="$DIR/build/Release/IntelSOFDMIC.kext"
elif [ -d "$DIR/prebuilt/IntelSOFDMIC.kext" ]; then
    KEXT_SRC="$DIR/prebuilt/IntelSOFDMIC.kext"
else
    echo "Error: IntelSOFDMIC.kext not found in build/Release/ or prebuilt/." >&2
    exit 1
fi

command -v xcrun >/dev/null 2>&1 || {
    echo "Error: Xcode Command Line Tools required (run: xcode-select --install)" >&2
    exit 1
}

echo "1/5 Building sofdmic-ctl..."
TMP_CLI="$(mktemp -t sofdmic-ctl)"
trap 'rm -f "$TMP_CLI"' EXIT
xcrun clang++ -arch x86_64 -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter \
    "$DIR/tools/sofdmic_ctl.cpp" -framework IOKit -framework CoreFoundation -lm -o "$TMP_CLI"
mkdir -p /usr/local/bin
install -m 755 -o root -g wheel "$TMP_CLI" "$CLI_DST"

echo "2/5 Installing Intel SOF IPC4 firmware & LG gram NHLT table..."
mkdir -p "$FW_DST"
install -m 644 -o root -g admin "$DIR/firmware/sof-rpl.ri" "$FW_DST/sof-rpl.ri"
install -m 644 -o root -g admin "$DIR/firmware/NHLT-1.aml" "$FW_DST/NHLT-1.aml"

echo "3/5 Installing IntelSOFDMIC.kext to $KEXT_DST..."
rm -rf "$KEXT_DST"
cp -R "$KEXT_SRC" "$KEXT_DST"
chown -R root:wheel "$KEXT_DST"
chmod -R 755 "$KEXT_DST"

echo "4/5 Installing LaunchDaemon ($PLIST_DST)..."
install -m 644 -o root -g wheel "$DIR/com.lggram.sofdmic.plist" "$PLIST_DST"
launchctl bootout "system/$LABEL" 2>/dev/null || true

echo "5/5 Staging AuxiliaryKernelExtensions.kc via kmutil..."
if kmutil load -z -p "$KEXT_DST" 2>&1; then
    echo "Loaded immediately!"
    launchctl bootstrap system "$PLIST_DST" 2>/dev/null || true
else
    echo "(kmutil staged IntelSOFDMIC.kext into AuxiliaryKernelExtensions.kc — reboot required to activate.)"
fi

echo ""
echo "Done! Next steps:"
echo "  1. Reboot macOS."
echo "  2. Open System Settings -> Sound -> Input (already defaults to the unique 'Built-in Microphone' / 内置麦克风)."
echo "  3. Check status anytime: sudo sofdmic-ctl status"
echo "  4. Tune RNNoise live:    sudo sofdmic-ctl nr 90   (0..100, 0 = HPF bypass)"
echo "  5. Near-voice gate:      sudo sofdmic-ctl gate 42 (0 = off, 20..70 = -N dBFS)"
echo "  Emergency disable boot-arg: -sofdmic-off"
