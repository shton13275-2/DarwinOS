#!/usr/bin/env bash
set -euo pipefail

iso_path="${1:-dist/DarwinOS-Debian13-host-prototype-amd64.iso}"
report_path="${2:-dist/boot-catalog.txt}"
file_list_path="${3:-dist/iso-file-list.txt}"

if [[ ! -s "$iso_path" ]]; then
  echo "ISO is missing or empty: $iso_path" >&2
  exit 1
fi

mkdir -p "$(dirname "$report_path")" "$(dirname "$file_list_path")"

# UEFI boot media in a hybrid ISO is commonly stored in an embedded FAT
# El Torito image (for example /boot/grub/efi.img), not in the ISO9660 tree.
# Validate the EFI El Torito platform here; the OVMF smoke test verifies that
# the embedded image actually contains a working x86-64 EFI bootloader.
xorriso -indev "$iso_path" -report_el_torito plain > "$report_path"
if ! grep -Eiq '0x0*ef|(^|[^0-9])239([^0-9]|$)|UEFI|EFI' "$report_path"; then
  echo "No EFI El Torito boot entry was found." >&2
  cat "$report_path" >&2
  exit 1
fi

# Keep a complete ISO9660 file listing as a CI artifact for diagnostics.
xorriso -indev "$iso_path" -find / -type f -exec echo > "$file_list_path"

sha256sum "$iso_path" | tee "$(dirname "$report_path")/SHA256SUMS"
echo "Standalone ISO EFI El Torito validation passed: $iso_path"
