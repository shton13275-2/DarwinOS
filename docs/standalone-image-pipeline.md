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

## Latest automated boot validation (2026-12-24)

- ISO build run #36: [51511807867](https://github.com/shton13275-2/DarwinOS/actions/runs/51511807867) — successful; ISO structure and checksum validation passed, and the ISO artifact was uploaded.
- UEFI smoke-test run #20: [51512961672](https://github.com/shton13275-2/DarwinOS/actions/runs/51512961672) — successful using the ISO artifact produced by build #36.
- The smoke-test script exits successfully only when it observes all three serial markers: Linux kernel started, desktop session started, and DarwinOSLite remained alive. Run #20 reported startup completion in 85.04 seconds.
- The run #20 screenshot was downloaded and visually reviewed: the DarwinOS Lite launcher window is visible in the captured desktop.
- The startup diagnostic report, collected inside the booted live image as the `darwinos` user, reported an x86_64 Debian 13 kernel, an `svm` CPU flag, approximately 1.75 GiB MemAvailable, readable/writable `/dev/kvm`, KVM API version 12, QEMU 10.0.13, and the `kvm` accelerator listed by QEMU. GTK and SDL display backends were also listed, and `qemu-system-gui` was installed.
- Important qualification: run #20 itself booted the ISO with outer QEMU **TCG**, not KVM. The diagnostic demonstrates that the KVM device/API appeared accessible from this CI test environment, but it does not prove that a nested QEMU guest can execute with KVM acceleration, nor does it validate KVM on the target physical PC.
## Important limitations

- The workflow is manual so a large ISO build does not consume CI minutes on every source change.
- A successful ISO build and structural check do not prove that the ISO boots on the target PC.
- The automated QEMU/TCG UEFI smoke test checks Linux kernel startup, desktop-session startup, and that DarwinOSLite remains alive; it does not prove physical hardware compatibility or KVM acceleration.
- QEMU/TCG host-image boot does not prove that a macOS 26 guest boots.
- The image has not yet been tested on physical hardware.
- KVM acceleration requires VT-x enabled in firmware and a working Linux KVM device; including QEMU packages does not guarantee this.
- The image is a development prototype. Do not use it to repartition or overwrite the existing Windows disk.

## Next acceptance steps

1. Run the manual ISO workflow again to exercise the new startup probe that asks QEMU to initialize a paused VM with `-accel kvm`; this is a backend-initialization check, not proof of guest instruction execution.
2. Review the resulting startup diagnostic report and distinguish a successful KVM API ioctl from a successful QEMU KVM initialization probe.
3. Boot the ISO on the target PC and inspect UEFI boot, display, keyboard, storage, network, and `/dev/kvm` access.
4. On the target PC, use a disposable Linux guest to verify actual KVM-accelerated guest execution before attempting the macOS 26 guest.
