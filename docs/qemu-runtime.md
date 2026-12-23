# QEMU runtime integration (Milestone 0.7)

DarwinOS now has a process-level QEMU backend. It discovers qemu-system-x86_64, launches it asynchronously without a shell, negotiates QMP, checks query-status, and stops through QMP quit. WHPX is selected only when the host probe confirms QEMU build support and the Windows Hypervisor Platform feature is enabled; otherwise TCG is used for diagnostics.

Important: this first milestone starts a minimal headless machine with no disk, installer ISO, or macOS firmware. Runtime Running means the QEMU process and virtual CPU are running, not that macOS has booted. The next milestone adds virtual disk and boot-media configuration.


## UEFI boot assets (Milestone 0.8)

The QEMU backend can optionally receive four explicit boot assets: read-only OVMF code, writable OVMF variables, a raw OpenCore EFI disk image, and a writable qcow2 macOS system disk. When all four paths are supplied, the backend validates that each is an existing file before starting QEMU and attaches them as pflash plus devices on the Q35 machine's built-in ICH9 AHCI controller (the `ide.0`–`ide.5` ports); it does not add a second AHCI controller. The OpenCore disk is first in boot order. When boot assets are configured, QEMU uses its default graphical display backend with standard VGA so the OpenCore picker and installer UI can be visible; the no-assets QMP smoke-test mode remains headless. With no boot assets configured, the original minimal headless QMP smoke-test mode remains unchanged.

The OVMF variables file must be a per-VM writable copy, not the shared firmware template. This milestone does not download firmware, create disk images, install OpenCore, configure Apple-specific devices, or claim that macOS boots; those are separate setup and compatibility tasks.


## Safe per-VM asset provisioning

The asset provisioner can copy an OVMF variables template into a VM-specific writable file. It creates the parent directory, writes through a temporary file, and refuses to overwrite an existing VM variables file. Each VM must receive its own copy; do not point multiple VMs at one writable variables file.

The provisioner can also invoke `qemu-img create -f qcow2` asynchronously to create a sparse system disk. The requested size is constrained to 16–4096 GiB. It creates the image under a temporary name and publishes it only after qemu-img succeeds, refusing to replace an existing destination. The VM Settings dialog now exposes a “Prepare storage” action. It collects the OVMF variables template and qemu-img executable, creates the per-VM variables copy and sparse system disk, and fills their paths into the dialog. The user must still save the VM settings to persist those paths.


## Per-VM configuration and launcher integration

Each VM configuration now persists its own four boot asset paths: OVMF code, writable OVMF variables, OpenCore raw disk, and macOS qcow2 system disk. The VM Settings dialog exposes file pickers for these paths, and QEMU validates and uses the selected VM's paths at launch. This avoids a single global firmware/disk selection being accidentally shared across multiple VM definitions.

Existing configuration files remain compatible: missing boot-asset fields load as empty paths, preserving the original headless QMP diagnostic mode. A partially configured set is rejected with a specific missing-file error instead of starting with an incomplete firmware layout.

The settings dialog can prepare the writable OVMF variables file and system qcow2 disk for the selected VM. OVMF code, OpenCore media, and the installer ISO remain user-selected assets; automatic downloading or building of firmware/OpenCore is intentionally not part of this workflow.


## Installer media and graphical guest display (Milestone 0.9)

An optional installer ISO path is persisted per VM and attached as a read-only SATA CD-ROM. Its boot index follows OpenCore and precedes the writable system disk. A configured boot-asset set uses `-display default -vga std` to expose the guest framebuffer in a separate QEMU window; the minimal no-assets process smoke test remains `-display none`. The configured guest also receives a QEMU xHCI USB controller, USB keyboard, and USB tablet so the picker and installer can be interacted with. The selected QEMU build must include a working display backend and the listed devices. This is only display and media wiring: OpenCore picker visibility, installer boot, and macOS installation still require host-side verification.


## Guest network connectivity (Milestone 0.10)

When the full boot-asset set is configured, QEMU attaches an Intel E1000-compatible `e1000-82545em` virtual NIC to a user-mode network backend (`-netdev user`). This provides outbound NAT connectivity for recovery and installer workflows without requiring a host bridge or administrator-level network configuration. The no-assets headless QMP smoke-test mode remains unchanged and does not receive a virtual NIC. Actual macOS driver recognition, DHCP, DNS, and installer connectivity still require host-side verification; this configuration alone does not prove network access inside the guest.


## Apple SMC and modern macOS compatibility

The current QEMU command line does not yet add an Apple SMC device. QEMU provides an x86 `isa-applesmc` model, but it requires an OSK value and its upstream implementation is intentionally limited. Current reports against recent macOS releases describe SMC key enumeration requests that the upstream model does not implement; this can cause repeated guest-side retries and high CPU use. Therefore DarwinOS must not silently enable this device or claim it is sufficient for current macOS releases. The SMC strategy must be validated against the exact QEMU build and target macOS version. OpenCore-side VirtualSMC is another component to evaluate, but its presence alone is not yet verified in a bootable OpenCore image.

The current `-cpu max` setting is also provisional. It exposes a QEMU/host-dependent CPU feature set and is not a verified macOS CPU identity. Do not replace it with a fixed legacy model without knowing the target Intel CPU generation and checking WHPX/TCG behavior. The next compatibility step is to record the host CPU model and QEMU version, then select and test a stable guest CPU model/feature profile together with the OpenCore configuration.

Useful upstream references: [QEMU q35 emulated configuration](https://github.com/qemu/qemu/blob/master/docs/config/q35-emulated.cfg), [QEMU system manual](https://www.qemu.org/docs/master/system/qemu-manpage.html), and [QEMU Apple SMC compatibility discussion](https://github.com/dockur/macos/issues/583).
