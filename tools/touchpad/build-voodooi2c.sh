#!/bin/bash
# Build the patched VoodooI2C main kext binary (no Xcode project needed, only Command Line Tools).
#
#   git clone --recursive https://github.com/VoodooI2C/VoodooI2C.git && cd VoodooI2C
#   git checkout 6be653a && git submodule update --init --recursive
#   git apply /path/to/patches/VoodooI2C-2.9.1-native-engine-ptp-fix.patch
#   git clone https://github.com/acidanthera/MacKernelSDK.git
#   ./build-voodooi2c.sh /path/to/VoodooI2C /path/to/MacKernelSDK [VoodooInput Resources dir]
#
# Copy the built VoodooI2C binary over VoodooI2C.kext/Contents/MacOS/VoodooI2C of the
# VoodooI2C 2.9.1 CI build (commit 6be653a), keeping Info.plist and PlugIns intact.
set -eu
SRC="${1:?usage: $0 <VoodooI2C checkout> <MacKernelSDK> [VoodooInput Resources dir]}"
SDK="${2:?usage: $0 <VoodooI2C checkout> <MacKernelSDK> [VoodooInput Resources dir]}"
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
DEFAULT_VI_INC="$SCRIPT_DIR/../../EFI/OC/Kexts/VoodooI2C.kext/Contents/PlugIns/VoodooInput.kext/Contents/Resources"
VINPUT_INC="${3:-$DEFAULT_VI_INC}"
[ -f "$VINPUT_INC/VoodooInputMultitouch/VoodooInputMessages.h" ] || {
  echo "VoodooInput headers not found under $VINPUT_INC" >&2
  exit 1
}

B="${OUT:-$PWD/vi2c-main-build}"
rm -rf "$B" && mkdir -p "$B/obj"

CF=(-arch x86_64 -std=gnu++14 -Os -g -mkernel -fapple-kext -fno-exceptions -fno-rtti -fno-builtin -fno-common
    -mno-red-zone -nostdinc -DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -DAPPLE -DNeXT
    "-I$SDK/Headers" "-I$VINPUT_INC"
    "-I$SRC/Dependencies/VoodooI2CServices/VoodooI2CServices"
    "-I$SRC/Dependencies/VoodooGPIO/VoodooGPIO"
    "-I$SRC/Dependencies/VoodooI2CACPIResourcesParser"
    "-I$SRC/Dependencies"
    "-I$SRC/Multitouch Support"
    "-I$SRC/Multitouch Support/Native"
    -mmacosx-version-min=10.11 -Wno-everything)

SOURCES=(
  "VoodooI2C/VoodooI2C/VoodooI2CController/VoodooI2CACPIController.cpp"
  "VoodooI2C/VoodooI2C/VoodooI2CController/VoodooI2CController.cpp"
  "VoodooI2C/VoodooI2C/VoodooI2CController/VoodooI2CControllerDriver.cpp"
  "VoodooI2C/VoodooI2C/VoodooI2CController/VoodooI2CControllerNub.cpp"
  "VoodooI2C/VoodooI2C/VoodooI2CController/VoodooI2CPCIController.cpp"
  "VoodooI2C/VoodooI2C/VoodooI2CDevice/VoodooI2CDeviceNub.cpp"
  "Dependencies/helpers.cpp"
  "Dependencies/VoodooI2CACPIResourcesParser/VoodooI2CACPIResourcesParser.cpp"
  "Multitouch Support/VoodooI2CDigitiserStylus.cpp"
  "Multitouch Support/VoodooI2CDigitiserTransducer.cpp"
  "Multitouch Support/VoodooI2CMultitouchEngine.cpp"
  "Multitouch Support/VoodooI2CMultitouchInterface.cpp"
  "Multitouch Support/Native/VoodooI2CNativeEngine.cpp"
)

objs=()
for rel in "${SOURCES[@]}"; do
  f="$SRC/$rel"
  o="$B/obj/$(basename "$f" .cpp).o"
  xcrun clang++ "${CF[@]}" -c "$f" -o "$o"
  objs+=("$o")
done

cat > "$B/kmod_info.c" <<'EOF'
#include <mach/mach_types.h>
#include <mach/kmod.h>
extern kern_return_t _start(kmod_info_t *, void *);
extern kern_return_t _stop(kmod_info_t *, void *);
__attribute__((visibility("default"))) KMOD_EXPLICIT_DECL(com.alexandred.VoodooI2C, "2.9.1", _start, _stop)
__attribute__((visibility("hidden"))) kmod_start_func_t *_realmain = 0;
__attribute__((visibility("hidden"))) kmod_stop_func_t *_antimain = 0;
__attribute__((visibility("hidden"))) int _kext_apple_cc = __APPLE_CC__;
EOF

xcrun clang -arch x86_64 -mkernel -nostdinc -DKERNEL "-I$SDK/Headers" -mmacosx-version-min=10.11 -c "$B/kmod_info.c" -o "$B/obj/kmod_info.o"
xcrun ld -arch x86_64 -kext -undefined dynamic_lookup -no_fixup_chains -macos_version_min 10.11 \
  -o "$B/VoodooI2C" "${objs[@]}" "$B/obj/kmod_info.o" "$SDK/Library/x86_64/libkmod.a"
echo "built $B/VoodooI2C ($(shasum -a 256 "$B/VoodooI2C" | cut -c1-16)) from ${#objs[@]} objects"
