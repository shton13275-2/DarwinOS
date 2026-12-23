# Standalone host image prototype

This is the first automated image artifact for the Windows-free DarwinOS host direction.

## What CI builds

- Debian 13 (trixie), amd64.
- A hybrid ISO configured with both legacy BIOS and UEFI boot paths.
- Linux kernel, systemd, live-boot, QEMU x86 system emulation, QEMU utilities, OVMF, and NetworkManager.
- An ISO file report, El Torito boot report, package manifest when emitted by live-build, and SHA-256 checksum.

The build uses Debian's `live-build` toolchain inside a privileged Debian Trixie container. The official live-build package is maintained by Debian Live and builds Debian-based live systems from a configuration directory.

## What this artifact is not

This is a **live host prototype**, not the final installed DarwinOS product:
- It runs as a live system and does not create a persistent installed host on the target PC.
- It does not yet package or launch the DarwinOS Qt application.
- It does not include a macOS installer, OpenCore configuration, or a macOS guest disk.
- CI's structural checks do not prove that the ISO boots on the physical target PC.
- The image build does not prove that KVM is available; KVM depends on firmware, kernel modules, and device permissions at runtime.
- It does not test macOS 26 guest boot.

## Run it

The GitHub Actions workflow can be started manually with **Actions → Standalone Host Image → Run workflow**. It also runs when the image builder, this document, or its workflow changes.

The workflow uploads `DarwinOS-Host-Prototype-amd64.iso` and its validation reports as a short-retention artifact. The artifact is a CI output, not a release.

## Next acceptance gates

1. Produce the ISO and verify its file type, EFI El Torito entry, package manifest, and checksum in CI.
2. Boot the ISO under QEMU/TCG using OVMF and verify the live system reaches userspace. Keep this test separate from the existing QEMU QMP lifecycle test.
3. Add the DarwinOS application and a controlled startup session to the image.
4. Boot the image on the target PC using a separate test drive or removable medium.
5. Confirm Linux KVM access and run a small non-macOS guest.
6. Only after those host gates pass, test the macOS 26 guest.

## References

- Debian's `live-build` package: https://packages.debian.org/trixie/live-build
- Debian `lb config` manual: https://manpages.debian.org/trixie/live-build/lb_config.1.en.html
- Debian 13 release information: https://www.debian.org/releases/trixie/
