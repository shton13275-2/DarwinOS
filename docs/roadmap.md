# Roadmap

## Milestone 0.1 — Launcher shell
- [x] Establish the public repository and project scope.
- [x] Add a minimal Qt Widgets application.
- [x] Add a Windows CI build.

## Milestone 0.2 — Configuration model
- [x] Define a versioned JSON VM configuration format.
- [x] Validate configuration and show clear errors.
- [x] Save and load VM configuration.
- [x] Add automated tests for validation and persistence.

## Milestone 0.3 — Multi-VM management
- [x] Give each VM a stable unique ID.
- [x] Store multiple VM configurations in one versioned collection.
- [x] Add create, select, edit, and delete operations.
- [x] Migrate the previous single-VM configuration without losing its settings.
- [x] Add tests for multiple VMs, duplicate names, and migration.

## Milestone 0.4 — Backend boundary
- [x] Define a backend-independent VM lifecycle state model.
- [x] Define a common virtualization backend interface.
- [x] Add a safe unavailable-backend implementation.
- [x] Route Start requests through the backend interface.
- [x] Test that an unavailable backend never claims a VM started or stopped.
- [x] Verify the complete Windows build and test suite in CI (Run #76).
- [ ] Implement a real backend only after confirming a supported host environment.

## Milestone 0.5 — Runtime lifecycle
- [x] Define the state machine, conflict rules, logging requirements, and crash-recovery policy in [runtime-lifecycle.md](runtime-lifecycle.md).
- [x] Add runtime snapshot model and versioned persistence with conservative crash recovery.
- [x] Add tests for active-state recovery and bounded log storage.
- [x] Add lifecycle coordinator with per-VM operation locking and operation IDs.
- [x] Define asynchronous backend completion so implementations do not block the UI thread.
- [x] Connect runtime state and timestamped logs to the Start/Stop UI controls.
- [x] Add fake-backend tests for successful start/stop and duplicate start prevention.
- [x] Add fake-backend tests for backend failures, backend-confirmed restart eligibility, and stale completions.
- [x] Verify the updated Windows build and test suite in CI (Run #76).

## Milestone 0.6 — Real backend integration

**Initial guest release: macOS 26 Tahoe.** The first boot-validation milestone targets macOS 26 only. macOS 27+ work is deferred until macOS 26 installer boot, installation, and first boot have been verified on the target Windows host.
- [x] Research candidate backends and document the Windows/macOS target in [backend-selection.md](backend-selection.md).
- [x] Set initial host target to Windows 11 x86-64.
- [x] Add initial host capability detection (OS, architecture, Windows-visible CPU virtualization capability).
- [x] Detect QEMU executable, version, and whether the QEMU build advertises WHPX support.
- [x] Detect Windows Hypervisor Platform optional-feature state with enabled/disabled/unknown results (read-only DISM query).
- [ ] Confirm actual host CPU, Windows edition, RAM, and free storage.
- [x] Implement QEMU process and QMP lifecycle integration (process-level only; guest boot is not yet supported).
- [x] Add OVMF / OpenCore / system disk boot asset configuration and QEMU argument generation.
- [x] Add optional read-only macOS installer ISO CD-ROM attachment and persist its path.
- [x] Support raw and VHDX OpenCore/recovery EFI disks, attached read-only.
- [ ] Verify the Windows-only macOS 26 Recovery download, OpenCore picker, Recovery boot, and network installation on the target PC.
- [x] Add guided per-VM preparation of writable OVMF variables and a sparse qcow2 system disk.
- [x] Choose the baseline SMC architecture: rely on VirtualSMC in the supplied OpenCore environment and do not add QEMU `isa-applesmc` by default.
- [ ] Verify the supplied VirtualSMC/Lilu configuration and SMC behavior against the selected macOS release on a Windows host.
- [x] Set an initial named guest CPU profile (`Haswell-noTSX`) instead of the unrestricted `max` profile.\n- [ ] Verify that the installed QEMU build exposes this model and can start it with WHPX and TCG on the target host.
- [ ] Verify OpenCore actually boots on the target host and reaches its picker.
- [ ] Verify the installer ISO boots and displays the macOS installer.
- [ ] Verify macOS installation and first boot on the target host.

## Milestone 0.7 — QEMU runtime and boot media
- [x] Launch QEMU asynchronously and manage it through QMP.
- [x] Keep process state separate from guest-boot verification.
- [x] Configure OVMF code/variables, OpenCore, and a writable qcow2 system disk.
- [x] Attach an optional macOS installer ISO in the intended boot order.
- [x] Prepare per-VM OVMF variables and qcow2 storage without overwriting existing files.
- [x] Add graphical display, USB keyboard/tablet, and user-mode networking for configured guests.
- [x] Validate configured boot assets before QEMU launch.
- [ ] Verify OpenCore picker, macOS 26 installer, installation, and first boot on the target Windows PC.

## Milestone 0.8 — Host-specific boot validation
- [ ] Record the actual Windows edition, CPU model/features, RAM, free storage, and QEMU version.
- [ ] Validate WHPX acceleration with the selected CPU feature profile.
- [ ] Verify the supplied OpenCore, VirtualSMC, and Lilu versions against macOS 26.
- [ ] Capture and document the first successful macOS 26 boot and installer workflow.
- [ ] Reassess macOS 27+ only after macOS 26 first boot is confirmed.

## Non-goals
- Reimplementing Apple's boot security or bypassing platform protections.
- Claiming generic PC compatibility for macOS.
- Building a new hypervisor before validating whether an existing backend is suitable.
