# DarwinOS custom kernel prototype

This is an experimental, independent kernel track. It does not replace the Debian-based standalone host and does not change existing launcher branches.

## Initial target
- x86-64 UEFI boot through the Limine protocol.
- Freestanding C++ kernel ELF with no hosted C++ runtime.
- COM1 serial diagnostics.
- Limine framebuffer and memory-map discovery.
- A deliberate halt after reporting readiness. This is bring-up code, not a usable OS yet.

Build with `bash scripts/build-kernel.sh`; output: `build/kernel/kernel.elf`.

## Limitations
No physical/virtual memory manager, IDT, scheduler, userspace, storage/filesystem, PCI, USB, network, audio, GPU driver, or QEMU/KVM host support exists yet. The framebuffer is only cleared to a dark background; there is no text renderer.

Initial CI validates the x86-64 ELF and retained Limine request sections. A successful ELF build is not proof of a successful boot.
