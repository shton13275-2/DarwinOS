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

# Use xorriso's structured El Torito report. EFI uses platform ID 0xEF
# (239); matching only the literal word "UEFI" is version/output fragile.
xorriso -indev "$iso_path" -report_el_torito plain > "$report_path"
if ! grep -Eiq '0x0*ef|(^|[^0-9])239([^0-9]|$)|UEFI|EFI' "$report_path"; then
  echo "No EFI El Torito boot entry was found." >&2
  cat "$report_path" >&2
  exit 1
fi

# xorriso output may quote paths or append ISO version suffixes such as ;1.
# Match the fallback-loader path itself, then retain the listing on failure.
xorriso -indev "$iso_path" -find / -type f -exec echo > "$file_list_path"
if ! grep -Eiq 'EFI/BOOT/BOOTX64\.EFI' "$file_list_path"; then
  echo "The x86-64 UEFI fallback loader EFI/BOOT/BOOTX64.EFI is missing." >&2
  echo "ISO file listing:" >&2
  cat "$file_list_path" >&2
  exit 1
fi

sha256sum "$iso_path" | tee "$(dirname "$report_path")/SHA256SUMS"
echo "Standalone ISO structural validation passed: $iso_path"
