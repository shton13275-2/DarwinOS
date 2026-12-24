# QEMU runtime integration (Milestone 0.7)

DarwinOS now has a process-level QEMU backend. It discovers qemu-system-x86_64, launches it asynchronously without a shell, negotiates QMP, checks query-status, and stops through QMP quit. WHPX is selected only when the host probe confirms QEMU build support and the Windows Hypervisor Platform feature is enabled; otherwise TCG is used for diagnostics.

Important: a running QEMU process does not prove that the guest OS has booted. The launcher reports process-level runtime state separately from guest boot verification.

## UEFI boot assets (Milestone 0.8)

The QEMU backend can optionally receive four explicit boot assets: read-only OVMF code, writable OVMF variables, an OpenCore EFI disk image (raw or VHDX), and a writable qcow2 macOS system disk. When all four paths are supplied, the backend validates that each is an existing, non-empty, readable file before starting QEMU and attaches them as pflash plus devices on the Q35 machine's built-in ICH9 AHCI controller (the `ide.0`–`ide.5` ports); it does not add a second AHCI controller. The OpenCore disk is first in boot order. When boot assets are configured, QEMU uses its default graphical display backend with standard VGA so the OpenCore picker and installer UI can be visible; the no-assets QMP smoke-test mode remains headless. With no boot assets configured, the original minimal headless QMP smoke-test mode remains unchanged.

The OVMF variables file must be a per-VM writable copy, not the shared firmware template. Each VM must receive its own copy; do not point multiple VMs at one writable variables file.

## Per-VM configuration and launcher integration

Each VM configuration persists its own four boot asset paths: OVMF code, writable OVMF variables, OpenCore EFI disk (raw or VHDX), and macOS qcow2 system disk. The VM Settings dialog exposes file pickers for these paths, and QEMU validates and uses the selected VM's paths at launch. Existing configuration files remain compatible: missing boot-asset fields load as empty paths, preserving the original headless QMP diagnostic mode. A partially configured set is rejected with a specific missing-file error instead of starting with an incomplete firmware layout.

## Guided storage preparation

The VM Settings dialog now exposes a `Prepare storage` action. It asks for an existing OVMF variables template and locates `qemu-img` on PATH (or lets the user select it). It then creates the VM-specific application-data directory, copies the template to a new per-VM `OVMF_VARS.fd` file without overwriting an existing file, and asynchronously creates a sparse qcow2 system disk using the VM's configured disk size. The new paths are placed into the corresponding settings fields and are persisted when the user saves the VM configuration.

If qcow2 creation fails, the newly copied variables file is removed so the operation can be retried. Existing files are never overwritten. The workflow does not download or install OVMF, OpenCore, or macOS media: the OVMF code image, OpenCore disk image, and optional installer ISO must still be supplied by the user. A successful storage-preparation operation creates empty VM storage; it does not install macOS or prove that OpenCore boots.

## Installer media and graphical guest display (Milestone 0.9)

An optional installer ISO path is persisted per VM and attached as a read-only SATA CD-ROM. Its boot index follows OpenCore and precedes the writable system disk. A configured boot-asset set uses `-display default -vga std` to expose the guest framebuffer in a separate QEMU window; the minimal no-assets process smoke test remains `-display none`. The configured guest also receives a QEMU xHCI USB controller, USB keyboard, and USB tablet so the picker and installer can be interacted with. The selected QEMU build must include a working display backend and the listed devices. This is only display and media wiring: OpenCore picker visibility, installer boot, and macOS installation still require host-side verification.

## Windows-only macOS 26 Recovery media

A full offline macOS installer ISO is not produced by OpenCore `macrecovery`. Its Tahoe command downloads Apple's online Recovery image (normally `BaseSystem.dmg` plus `BaseSystem.chunklist`). The Recovery environment then downloads the remaining installer components from Apple, so the guest needs working network access during installation.

For a Windows-only workflow, place the OpenCore `EFI` directory and the downloaded `com.apple.recovery.boot` directory together on one GPT/FAT32 EFI disk image. The supported image formats are raw and VHDX. DarwinOS detects `.vhdx` by extension and tells QEMU to open it as VHDX; other OpenCore disk image extensions continue to use raw format. The OpenCore disk is attached read-only, while OVMF variables remain writable per VM.

Expected volume layout:

```text
EFI/
  BOOT/
    BOOTx64.efi
  OC/
    OpenCore.efi
    config.plist
    Drivers/
    Kexts/
com.apple.recovery.boot/
  BaseSystem.dmg
  BaseSystem.chunklist
```

OpenCore must be configured for the virtual machine. Its UEFI drivers must include a compatible HFS+ driver (for example, HfsPlus.efi) so OpenCore can read the recovery DMG. The recovery entry should appear in the OpenCore picker with a `(dmg)` suffix. The exact picker behavior and macOS 26 installation still require validation on the target Windows/QEMU host.

This mode uses the OpenCore EFI disk as the recovery-media container; do not select `BaseSystem.dmg` as the installer's ISO path. The optional ISO field remains for users who already have a compatible offline installer ISO. The recovery VHDX is the recommended Windows-only first-boot path.

## Guest network connectivity (Milestone 0.10)

When the full boot-asset set is configured, QEMU attaches an Intel E1000-compatible `e1000-82545em` virtual NIC to a user-mode network backend (`-netdev user`). This provides outbound NAT connectivity for recovery and installer workflows without requiring a host bridge or administrator-level network configuration. The no-assets headless QMP smoke-test mode remains unchanged and does not receive a virtual NIC. Actual macOS driver recognition, DHCP, DNS, and installer connectivity still require host-side verification; this configuration alone does not prove network access inside the guest.

## Initial guest target: macOS 26 Tahoe

The first supported-by-project target for boot validation is macOS 26 Tahoe. This is a development target, not a claim of compatibility: OpenCore picker visibility, installer boot, installation, and first boot remain unverified on the Windows host. Do not broaden version-specific compatibility work to macOS 27 until the macOS 26 path has been validated.

## Apple SMC and modern macOS compatibility

DarwinOS deliberately does not add QEMU's `isa-applesmc` device. The upstream QEMU model has historically implemented only a limited part of the Apple SMC protocol. Recent macOS versions enumerate SMC keys during startup; reports show that an incomplete QEMU device can answer those requests with errors and trigger repeated guest-side retries and high CPU use. A newer QEMU patch series has proposed broader protocol support, but DarwinOS must not assume that an arbitrary installed QEMU build contains those changes.

The baseline design is therefore **VirtualSMC provided by the user-supplied OpenCore environment, without a second QEMU SMC device**. VirtualSMC is an OpenCore kernel extension; its upstream project describes MMIO support for modern macOS and recommends Lilu for full functionality. The supplied EFI must include a compatible VirtualSMC setup and its required dependencies. DarwinOS does not download, bundle, or modify those third-party boot components. Do not add `-device isa-applesmc` alongside VirtualSMC as a fallback: two competing SMC providers can make it unclear which implementation macOS is using.

This is a design decision, not a boot-compatibility claim. The exact OpenCore image, VirtualSMC/Lilu versions, and macOS 26 Tahoe is the initial target release; its compatibility still needs host-side validation. If a future QEMU build has a complete, tested SMC implementation, it can be evaluated as a separate selectable backend rather than silently enabled by default.

## Target host CPU profile

DarwinOS is currently being tuned for one host: an Intel Core i5-14400 (6 Performance-cores + 4 Efficient-cores, 10 cores / 16 threads). The default VM configuration therefore starts with **6 vCPUs**, exposed as one virtual socket with six cores and one thread per core:

```text
-cpu Haswell-noTSX -smp cpus=6,sockets=1,cores=6,threads=1
```

This is a conservative initial allocation, not a claim that QEMU pins guest cores to the host's six P-cores. Windows schedules the QEMU vCPU threads across the host's hybrid P/E cores. The guest is deliberately not shown a synthetic P-core/E-core split.

The initial named CPU profile is now `Haswell-noTSX`, rather than the broad `max` profile. It avoids assuming that every feature QEMU can emulate is also exposed safely by the installed Windows WHPX implementation. Haswell-class CPUs include AVX2, which is an important baseline for modern macOS guests, while disabling TSX avoids exposing an unnecessary transactional-memory feature. This is a conservative compatibility candidate, not a verified macOS 26 requirement or a guarantee of boot success. QEMU's x86 WHPX quick-start example does not specify `-cpu host`; DarwinOS therefore does not assume host passthrough works on Windows x86-64. Validate that the installed QEMU build recognizes `Haswell-noTSX` and starts it with WHPX on the target PC. After the guest boots, inspect the guest-visible CPU features and compare 6, 8, and 10 vCPUs before changing defaults.

The 6-vCPU default applies to newly created VM configurations. Existing saved VM configurations retain their explicitly stored `cpuCores` value until the user changes it in VM Settings.

Useful upstream references: [VirtualSMC project](https://github.com/acidanthera/VirtualSMC), [VirtualSMC FAQ](https://github.com/acidanthera/VirtualSMC/blob/master/Docs/FAQ.md), [OpenCore kext guide](https://dortania.github.io/OpenCore-Install-Guide/ktext.html), [QEMU system manual](https://www.qemu.org/docs/master/system/qemu-manpage.html), and [QEMU Apple SMC compatibility report](https://github.com/dockur/macos/issues/583).

## CI smoke test (without guest boot)

The GitHub Actions workflow runs `tests/qemu-qmp-smoke.py` on an Ubuntu runner. It starts QEMU with the `none` machine type and TCG acceleration, keeps the virtual CPU paused, negotiates QMP, checks `query-status`, and requests a clean shutdown.

This verifies that the CI runner can launch QEMU and use its QMP control channel. It does **not** boot OpenCore, load a Recovery image, validate the DarwinOS-generated machine arguments, or prove that macOS 26 starts. The test intentionally requires no guest firmware, installer media, or macOS image. On success it writes a versioned JSON report containing the QEMU executable/version, UTC timestamp, explicit `guestBootAttempted: false`, and individual QMP check results. GitHub Actions uploads this report as the `DarwinOS-QEMU-diagnostics` artifact.


## Standalone Linux KVM and host-memory protection

On Linux, DarwinOS selects KVM only when QEMU is present, that QEMU binary advertises KVM support, and the current DarwinOS user can open `/dev/kvm` and obtain the expected KVM API version. Otherwise it uses TCG; it does not silently claim hardware acceleration. The live image adds the `darwinos` account to the `kvm` group when that group exists.

Before launching a Linux guest, DarwinOS reads `MemAvailable` from `/proc/meminfo` and refuses a configuration that would leave less than a host reserve of the larger of 2 GiB or 20% of the effective memory total. It also honors a cgroup-v2 memory limit/current-use pair, so a constrained service does not mistake host-wide RAM for its own available budget. This is a conservative launch-time guard, not a hard reservation: QEMU allocates guest pages as they are used, and memory pressure can still change after launch. The VM's configured `memoryMiB` remains the guest's maximum RAM.

The host-memory check is Linux-only and does not change Windows behavior. A failed check reports the current available memory and reserve rather than launching a VM likely to starve DarwinOS. Host RAM, KVM API access, and QEMU accelerator support are reported separately in the capability summary.

This completes the Linux backend's launch-time KVM and memory-safety path at code level. Real-hardware acceptance still requires booting the generated image on the target PC, confirming `/dev/kvm`, and starting/stopping a disposable test VM before attempting macOS 26.
