# QEMU runtime integration (Milestone 0.7)

DarwinOS now has a process-level QEMU backend. It discovers qemu-system-x86_64, launches it asynchronously without a shell, negotiates QMP, checks query-status, and stops through QMP quit. WHPX is selected only when the host probe confirms QEMU build support and the Windows Hypervisor Platform feature is enabled; otherwise TCG is used for diagnostics.

Important: this first milestone starts a minimal headless machine with no disk, installer ISO, or macOS firmware. Runtime Running means the QEMU process and virtual CPU are running, not that macOS has booted. The next milestone adds virtual disk and boot-media configuration.


## UEFI boot assets (Milestone 0.8)

The QEMU backend can optionally receive four explicit boot assets: read-only OVMF code, writable OVMF variables, a raw OpenCore EFI disk image, and a writable qcow2 macOS system disk. When all four paths are supplied, the backend validates that each is an existing file before starting QEMU and attaches them as pflash plus devices on the Q35 machine's built-in ICH9 AHCI controller (the `ide.0`–`ide.5` ports); it does not add a second AHCI controller. The OpenCore disk is first in boot order. When boot assets are configured, QEMU uses its default graphical display backend with standard VGA so the OpenCore picker and installer UI can be visible; the no-assets QMP smoke-test mode remains headless. With no boot assets configured, the original minimal headless QMP smoke-test mode remains unchanged.

The OVMF variables file must be a per-VM writable copy, not the shared firmware template. This milestone does not download firmware, create disk images, install OpenCore, configure Apple-specific devices, or claim that macOS boots; those are separate setup and compatibility tasks.


## Safe per-VM asset provisioning

The asset provisioner can copy an OVMF variables template into a VM-specific writable file. It creates the parent directory, writes through a temporary file, and refuses to overwrite an existing VM variables file. Each VM must receive its own copy; do not point multiple VMs at one writable variables file.

The provisioner can also invoke `qemu-img create -f qcow2` asynchronously to create a sparse system disk. The requested size is constrained to 16–4096 GiB. It creates the image under a temporary name and publishes it only after qemu-img succeeds, refusing to replace an existing destination. The application still needs to collect the firmware template, qemu-img path, VM directory, and disk size and persist the resulting per-VM paths before this provisioning flow can be exposed in the manager UI.


## Per-VM configuration and launcher integration

Each VM configuration now persists its own four boot asset paths: OVMF code, writable OVMF variables, OpenCore raw disk, and macOS qcow2 system disk. The VM Settings dialog exposes file pickers for these paths, and QEMU validates and uses the selected VM's paths at launch. This avoids a single global firmware/disk selection being accidentally shared across multiple VM definitions.

Existing configuration files remain compatible: missing boot-asset fields load as empty paths, preserving the original headless QMP diagnostic mode. A partially configured set is rejected with a specific missing-file error instead of starting with an incomplete firmware layout.

The provisioner is currently a reusable backend utility; the settings dialog selects already-created assets. A guided "create VM storage" workflow that automatically invokes the provisioner and discovers/downloads firmware and OpenCore is still pending.


## Installer media and graphical guest display (Milestone 0.9)

An optional installer ISO path is persisted per VM and attached as a read-only SATA CD-ROM. Its boot index follows OpenCore and precedes the writable system disk. A configured boot-asset set uses `-display default -vga std` to expose the guest framebuffer in a separate QEMU window; the minimal no-assets process smoke test remains `-display none`. The configured guest also receives a QEMU xHCI USB controller, USB keyboard, and USB tablet so the picker and installer can be interacted with. The selected QEMU build must include a working display backend and the listed devices. This is only display and media wiring: OpenCore picker visibility, installer boot, and macOS installation still require host-side verification.


## Guest network connectivity (Milestone 0.10)

When the full boot-asset set is configured, QEMU attaches an Intel E1000-compatible `e1000-82545em` virtual NIC to a user-mode network backend (`-netdev user`). This provides outbound NAT connectivity for recovery and installer workflows without requiring a host bridge or administrator-level network configuration. The no-assets headless QMP smoke-test mode remains unchanged and does not receive a virtual NIC. Actual macOS driver recognition, DHCP, DNS, and installer connectivity still require host-side verification; this configuration alone does not prove network access inside the guest.
