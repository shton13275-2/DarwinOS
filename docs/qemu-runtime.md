# QEMU runtime integration (Milestone 0.7)

DarwinOS now has a process-level QEMU backend. It discovers qemu-system-x86_64, launches it asynchronously without a shell, negotiates QMP, checks query-status, and stops through QMP quit. WHPX is selected only when the host probe confirms QEMU build support and the Windows Hypervisor Platform feature is enabled; otherwise TCG is used for diagnostics.

Important: this first milestone starts a minimal headless machine with no disk, installer ISO, or macOS firmware. Runtime Running means the QEMU process and virtual CPU are running, not that macOS has booted. The next milestone adds virtual disk and boot-media configuration.
