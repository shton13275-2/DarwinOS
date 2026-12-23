# QEMU runtime integration (Milestone 0.7)

DarwinOS now has a process-level QEMU backend. It discovers qemu-system-x86_64, launches it asynchronously without a shell, negotiates QMP, checks query-status, and stops through QMP quit. WHPX is selected only when the host probe confirms QEMU build support and the Windows Hypervisor Platform feature is enabled; otherwise TCG is used for diagnostics.

Important: this first milestone starts a minimal headless machine with no disk, installer ISO, or macOS firmware. Runtime Running means the QEMU process and virtual CPU are running, not that macOS has booted. The next milestone adds virtual disk and boot-media configuration.


## UEFI boot assets (Milestone 0.8)

The QEMU backend can optionally receive four explicit boot assets: read-only OVMF code, writable OVMF variables, a raw OpenCore EFI disk image, and a writable qcow2 macOS system disk. When all four paths are supplied, the backend validates that each is an existing file before starting QEMU and attaches them as pflash plus two SATA disks. The OpenCore disk is first in boot order. With no boot assets configured, the original minimal headless QMP smoke-test mode remains unchanged.

The OVMF variables file must be a per-VM writable copy, not the shared firmware template. This milestone does not download firmware, create disk images, install OpenCore, configure Apple-specific devices, or claim that macOS boots; those are separate setup and compatibility tasks.
