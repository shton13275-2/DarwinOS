# DarwinOS custom-kernel roadmap

Status: experimental branch `feat/custom-kernel-prototype`, independent from the Debian 13 host pipeline.

## Design
The initial target is x86-64 UEFI. Limine is the boot protocol/bootloader, not the kernel. The kernel is freestanding C++ and will own CPU, memory, interrupt, driver, and process-management work. Existing Qt/QEMU host code is not assumed to run on this kernel.

## Milestones
### K0 — Kernel entry and boot protocol
- [x] Separate branch.
- [x] Freestanding x86-64 kernel entry.
- [ ] Limine framebuffer and memory-map responses verified (request layout fix committed; awaiting UEFI retest).
- [x] COM1 diagnostics and boot-ready marker.
- [x] ELF build and static validation in CI.
- [x] UEFI bootable ISO with pinned Limine release.
- [x] QEMU/OVMF boot and serial assertion for `DARWINOS_KERNEL_READY`.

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
- GitHub Actions run [#6](https://github.com/shton13275-2/DarwinOS/actions/runs/51505977278) successfully built the ISO and booted it with QEMU/OVMF. The serial log contained `DARWINOS_KERNEL_ENTRY`, `Limine protocol: ready`, and `DARWINOS_KERNEL_READY`.
- The same log reported `Framebuffer unavailable` and `Memory map unavailable`. The cause was an incorrect request layout: Framebuffer and Memory Map request IDs omitted the two common-magic words and used `id[2]` instead of `id[4]`.
- Commit `258c70fa21e2e465b9613e58c35968884172aa5b` corrects both request layouts and IDs to match the current Limine protocol header. A fresh UEFI run must verify non-null responses before K0 is complete.
- K1 memory-management work remains blocked until the memory-map response is verified and safely parsed.
