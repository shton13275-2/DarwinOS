# Backend selection research (Milestone 0.6)

## Decision status

**Initial guest target: macOS 26 Tahoe. Host target: Windows 11 on x86-64.** macOS 27+ is deferred until the macOS 26 installer and first boot have been validated. The project treats the licensing question as resolved; it is not an implementation gate and will not be reopened in routine engineering work. The actual VM host hardware and Windows edition still need to be confirmed before selecting the final acceleration profile. The QEMU process/QMP backend and boot-media argument generation are implemented, but do not report macOS execution as supported until a real-host guest boot test succeeds.

## Findings

### QEMU on Windows

QEMU supports Windows Hypervisor Platform (WHPX) acceleration on supported Windows hosts. WHPX must be enabled as a Windows optional feature. QEMU also provides a JSON-based QEMU Machine Protocol (QMP), which is suitable for a controller to query VM status and request lifecycle operations.

QEMU + WHPX is the leading Windows-host backend candidate. However, WHPX only accelerates CPU virtualization; it does not by itself establish that a particular macOS version, virtual hardware profile, firmware, graphics path, or installer will boot successfully. That compatibility must be tested separately. QEMU's TCG mode may be useful for limited diagnostics where hardware acceleration is unavailable, but it is not a substitute for acceptable performance.

References:
- QEMU WHPX: https://www.qemu.org/docs/master/system/whpx.html
- QEMU system emulation and accelerators: https://www.qemu.org/docs/master/system/introduction.html
- QMP specification: https://www.qemu.org/docs/master/interop/qmp-spec.html
- QMP reference: https://www.qemu.org/docs/master/interop/qemu-qmp-ref.html

### Windows host requirements

The first implementation target is Windows 11 x86-64. Host checks must distinguish:
- CPU architecture and hardware virtualization exposure.
- Windows Hypervisor Platform optional-feature state.
- QEMU executable availability and version.
- Available memory and free storage for the VM.

Do not infer that WHPX is installed merely because CPU virtualization is exposed to Windows. Do not infer that Hyper-V is available on every Windows edition. Report each check independently and provide a clear setup action when a requirement is missing.

## Provisional architecture

Keep `VirtualizationBackend` independent of the selected hypervisor. A future QEMU backend should:

1. Detect the QEMU executable and report its version.
2. Detect WHPX availability on Windows without assuming it exists.
3. Validate VM configuration and required disk/boot files before launch.
4. Launch QEMU asynchronously and retain the process identity.
5. Use QMP for status queries and lifecycle control rather than parsing human-readable monitor output.
6. Treat process exit, QMP disconnect, and guest shutdown as distinct events.
7. Never claim a guest is stopped until the backend has verified the QEMU process is no longer active.
8. Keep backend logs bounded and redact secrets or sensitive paths where appropriate.

The current process-level runtime, OVMF/OpenCore/system-disk wiring, installer ISO attachment, guided storage preparation, USB input, display, and user-mode networking are tracked in [qemu-runtime.md](qemu-runtime.md). These are implementation capabilities, not proof of a successful macOS boot.

## Required implementation gates

- [x] Confirm the intended guest OS for the first real-VM milestone: macOS.
- [x] Set the initial host target: Windows 11 x86-64.
- [x] Detect Windows Hypervisor Platform availability.
- [x] Detect QEMU installation and version.
- [ ] Confirm the actual host CPU, Windows edition, RAM, and free storage.
- [x] Implement process-level QEMU and QMP lifecycle integration (guest boot remains unverified).
- [ ] Verify macOS boot compatibility on the target host and selected QEMU machine configuration.

## Current recommendation

Do not implement a hypervisor from scratch. Preserve the backend abstraction and use QEMU as the first backend candidate for the Windows target. The immediate engineering work is now host-specific validation: record the installed QEMU version and actual CPU/Windows edition, validate the provisional `Haswell-noTSX` named CPU profile under WHPX, then verify the supplied OpenCore/VirtualSMC environment reaches its picker and boots the macOS 26 installer. Keep macOS 27+ deferred until macOS 26 has completed installation and first boot.

## Standalone DarwinOS host direction

The Windows-hosted QEMU/WHPX backend is the first development stage, not the final product architecture. The long-term target is a directly UEFI-bootable DarwinOS host that does not require Windows and runs the macOS guest as a VM.

A separate provisional architecture decision is documented in [standalone-architecture.md](standalone-architecture.md). The current recommendation is a minimal Debian 13 amd64 host with QEMU/KVM for the first standalone prototype. KVM is the Linux acceleration path; WHPX remains Windows-only. This recommendation is provisional until the image, KVM, host devices, and UI are tested on the target PC.

Keep the shared VM configuration, lifecycle controller, QMP handling, and portable validation separate from host-specific WHPX/DISM/Windows process code and Linux KVM/systemd/device code. Do not assume that the existing Windows QEMU arguments can be reused unchanged on Linux.
