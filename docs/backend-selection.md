# Backend selection research (Milestone 0.6)

## Decision status

**Guest OS decision: macOS. No real backend is selected yet.** The project owner confirmed macOS as the first and primary guest OS on 2026-12-23. The actual host machine must still be confirmed before adding a backend. Do not report VM execution as supported until a real-host test succeeds.

## Findings

### QEMU on Windows

QEMU supports Windows Hypervisor Platform (WHPX) acceleration on x86-64 and Arm64 Windows hosts. WHPX must be enabled as a Windows feature. QEMU also provides a JSON-based QEMU Machine Protocol (QMP), which is suitable for a controller to query VM status and request lifecycle operations.

This makes QEMU + WHPX a reasonable *candidate* for running supported non-macOS guest systems on a compatible Windows host. It is not evidence that macOS can be run on an ordinary Windows PC.

References:
- QEMU WHPX: https://www.qemu.org/docs/master/system/whpx.html
- QEMU system emulation and accelerators: https://www.qemu.org/docs/master/system/introduction.html
- QMP specification: https://www.qemu.org/docs/master/interop/qmp-spec.html
- QMP reference: https://www.qemu.org/docs/master/interop/qemu-qmp-ref.html

### Hyper-V

Microsoft documents Hyper-V as available on Windows 11 Pro and Enterprise (not Windows 11 Home), with a 64-bit CPU, SLAT, VM monitor extensions, firmware virtualization enabled, and sufficient memory. This is a host-edition and hardware gate, not a universal option for every Windows PC.

Reference:
- https://learn.microsoft.com/en-us/windows-server/virtualization/hyper-v/get-started/install-hyper-v
- https://learn.microsoft.com/en-us/windows-server/virtualization/hyper-v/host-hardware-requirements

### macOS guest restriction

Apple's macOS software license is specifically for Apple-branded systems. The current agreement describes virtualization rights for additional macOS instances on an Apple-branded computer that is already running macOS, subject to stated purposes and conditions. Oracle's VirtualBox documentation also notes that macOS guest support is experimental and that Apple's hardware and license restrictions continue to apply.

Therefore, a Windows-hosted QEMU/WHPX backend must not be presented as a supported route to running macOS on non-Apple hardware. If macOS is the required guest, the project must first establish an Apple-branded Mac host and then evaluate a supported virtualization approach on that host.

References:
- https://www.apple.com/legal/sla/docs/macOS27.pdf
- https://docs.oracle.com/en/virtualization/virtualbox/7.1/user/BasicConcepts.html

## Provisional architecture

Keep `VirtualizationBackend` independent of the selected hypervisor. A future QEMU backend, if the host/guest scope permits it, should:

1. Detect the QEMU executable and report its version.
2. Detect the required host accelerator (WHPX on Windows) without assuming it exists.
3. Validate VM configuration and required disk/boot files before launch.
4. Launch QEMU asynchronously and retain the process identity.
5. Use QMP for status queries and lifecycle control rather than parsing human-readable monitor output.
6. Treat process exit, QMP disconnect, and guest shutdown as distinct events.
7. Never claim a guest is stopped until the backend has verified the QEMU process is no longer active.
8. Keep backend logs bounded and redact secrets or sensitive paths where appropriate.

This is a design outline only; no QEMU process integration is implemented by this document.

## Required decision gates

- [x] Confirm the intended guest OS for the first real-VM milestone: macOS.
- [ ] Confirm the actual host OS edition and CPU architecture.
- [ ] Confirm firmware virtualization and the selected accelerator are available.
- [ ] If the guest is macOS, confirm an Apple-branded Mac host and review the license for the exact macOS version.
- [ ] Select the backend only after the above facts are known.
- [ ] Add capability detection and actionable setup diagnostics before enabling Start.

## Current recommendation

Do not implement a hypervisor from scratch. Preserve the backend abstraction and defer real integration until the decision gates are satisfied. If the first goal is simply to validate VM lifecycle on Windows with a supported non-macOS guest, QEMU + WHPX is the leading candidate. If the first goal remains macOS, host selection—not more Windows-side VM code—is the blocking decision. The guest OS is now confirmed as macOS; the host is still unknown.
