# DarwinOS custom-kernel roadmap

Status: experimental branch `feat/custom-kernel-prototype`, independent from the Debian 13 host pipeline.

## Design
The initial target is x86-64 UEFI. Limine is the boot protocol/bootloader, not the kernel. The kernel is freestanding C++ and will own CPU, memory, interrupt, driver, and process-management work. Existing Qt/QEMU host code is not assumed to run on this kernel.

## Milestones
### K0 — Kernel entry and boot protocol
- [x] Separate branch.
- [x] Freestanding x86-64 kernel entry.
- [x] Limine memory-map response and entries verified in UEFI smoke test.
- [ ] Limine framebuffer response layout and pixel format verified.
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
- The corrected request IDs in commit `258c70fa21e2e465b9613e58c35968884172aa5b` produced a valid memory-map response: the log printed `0x22` (34) entries.
- That run's framebuffer values were invalid (`width=0x320`, `height=0x1400`, `bpp=0`). The framebuffer structure had an extra `revision` field; the Limine framebuffer object begins with `address` and has no per-framebuffer revision.
- Commit `6f652dc4493b682767f04534cbb0e39a54588b92` fixes the framebuffer layout, includes the remaining ABI fields, and adds compile-time offset/size assertions. The follow-up Custom Kernel CI and UEFI run #8 are currently in progress; K0 remains open until valid framebuffer dimensions, pitch, bpp and RGB model are confirmed.
- K1 memory-management work remains blocked until the framebuffer ABI is verified and the memory-map parsing has dedicated validation tests.
