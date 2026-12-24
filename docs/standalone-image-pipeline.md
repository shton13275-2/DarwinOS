# Standalone host image pipeline

The `Standalone Linux Image` workflow builds a Debian 13 (trixie) amd64 live ISO using live-build. It is a host-base prototype, not a complete DarwinOS release image.

## What the workflow currently does

- Builds a hybrid ISO intended to support UEFI boot.
- Builds the DarwinOS Qt launcher from the selected source branch and stages it into the live image.
- Includes Debian 13, systemd, NetworkManager, QEMU/KVM, the separate `qemu-system-gui` GTK/SDL display modules, OVMF, Qt 6, Xorg, Openbox, and the required desktop runtime packages.
- Creates the unprivileged `darwinos` account, grants access to available device groups (including `kvm` when present), and enables a systemd graphical-session service that starts Openbox and DarwinOSLite automatically.
- Runs `scripts/validate-standalone-iso.sh` to check the EFI El Torito entry, x86-64 EFI fallback loader, and SHA-256 checksum.
- Publishes the ISO, boot catalog report, ISO file listing, and SHA-256 checksum as a short-lived Actions artifact.

## Run it

Open GitHub Actions, select **Standalone Linux Image (Manual)** on `main`, and choose **Run workflow**. Keep `source_branch` set to `feat/standalone-kvm-memory-guard` so the image contains the Linux KVM backend and host-memory guard.

## Important limitations

- The workflow is manual so a large ISO build does not consume CI minutes on every source change.
- A successful ISO build and structural check do not prove that the ISO boots on the target PC.
- The automated QEMU/TCG UEFI smoke test checks Linux kernel startup, desktop-session startup, and that DarwinOSLite remains alive; it does not prove physical hardware compatibility or KVM acceleration.
- QEMU/TCG host-image boot does not prove that a macOS 26 guest boots.
- The image has not yet been tested on physical hardware.
- KVM acceleration requires VT-x enabled in firmware and a working Linux KVM device; including QEMU packages does not guarantee this.
- The image is a development prototype. Do not use it to repartition or overwrite the existing Windows disk.

## Next acceptance steps

1. Run the workflow and fix any live-build or ISO validation errors. The structural checks are centralized in `scripts/validate-standalone-iso.sh`.
2. Review the automated OVMF + QEMU TCG serial log and fix any boot issues.
3. Inspect the UEFI smoke-test serial log and screenshot to confirm the desktop is actually visible.
4. Test UEFI boot, devices, `/dev/kvm` permissions, and a disposable Linux guest on a separate test drive on the target PC.
