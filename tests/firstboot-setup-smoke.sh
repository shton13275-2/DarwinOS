#!/bin/sh
set -eu

repo_root="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
setup_script="$repo_root/standalone/live-build/config/includes.chroot/usr/local/sbin/darwinos-firstboot-setup"
temp_root="$(mktemp -d)"
trap 'rm -rf "$temp_root"' EXIT

sh -n "$setup_script"
DARWINOS_TEST_ROOT="$temp_root" sh "$setup_script" | grep -q 'DARWINOS_FIRSTBOOT_SETUP_COMPLETE'

home="$temp_root/home/darwinos"
marker="$temp_root/var/lib/darwinos/first-boot-v1.complete"
test -s "$marker"
for directory in Documents Downloads VMs Assets Logs ".config/DarwinOS/DarwinOS Lite" ".local/share/DarwinOS/DarwinOS Lite"; do
    test -d "$home/$directory"
done
test -s "$home/DarwinOS-firstboot-report.txt"
grep -q 'temporary unless a persistent storage overlay' "$home/DarwinOS-firstboot-report.txt"

# A second invocation must be harmless and must not rebuild or damage the report.
before="$(sha256sum "$home/DarwinOS-firstboot-report.txt" | cut -d' ' -f1)"
DARWINOS_TEST_ROOT="$temp_root" sh "$setup_script" | grep -q 'DARWINOS_FIRSTBOOT_SETUP_ALREADY_COMPLETE'
after="$(sha256sum "$home/DarwinOS-firstboot-report.txt" | cut -d' ' -f1)"
test "$before" = "$after"

echo "DarwinOS first-boot setup tests passed."
