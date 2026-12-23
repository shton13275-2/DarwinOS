# Windows-only macOS 26 Recovery media

## What this creates

The Windows workflow downloads Apple's macOS Tahoe online Recovery image with OpenCore's `macrecovery`. It does **not** create a full offline installer ISO. The downloaded `BaseSystem.dmg` and `BaseSystem.chunklist` are placed beside the OpenCore EFI files on a small GPT/FAT32 VHDX disk. OpenCore loads the recovery DMG; the Recovery environment downloads the rest of macOS during installation, so the VM must have working network access.

## 1. Download OpenCorePkg and Python

1. Install Python 3 for Windows and make sure the Python launcher `py` is available in Command Prompt.
2. Download the latest stable OpenCorePkg release from [Acidanthera OpenCorePkg Releases](https://github.com/acidanthera/OpenCorePkg/releases).
3. Extract the ZIP, for example to `C:\\DarwinOS\\OpenCorePkg`.
4. Open `Utilities\\macrecovery` inside the extracted folder.

## 2. Download the Tahoe 26 Recovery image

Open Command Prompt in the `Utilities\\macrecovery` directory and run:

```bat
macrecovery.bat -b Mac-CFF7D910A743CAAF -m 00000000000000000 -os latest download
```

The Tahoe entry is maintained in the upstream OpenCore recovery URL list. When the download completes, check that this folder exists:

```text
Utilities\\macrecovery\\com.apple.recovery.boot\\
  BaseSystem.dmg
  BaseSystem.chunklist
```

Keep both files together. Do not rename one without the other.

References:
- [OpenCore macrecovery README](https://github.com/acidanthera/OpenCorePkg/blob/master/Utilities/macrecovery/README.md)
- [Upstream Tahoe recovery command](https://github.com/acidanthera/OpenCorePkg/blob/master/Utilities/macrecovery/recovery_urls.txt)
- [Dortania Windows installer guide](https://dortania.github.io/OpenCore-Install-Guide/installer-guide/windows-install.html)

## 3. Prepare the OpenCore EFI folder

1. Open `X64\\EFI` in the extracted OpenCorePkg.
2. Use that `EFI` directory as the starting point for the disk.
3. Configure `EFI\\OC\\config.plist` for DarwinOS's QEMU virtual hardware. Do not assume the sample configuration is ready to boot.
4. Ensure `EFI\\OC\\Drivers` contains a compatible HFS+ driver (commonly `HfsPlus.efi`) and that the driver is enabled in `config.plist`. The Recovery DMG may not load without HFS+ support.
5. Add a VirtualSMC setup compatible with the target macOS version to the OpenCore configuration. DarwinOS does not add a second QEMU AppleSMC device.

## 4. Create a 2 GB VHDX using Windows DiskPart

Back up any important files first. The commands below create a new VHDX file; they do not format your Windows system disk. Run Command Prompt as Administrator and adjust the output path if needed.

Start DiskPart:

```bat
diskpart
```

Then enter these commands one at a time:

```text
create vdisk file="C:\\DarwinOS\\OpenCore-Recovery.vhdx" maximum=2048 type=expandable
select vdisk file="C:\\DarwinOS\\OpenCore-Recovery.vhdx"
attach vdisk
convert gpt
create partition efi size=512
format fs=fat32 quick label=OCRECOVERY
assign letter=R
exit
```

If the parent folder does not exist, create it first in Explorer. If drive letter R is already in use, choose another unused letter and substitute it in the copy commands below.

## 5. Copy OpenCore and Recovery files

In Command Prompt, adjust the OpenCorePkg path if you extracted it somewhere else:

```bat
robocopy "C:\\DarwinOS\\OpenCorePkg\\X64\\EFI" "R:\\EFI" /E
robocopy "C:\\DarwinOS\\OpenCorePkg\\Utilities\\macrecovery\\com.apple.recovery.boot" "R:\\com.apple.recovery.boot" /E
```

Check that the VHDX contains both `R:\\EFI\\BOOT\\BOOTx64.efi` and `R:\\com.apple.recovery.boot\\BaseSystem.dmg` plus its chunklist. Do not detach the VHDX until the copies finish.

Detach it:

```bat
diskpart
select vdisk file="C:\\DarwinOS\\OpenCore-Recovery.vhdx"
detach vdisk
exit
```

The VHDX is now ready to be selected as DarwinOS's **OpenCore + Recovery disk**. Do not select `BaseSystem.dmg` in the optional installer ISO field.

## 6. Configure DarwinOS

Set these paths in VM Settings:

- OVMF code: `OVMF_CODE.fd`
- Per-VM OVMF variables: a writable copy of `OVMF_VARS.fd`
- OpenCore + Recovery disk: `OpenCore-Recovery.vhdx`
- macOS system disk: a writable qcow2 disk (start with 100 GiB)
- Installer ISO: leave empty for this Recovery workflow

DarwinOS attaches the VHDX as a read-only boot disk, followed by the writable macOS system disk. The Recovery environment needs the configured virtual NIC and outbound network access to download the full macOS installation payload.

## Limitations and validation

- This is Apple's online Recovery flow, not a full offline installer ISO.
- The downloaded recovery image may be updated by Apple's catalog when `-os latest` is used.
- OpenCore's `config.plist`, drivers, and Kext versions must match the virtual machine and macOS 26.
- The VHDX attachment and generated QEMU arguments are testable in Windows CI; actual OpenCore picker visibility, Recovery boot, network access, installation, and first boot must still be verified on the target PC.
