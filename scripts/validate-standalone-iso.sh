#!/usr/bin/env bash
set -euo pipefail

iso_path="${1:-dist/DarwinOS-Debian13-host-prototype-amd64.iso}"
report_path="${2:-dist/boot-catalog.txt}"
file_list_path="${3:-dist/iso-file-list.txt}"
boot_image_dir="$(dirname "$report_path")/boot-images"
efi_listing_path="$(dirname "$report_path")/efi-boot-image-list.txt"

if [[ ! -s "$iso_path" ]]; then
  echo "ISO is missing or empty: $iso_path" >&2
  exit 1
fi

mkdir -p "$(dirname "$report_path")" "$(dirname "$file_list_path")"
rm -rf "$boot_image_dir"
mkdir -p "$boot_image_dir"

# Require an actual UEFI El Torito entry, not merely an incidental EFI string.
xorriso -indev "$iso_path" -report_el_torito plain > "$report_path"
if ! grep -Eiq 'El Torito boot img[[:space:]]*:[[:space:]]*[0-9]+[[:space:]]+UEFI([[:space:]]|$)' "$report_path"; then
  echo "No UEFI El Torito boot image was found." >&2
  cat "$report_path" >&2
  exit 1
fi

# Extract the boot image, which may be hidden from the ISO9660 directory tree.
xorriso -osirrox on -indev "$iso_path" -extract_boot_images "$boot_image_dir"
efi_image="$(find "$boot_image_dir" -maxdepth 1 -type f -name 'eltorito_img*_uefi.img' -print -quit)"
if [[ -z "$efi_image" || ! -s "$efi_image" ]]; then
  echo "UEFI El Torito entry exists but its boot image could not be extracted." >&2
  find "$boot_image_dir" -maxdepth 1 -type f -printf '%f %s bytes\n' | tee "$efi_listing_path"
  exit 1
fi

# A valid x86-64 UEFI removable-media image must contain the fallback loader.
mdir -i "$efi_image" -s :: > "$efi_listing_path"
if ! mdir -i "$efi_image" ::/EFI/BOOT/BOOTX64.EFI >/dev/null; then
  echo "UEFI FAT image does not contain EFI/BOOT/BOOTX64.EFI." >&2
  cat "$efi_listing_path" >&2
  exit 1
fi

xorriso -indev "$iso_path" -find / -type f -exec echo > "$file_list_path"
sha256sum "$iso_path" | tee "$(dirname "$report_path")/SHA256SUMS"
echo "Standalone ISO UEFI boot-image validation passed: $iso_path"
