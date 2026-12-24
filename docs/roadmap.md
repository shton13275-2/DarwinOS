# Roadmap

DarwinOS has two deliberate stages: first build and validate the macOS VM runtime from a Windows development host; then make DarwinOS independently bootable so Windows is no longer required on the target PC.

The long-term standalone goal does **not** mean that macOS will run natively on bare metal. The intended design is that the PC boots DarwinOS directly, and DarwinOS provides the host environment and virtualization layer used to launch the macOS guest. Debian 13 minimal amd64 is the provisional host base, with QEMU/KVM as the intended accelerator; the boot chain, partition layout, update/recovery strategy, and physical-hardware compatibility remain open acceptance items.

## Stage A — Windows-hosted development and first macOS boot

### Milestone 0.1 — Launcher shell
- [x] Establish the public repository and project scope.
- [x] Add a minimal Qt Widgets application.
- [x] Add a Windows CI build.

### Milestone 0.2 — Configuration model
- [x] Define a versioned JSON VM configuration format.
- [x] Validate configuration and show clear errors.
- [x] Save and load VM configuration.
- [x] Add automated tests for validation and persistence.

### Milestone 0.3 — Multi-VM management
- [x] Give each VM a stable unique ID.
- [x] Store multiple VM configurations in one versioned collection.
- [x] Add create, select, edit, and delete operations.
- [x] Migrate the previous single-VM configuration without losing its settings.
- [x] Add tests for multiple VMs, duplicate names, and migration.

### Milestone 0.4 — Backend boundary
- [x] Define a backend-independent VM lifecycle state model.
- [x] Define a common virtualization backend interface.
- [x] Add a safe unavailable-backend implementation.
- [x] Route Start requests through the backend interface.
- [x] Test that an unavailable backend never claims a VM started or stopped.
- [x] Verify the complete Windows build and test suite in CI (Run #76).
- [ ] Implement a real backend only after confirming a supported host environment.

### Milestone 0.5 — Runtime lifecycle
- [x] Define the state machine, conflict rules, logging requirements, and crash-recovery policy in [runtime-lifecycle.md](runtime-lifecycle.md).
- [x] Add runtime snapshot model and versioned persistence with conservative crash recovery.
- [x] Add tests for active-state recovery and bounded log storage.
- [x] Add lifecycle coordinator with per-VM operation locking and operation IDs.
- [x] Define asynchronous backend completion so implementations do not block the UI thread.
- [x] Connect runtime state and timestamped logs to the Start/Stop UI controls.
- [x] Add fake-backend tests for successful start/stop and duplicate start prevention.
- [x] Add fake-backend tests for backend failures, backend-confirmed restart eligibility, and stale completions.
- [x] Verify the updated Windows build and test suite in CI (Run #76).

### Milestone 0.6 — Real backend integration
**Initial guest target: macOS 26 Tahoe.** macOS 27+ work is deferred until the macOS 26 installer boot, installation, and first boot have been verified on the target PC.
- [x] Research candidate backends and document the Windows/macOS target in [backend-selection.md](backend-selection.md).
- [x] Set initial host target to Windows 11 x86-64.
- [x] Add initial host capability detection (OS, architecture, Windows-visible CPU virtualization capability).
- [x] Detect QEMU executable, version, and whether the QEMU build advertises WHPX support.
- [x] Detect Windows Hypervisor Platform optional-feature state with enabled/disabled/unknown results (read-only DISM query).
- [ ] Confirm actual host CPU, Windows edition, RAM, and free storage.
- [x] Implement QEMU process and QMP lifecycle integration (process-level only; guest boot is not yet verified).
- [x] Add OVMF / OpenCore / system disk boot asset configuration and QEMU argument generation.
- [x] Add optional read-only macOS installer ISO CD-ROM attachment and persist its path.
- [x] Support raw and VHDX OpenCore/recovery EFI disks, attached read-only.
- [ ] Verify the Windows-hosted macOS 26 Recovery download, OpenCore picker, Recovery boot, and network installation on the target PC.
- [x] Add guided per-VM preparation of writable OVMF variables and a sparse qcow2 system disk.
- [x] Choose the baseline SMC architecture: rely on VirtualSMC in the supplied OpenCore environment and do not add QEMU isa-applesmc by default.
- [ ] Verify the supplied VirtualSMC/Lilu configuration and SMC behavior against the selected macOS release on a Windows host.
- [x] Set an initial named guest CPU profile (Haswell-noTSX) instead of the unrestricted max profile.
- [ ] Verify that the installed QEMU build exposes this model and can start it with WHPX and TCG on the target host.
- [ ] Verify OpenCore actually boots on the target host and reaches its picker.
- [ ] Verify the installer boots and displays the macOS 26 installer.
- [ ] Verify macOS installation and first boot on the target host.

### Milestone 0.7 — QEMU runtime and boot media
- [x] Launch QEMU asynchronously and manage it through QMP.
- [x] Keep process state separate from guest-boot verification.
- [x] Configure OVMF code/variables, OpenCore, and a writable qcow2 system disk.
- [x] Attach an optional macOS installer ISO in the intended boot order.
- [x] Prepare per-VM OVMF variables and qcow2 storage without overwriting existing files.
- [x] Add graphical display, USB keyboard/tablet, and user-mode networking for configured guests.
- [x] Validate configured boot assets before QEMU launch.
- [ ] Verify OpenCore picker, macOS 26 installer, installation, and first boot on the target Windows PC.

### Milestone 0.8 — Windows-host boot validation
- [ ] Record the actual Windows edition, CPU model/features, RAM, free storage, and QEMU version.
- [ ] Validate WHPX acceleration with the selected CPU feature profile.
- [ ] Verify the supplied OpenCore, VirtualSMC, and Lilu versions against macOS 26.
- [ ] Capture and document the first successful macOS 26 boot and installer workflow.
- [ ] Reassess macOS 27+ only after macOS 26 first boot is confirmed.

## Stage B — Make DarwinOS independently bootable (Windows-free target)

### Milestone 0.9 — Standalone architecture and feasibility
- [x] Define the standalone product boundary: DarwinOS boots directly on the PC and hosts the macOS VM; Windows is not required at runtime.
- [x] Compare a minimal Linux-based host, Buildroot-generated Linux, and a custom-kernel approach; record trade-offs in [standalone-architecture.md](standalone-architecture.md).
- [ ] Select the boot chain, partition layout, update/recovery strategy, and system-image format.
- [ ] Confirm the target PC's UEFI, CPU virtualization, GPU/display, storage, USB, and network support for the candidate host.
- [x] Define the initial shared-code versus Windows/Linux host-specific separation plan.
- [x] Record a provisional Linux/KVM backend direction; keep final backend validation open until the host image boots on target hardware.
- [x] Document shared components and host-specific components in [standalone-architecture.md](standalone-architecture.md).

### Milestone 0.10 — Bootable DarwinOS prototype
- [ ] Build a bootable installer or image that starts directly through the PC's UEFI without Windows.
- [ ] Bring up basic display, keyboard, storage, and network support on the target hardware.
- [ ] Start the DarwinOS user interface and persist basic system settings.
- [ ] Start and control a minimal test VM from the standalone host.
- [x] Add a manual Debian 13 live-image build and structural-validation workflow to free CI; keep physical hardware tests separate. See [standalone-image-pipeline.md](standalone-image-pipeline.md).
- [x] Add DarwinOS application packaging and automatic startup to the standalone image.
- [x] Complete the automated QEMU/TCG UEFI smoke test proving kernel, desktop-session, and DarwinOSLite startup (ISO build #34 / UEFI test #19, 2026-12-24).

### Milestone 0.11 — Standalone macOS VM runtime
- [x] Select Linux KVM only when the QEMU build and the current user's KVM API access are verified; otherwise retain TCG fallback.
- [x] Check host/cgroup available memory before QEMU launch and preserve a minimum host reserve.
- [ ] Port or implement the QEMU runtime backend for the selected standalone host.
- [ ] Reuse the VM configuration and lifecycle model without depending on Windows APIs or paths.
- [ ] Provide VM storage, EFI/OpenCore media selection, display, USB input, and networking.
- [ ] Validate the macOS 26 Recovery/OpenCore boot path from the standalone DarwinOS host.
- [ ] Install macOS 26 and verify first boot from the standalone host.

### Milestone 1.0 — Independent DarwinOS release
- [ ] Boot DarwinOS directly from the PC's UEFI with no Windows installation required.
- [ ] Provide a usable desktop/launcher and persistent VM management.
- [ ] Start, stop, and restart the macOS 26 guest from DarwinOS.
- [ ] Verify display, keyboard/mouse, storage, and network in the macOS guest.
- [ ] Document installation, upgrades, recovery, supported hardware, and known limitations.
- [ ] Publish a reproducible release image and automated build artifacts.

## Development and automation principles
- Keep Windows-hosted development useful as the first development stage, but do not mistake it for the final product.
- Prefer free GitHub Actions for builds, unit tests, static checks, asset validation, and QEMU/QMP smoke tests.
- Do not require a macOS guest boot in ordinary CI. Guest boot and hardware compatibility must be reported as unverified until tested on real target hardware.
- Make development workflows usable from a phone by keeping build, validation, and release preparation in GitHub Actions.
- Prioritize work that advances the next milestone; avoid adding unrelated APIs or features.

## Non-goals
- Claiming generic PC compatibility for macOS.
- Treating a successful QEMU process/QMP smoke test as proof that macOS booted.
- Building a custom hypervisor from scratch before validating whether an existing virtualization backend is suitable.
- Requiring Windows in the final standalone DarwinOS runtime.
