# DarwinOS custom-kernel roadmap

Status: experimental branch `feat/custom-kernel-prototype`, independent from the Debian 13 host pipeline.

## Design
The initial target is x86-64 UEFI. Limine is the boot protocol/bootloader, not the kernel. The kernel is freestanding C++ and will own CPU, memory, interrupt, driver, and process-management work. Existing Qt/QEMU host code is not assumed to run on this kernel.

## Milestones
### K0 — Kernel entry and boot protocol
- [x] Separate branch.
- [x] Freestanding x86-64 kernel entry.
- [x] Limine framebuffer and memory-map requests.
- [x] COM1 diagnostics and boot-ready marker.
- [x] ELF build and static validation in CI.
- [ ] UEFI bootable ISO with pinned Limine release.
- [ ] QEMU/OVMF boot and serial assertion for `DARWINOS_KERNEL_READY`.

### K1 — CPU and memory
- [ ] Define entry/ABI and kernel stack contract.
- [ ] Normalize UEFI memory map.
- [ ] Physical page-frame allocator.
- [ ] Virtual memory and page-table management.
- [ ] Kernel heap with alignment/bounds tests.
- [ ] GDT, IDT, exception handlers, panic diagnostics.

### K2 — Interrupts and scheduling
- [ ] APIC timer and interrupt routing.
- [ ] Cooperative then preemptive scheduler.
- [ ] SMP only after single-core stability.

### K3 — Devices and storage
- [ ] PCI enumeration.
- [ ] Framebuffer text console.
- [ ] Storage and read-only initial filesystem.
- [ ] USB keyboard support.
- [ ] Networking after interrupt/storage stability.

### K4 — Userspace
- [ ] Syscall ABI and user/kernel boundary.
- [ ] Load a minimal userspace program.
- [ ] Process isolation and minimal service manager.
- [ ] Port a launcher after the runtime foundation exists.

### K5 — Virtualization feasibility
- [ ] Evaluate VMX and IOMMU on target hardware.
- [ ] Validate VMX operation in isolation.
- [ ] Decide whether to port a proven hypervisor/runtime or build a minimal VMM.
- [ ] Do not claim macOS 26 support before CPU virtualization, interrupts, memory, devices, and guest firmware are verified.

## Rules
- Keep this branch isolated; do not merge into the Debian host branch without an explicit integration decision.
- Every milestone needs reproducible CI and tests.
- QEMU TCG boot proves kernel bring-up only, not physical compatibility or VMX/KVM support.
- Prefer small subsystems with deterministic tests; avoid unrelated API additions.
## Current verification note (2026-12-24)
- The kernel ELF and bootable ISO build successfully in GitHub Actions.
- The previous OVMF smoke test did not reach the kernel: firmware rejected the optical boot entry with `Access Denied`, and no `DARWINOS_KERNEL_ENTRY` marker was emitted.
- The UEFI workflow now uses the plain OVMF code image in stateless mode with SMM disabled, avoiding a pre-enrolled Secure Boot variable store. This is a test-harness change, not proof that the kernel boots; rerun `Custom Kernel UEFI Boot Test` manually and require all three serial markers before closing K0.
- Keep K1 memory-management work blocked until K0 boot is reproducibly verified.
