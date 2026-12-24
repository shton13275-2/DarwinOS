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

Open GitHub Actions, select **Standalone Linux Image (Manual)** on `main`, and choose **Run workflow**. Keep `source_branch` set to `feat/standalone-kvm-memory-guard` so the image contains the Linux KVM backend, host-memory guard, and startup diagnostics.

## Latest automated boot validation (2026-12-24)

- ISO build #37: [51513728690](https://github.com/shton13275-2/DarwinOS/actions/runs/51513728690) — successful. ISO structure and SHA-256 validation passed; the ISO artifact was uploaded.
- ISO SHA-256: `f66b380fa3a07a329ecdc835a7d5d0a6ac29163450fa9b472d8ef52d89951374`.
- UEFI smoke-test #21: [51514854306](https://github.com/shton13275-2/DarwinOS/actions/runs/51514854306) — successful using the artifact from build #37. The workflow downloaded the ISO from that exact build run, verified the expected files, and booted it with OVMF and outer QEMU TCG.
- The smoke test reported kernel startup, desktop-session startup, and DarwinOSLite remaining alive. Total startup observation time was 109.05 seconds.
- The #21 screenshot was downloaded and visually reviewed: the DarwinOS Lite launcher window is visible on the desktop.
- The startup diagnostic report was collected inside the booted image as the unprivileged `darwinos` user. It reported Debian 13 x86_64, an `svm` virtualization flag, approximately 1.75 GiB MemAvailable, readable/writable `/dev/kvm`, KVM API version 12, QEMU 10.0.13, and QEMU's `kvm` accelerator availability.
- **New result:** the QEMU KVM initialization probe passed: QEMU was started with `-machine q35,accel=kvm`, `-cpu host`, and paused guest CPUs (`-S`), and remained alive for the three-second probe window.
- Important qualification: UEFI smoke-test #21 itself booted the ISO with outer QEMU **TCG**, not KVM. The nested probe confirms QEMU's KVM backend initialized and remained alive in this CI environment, but it does not execute guest instructions. It is not proof of a KVM-accelerated Linux guest boot, nor does it validate KVM on the target physical PC.

## Important limitations

- The workflow is manual so a large ISO build does not consume CI minutes on every source change.
- A successful ISO build and structural check do not prove that the ISO boots on the target PC.
- The automated UEFI smoke test validates the ISO boot path, Linux kernel startup, desktop-session startup, and DarwinOSLite process survival under QEMU TCG.
- The KVM API check and paused-QEMU backend initialization probe are useful host diagnostics, but neither proves that a guest can execute instructions under KVM.
- QEMU/TCG host-image boot does not prove that a macOS 26 guest boots.
- The image has not yet been tested on physical hardware.
- KVM acceleration on the target PC still requires firmware virtualization support, a working host KVM driver/device, and successful guest execution.
- The image is a development prototype. Do not use it to repartition or overwrite the existing Windows disk.

## Next acceptance steps

1. Boot the current ISO on the target PC from USB and inspect UEFI boot, display, keyboard, storage, and network.
2. From the live session, verify `/dev/kvm` permissions and the KVM API as the `darwinos` user; collect `~/DarwinOS-host-diagnostics.txt`.
3. Run a disposable Linux guest with `-accel kvm` on the target PC and verify actual guest execution. Keep a TCG fallback test separate.
4. Only after physical KVM guest execution is confirmed, begin validating the macOS 26 guest boot path.
