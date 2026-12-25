# Standalone DarwinOS architecture (provisional ADR 0001)

Status: **provisional recommendation; not yet hardware-validated**  
Scope: Windows-free, directly bootable DarwinOS host for running a macOS 26 virtual machine.

## Goal and boundary

The final product should power on from the PC's UEFI into DarwinOS without requiring an installed or running copy of Windows. DarwinOS then provides the host operating system, user interface, VM configuration, and virtualization runtime used to start the macOS guest.

This is not a plan to boot macOS directly on bare metal. The macOS system remains a guest VM. Windows 11 remains the first development host and the first place where the macOS 26 QEMU configuration is validated.

## Candidate host approaches

| Candidate | Advantages | Costs and risks | Assessment |
|---|---|---|---|
| Minimal Debian 13 (trixie) amd64 | Existing boot/install/update tooling; stable package management; Linux KVM support on x86; Qt and QEMU packages; broad hardware support | Larger image than an embedded build; must configure a focused appliance-style startup and updates | **Recommended first standalone prototype** |
| Buildroot-generated Linux image | Reproducible custom image; controls kernel, root filesystem, and boot artifacts; can be kept small | More integration and package-maintenance work for Qt, QEMU, graphics, networking, updates, and recovery; easy to spend time maintaining a distro instead of DarwinOS | Revisit after the prototype proves which components are needed |
| Custom kernel / entirely new OS | Maximum control over boot and system design | Requires drivers, memory/process management, storage, networking, graphics, virtualization interfaces, and long-term maintenance before the VM product is useful | Not appropriate for the first release |

Debian 13 is the current stable Debian release at the time of this decision and supports amd64. Debian documents a five-year release lifecycle (three years of regular support plus two years of LTS). Recheck the current stable release and support window when preparing an actual release image.

## Provisional recommendation

Use **Debian 13 minimal amd64 as the initial standalone host base**, configured as a dedicated DarwinOS appliance rather than a general-purpose desktop distribution.

The first prototype should use:
- Linux kernel and UEFI boot support from the Debian base.
- systemd for service startup, device management integration, and shutdown.
- QEMU system emulation with **KVM** acceleration when the host firmware exposes Intel VT-x and the kernel KVM modules are available.
- The existing Qt 6 launcher where its platform-specific code can be separated cleanly.
- A dedicated DarwinOS service/session that starts the UI and manages the VM runtime.
- A persistent data partition for VM definitions, OVMF variables, and virtual disks, separate from the replaceable system image.

QEMU's documentation lists KVM as a Linux accelerator on x86 hosts. KVM is not WHPX: the Windows backend and Linux standalone backend must remain separate implementations behind the existing virtualization abstraction.

This is a baseline recommendation, not a guarantee that macOS 26 will boot with KVM. OpenCore, virtual hardware, SMC, graphics, input, networking, and macOS guest compatibility still require separate validation.

## Hardware implications for the initial PC

The currently recorded target is an Intel Core i5-14400 system with a Z790 motherboard, Intel integrated graphics, and an NVIDIA RTX 4060.

Before selecting the final standalone image:
- Confirm Intel VT-x is enabled in UEFI firmware and that Linux exposes /dev/kvm.
- Confirm the kernel can load the appropriate KVM modules and that a non-root DarwinOS service account can access KVM securely.
- Validate UEFI boot, NVMe/SATA storage, USB keyboard/mouse, Ethernet/Wi-Fi, audio, and display on the actual board.
- Start with the integrated Intel graphics for the host display if the firmware exposes it; keep NVIDIA-specific configuration optional until host display and QEMU operation work.
- Treat macOS guest graphics acceleration as a separate high-risk compatibility item. A working host desktop or QEMU window is not proof of accelerated graphics inside macOS.
- Keep the first VM test on a disposable virtual disk and avoid changing the existing Windows boot setup during early development.

A previous Windows host diagnostic reported virtualization extensions/firmware virtualization as unavailable. This must be rechecked from UEFI and from Linux before relying on KVM; the Windows diagnostic alone is not a Linux KVM test.

## Software separation plan

Keep shared code independent of the host OS:
- VM configuration schema and validation.
- VM lifecycle state machine and controller.
- QMP protocol client and guest/process state distinction.
- Boot-asset validation and storage preparation logic where portable.
- UI models and most Qt Widgets presentation code.

Keep host-specific code behind interfaces:
- Windows: WHPX detection, Windows path handling, process launch details, DISM diagnostics.
- Standalone Linux: KVM availability, Linux device permissions, systemd integration, Linux process/device discovery, Linux paths and packaging.

The QEMU command builder should express guest intent separately from host acceleration. It must select WHPX only for the Windows backend and KVM only for a validated Linux backend; it must never silently reuse Windows-specific flags on Linux.

## Prototype acceptance gates

1. Build a bootable Debian-based image in CI and validate its partition table, EFI boot files, package manifest, and image checksum.
2. Boot the image in QEMU/TCG in CI where practical; verify the DarwinOS service and UI can start. This is a host-image smoke test, not a physical-hardware test.
3. Boot on the target PC from a separate test drive or removable medium without altering the existing Windows installation.
4. Verify KVM availability and run a small Linux guest as a virtualization smoke test.
5. Launch the DarwinOS UI, persist a VM definition, and start/stop the test VM.
6. Only after those gates pass, try the macOS 26 OpenCore/Recovery VM on the standalone host.
7. Record macOS guest boot, installation, first boot, display, input, storage, and networking as separate results.

## References

- QEMU system emulation and supported accelerators: https://www.qemu.org/docs/master/system/introduction.html
- QEMU stable system emulation documentation: https://qemu.readthedocs.io/en/stable-10.2/system/introduction.html
- Debian stable release information: https://www.debian.org/releases/
- Debian 13 (trixie) release information: https://www.debian.org/releases/trixie/
- Buildroot manual (for the alternative custom-image approach): https://buildroot.org/downloads/manual/manual.html

## Decision status

The Debian 13 minimal base is the recommended first prototype, not an irreversible final commitment. Keep the host-base decision provisional until the image boots on the target PC and KVM, device support, and the DarwinOS UI are verified. Do not begin a custom kernel or a full distribution fork before those gates pass.
