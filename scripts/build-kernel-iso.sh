#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build/kernel"
ISO_ROOT="$BUILD_DIR/iso-root"
LIMINE_VERSION="12.12.0"
LIMINE_SHA256="112c67884dcd7c9d3c2305fa039776915ac1bd7d3eb971cb3e744ebb9218ad30"
ARCHIVE="$BUILD_DIR/limine-binary.tar.xz"
TOOLS="$BUILD_DIR/limine-tools"
ISO="$BUILD_DIR/DarwinOS-custom-kernel-amd64.iso"

bash "$ROOT_DIR/scripts/build-kernel.sh"
mkdir -p "$BUILD_DIR" "$TOOLS"
curl --fail --location --silent --show-error \
  "https://github.com/Limine-Bootloader/Limine/releases/download/v$LIMINE_VERSION/limine-binary.tar.xz" \
  --output "$ARCHIVE"
echo "$LIMINE_SHA256  $ARCHIVE" | sha256sum --check --status
tar -xJf "$ARCHIVE" -C "$TOOLS"
MAKEFILE="$(find "$TOOLS" -name Makefile -print -quit)"
if [[ -n "$MAKEFILE" ]]; then
  make -C "$(dirname "$MAKEFILE")" -j"$(nproc)"
fi

find_file() {
  local name="$1"
  local result
  result="$(find "$TOOLS" -type f -iname "$name" -print -quit)"
  if [[ -z "$result" ]]; then
    echo "Missing Limine release file: $name" >&2
    exit 1
  fi
  printf '%s' "$result"
}

LIMINE_BIN="$(find "$TOOLS" -type f -name limine -perm /111 -print -quit)"
if [[ -z "$LIMINE_BIN" ]]; then
  echo "Limine host utility was not built from the binary release bundle" >&2
  exit 1
fi
BOOTX64="$(find_file BOOTX64.EFI)"
BIOS_SYS="$(find_file limine-bios.sys)"
BIOS_CD="$(find_file limine-bios-cd.bin)"
UEFI_CD="$(find_file limine-uefi-cd.bin)"

rm -rf "$ISO_ROOT"
mkdir -p "$ISO_ROOT/EFI/BOOT" "$ISO_ROOT/boot"
cp "$BOOTX64" "$ISO_ROOT/EFI/BOOT/BOOTX64.EFI"
cp "$BIOS_SYS" "$ISO_ROOT/boot/limine-bios.sys"
cp "$BIOS_CD" "$ISO_ROOT/boot/limine-bios-cd.bin"
cp "$UEFI_CD" "$ISO_ROOT/boot/limine-uefi-cd.bin"
cp "$ROOT_DIR/kernel/limine.conf" "$ISO_ROOT/limine.conf"
install -m 0644 "$BUILD_DIR/kernel.elf" "$ISO_ROOT/boot/kernel.elf"

xorriso -as mkisofs -R -r -J \
  -b boot/limine-bios-cd.bin -no-emul-boot -boot-load-size 4 -boot-info-table \
  --efi-boot boot/limine-uefi-cd.bin -efi-boot-part --efi-boot-image \
  --protective-msdos-label "$ISO_ROOT" -o "$ISO"
"$LIMINE_BIN" bios-install "$ISO"
sha256sum "$ISO" > "$ISO.sha256"
echo "Bootable kernel ISO created: $ISO"
