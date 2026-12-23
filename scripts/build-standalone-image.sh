#!/usr/bin/env bash
set -euo pipefail

if [[ "$(id -u)" -ne 0 ]]; then
  echo "This image builder must run as root (the CI job uses a privileged Debian container)." >&2
  exit 1
fi

export DEBIAN_FRONTEND=noninteractive
apt-get update
apt-get install -y --no-install-recommends \
  ca-certificates \
  debootstrap \
  dosfstools \
  file \
  grub-efi-amd64-bin \
  grub-pc-bin \
  isolinux \
  live-build \
  mtools \
  squashfs-tools \
  syslinux-common \
  xorriso

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
work_dir="${DARWINOS_IMAGE_WORK_DIR:-$repo_root/.standalone-image-work}"
artifact_dir="${DARWINOS_ARTIFACT_DIR:-$repo_root/artifacts}"
rm -rf "$work_dir"
mkdir -p "$work_dir" "$artifact_dir"
cd "$work_dir"

lb config \
  --distribution trixie \
  --architectures amd64 \
  --binary-images iso-hybrid \
  --bootloaders "syslinux,grub-efi" \
  --archive-areas "main contrib non-free-firmware" \
  --apt-recommends false \
  --debian-installer none \
  --memtest none \
  --uefi-secure-boot auto \
  --iso-application "DarwinOS Host Prototype" \
  --iso-publisher "DarwinOS project" \
  --iso-volume "DARWINOS_HOST" \
  --bootappend-live "boot=live components console=ttyS0,115200n8" \
  --utc-time true

mkdir -p config/package-lists
cat > config/package-lists/darwinos-host.list.chroot <<'PACKAGES'
linux-image-amd64
systemd-sysv
live-boot
live-config
live-config-systemd
qemu-system-x86
qemu-utils
ovmf
network-manager
ca-certificates
sudo
PACKAGES

lb build

iso_path="$(find "$work_dir/binary" -maxdepth 1 -type f -name '*.iso' -print -quit)"
if [[ -z "$iso_path" || ! -s "$iso_path" ]]; then
  echo "live-build did not produce a non-empty ISO image." >&2
  exit 1
fi

file_report="$(file "$iso_path")"
if ! grep -qi "ISO 9660" <<< "$file_report"; then
  echo "Output is not recognized as an ISO 9660 image: $file_report" >&2
  exit 1
fi

boot_report="$(xorriso -indev "$iso_path" -report_el_torito plain 2>&1)"
if ! grep -Eqi "UEFI|EFI" <<< "$boot_report"; then
  echo "The generated ISO does not report an EFI El Torito boot entry." >&2
  printf '%s\n' "$boot_report" >&2
  exit 1
fi

output_iso="$artifact_dir/DarwinOS-Host-Prototype-amd64.iso"
cp "$iso_path" "$output_iso"
printf '%s\n' "$file_report" > "$artifact_dir/image-file-report.txt"
printf '%s\n' "$boot_report" > "$artifact_dir/uefi-boot-report.txt"

manifest="$work_dir/binary/live/filesystem.packages"
if [[ -f "$manifest" ]]; then
  cp "$manifest" "$artifact_dir/package-manifest.txt"
fi

(
  cd "$artifact_dir"
  sha256sum "$(basename "$output_iso")" > "$(basename "$output_iso").sha256"
)

cat > "$artifact_dir/build-info.txt" <<INFO
DarwinOS standalone host prototype
Distribution: Debian 13 (trixie)
Architecture: amd64
Image type: hybrid ISO (BIOS + UEFI boot entries requested)
Host runtime: Linux + QEMU; KVM is selected only when available at runtime
Scope: bootable host-base prototype; not an installed system image
Not verified by this build: physical hardware boot, DarwinOS GUI startup, macOS guest boot
INFO

echo "Created: $output_iso"
echo "SHA-256: $(cut -d ' ' -f 1 "$artifact_dir/$(basename "$output_iso").sha256")"
