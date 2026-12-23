# Standalone host image pipeline

The `Standalone Linux Image` workflow builds a Debian 13 (trixie) amd64 live ISO using live-build. It is a host-base prototype, not a complete DarwinOS release image.

## What the workflow currently does

- Builds a hybrid ISO intended to support UEFI boot.
- Includes a Linux kernel, systemd, NetworkManager, QEMU/KVM packages, OVMF, Qt 6 development/runtime packages, Xorg, and Openbox.
- Runs `scripts/validate-standalone-iso.sh` to check the EFI El Torito entry, x86-64 EFI fallback loader, and SHA-256 checksum.
- Publishes the ISO, boot catalog report, ISO file listing, and SHA-256 checksum as a short-lived Actions artifact.

## Run it

Open GitHub Actions, select **Standalone Linux Image**, and choose **Run workflow** on the `feat/standalone-image-pipeline` branch.

## Important limitations

- The workflow is manual so a large ISO build does not consume CI minutes on every source change.
- A successful ISO build and structural check do not prove that the ISO boots on the target PC.
- This first image does not yet install or automatically launch the DarwinOS Qt application.
- The QEMU/TCG smoke test only proves that UEFI starts the ISO and the Linux kernel begins booting. It does not prove that the graphical desktop, DarwinOS app, KVM acceleration, or macOS 26 guest works.
- The image has not yet been tested on physical hardware.
- KVM acceleration requires VT-x enabled in firmware and a working Linux KVM device; including QEMU packages does not guarantee this.
- The image is a development prototype. Do not use it to repartition or overwrite the existing Windows disk.

## Next acceptance steps

1. Run the workflow and fix any live-build or ISO validation errors. The structural checks are centralized in `scripts/validate-standalone-iso.sh`.
2. Review the automated OVMF + QEMU TCG serial log and fix any boot issues.
3. Add a reproducible DarwinOS application build and startup service to the image.
4. Test UEFI boot, devices, and KVM on a separate test drive on the target PC.
