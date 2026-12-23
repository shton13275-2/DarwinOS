# Windows setup automation

DarwinOS provides a read-only host preflight and optional asset preparation/copy helper for Windows PowerShell.

## 1. Run host checks and validate an existing EFI tree

Open PowerShell in the repository root:

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\scripts\Setup-DarwinOS.ps1 -EfiSource "S:\"
```

The source directory must contain an `EFI\OC\config.plist` file. The script checks the Windows/CPU virtualization flags, queries the Windows Hypervisor Platform optional feature, detects QEMU and qemu-img on PATH, parses config.plist as XML, and runs `ocvalidate` when it is available on PATH.

XML parsing is only a syntax check. It does not replace OpenCore schema validation. Add the directory containing the matching OpenCore release's `ocvalidate.exe` to PATH before running the script to get the full validation.

## 2. Prepare per-VM storage

```powershell
.\scripts\Setup-DarwinOS.ps1 -PrepareStorage `
  -OvmfVarsTemplate "C:\Path\To\OVMF_VARS.fd" `
  -OvmfCode "C:\Path\To\OVMF_CODE.fd" `
  -OpenCoreDisk "C:\Path\To\OpenCore.vhdx" `
  -DiskSizeGB 128
```

This creates a per-VM OVMF variables copy and a sparse qcow2 system disk under `%LOCALAPPDATA%\DarwinOS\Assets\macOS26`, then writes `darwinos-assets.json`. Existing variables and disk files are never overwritten. If qcow2 creation fails, a variables file newly created by that invocation is removed.

## 3. Copy a validated EFI tree to a mounted EFI partition

First prepare a staging directory whose layout is `EFI\OC\config.plist`, and make sure `ocvalidate.exe` is on PATH. Then run:

```powershell
.\scripts\Setup-DarwinOS.ps1 -EfiSource "C:\DarwinOS\EFI-Staging" -EfiDestination "S:\" -CopyEfi
```

If an `EFI` directory already exists at the destination, it is copied to a timestamped backup before the new directory is copied. The script never formats or repartitions a disk and never changes BIOS/UEFI settings.

## Important limitations

- BIOS/UEFI virtualization switches cannot be reliably changed by this script. If firmware virtualization is disabled, enable Intel VT-x/AMD-V in firmware setup manually.
- Enabling the Windows Hypervisor Platform feature is not performed automatically; the script only reports its state.
- The helper does not generate or rewrite OpenCore config.plist settings. It validates the supplied configuration and copies the EFI tree only when validation passes.
- The asset manifest is a handoff record, not an automatic import into the DarwinOS VM database. Select the generated paths in the existing VM Settings dialog.
- A successful setup run does not prove that OpenCore or macOS 26 boots.

## EFI and Recovery asset validation (pre-boot)

The repository includes `scripts/validate-darwinos-assets.py` for checking user-supplied boot assets without starting QEMU or booting a guest. It checks the expected EFI files, parses OpenCore's `config.plist`, verifies configured UEFI driver files and enabled Kernel/Add kext bundle directories, and checks that both macOS Recovery files are present and non-empty.

Example (run from the repository root after mounting the EFI volume and extracting Recovery files):

```powershell
python scripts/validate-darwinos-assets.py --efi-root E:\\ --recovery-root C:\\DarwinOS\\com.apple.recovery.boot --report artifacts\\assets-report.json
```

The EFI root is the mounted volume root containing the `EFI` directory. The Recovery root is the directory containing `BaseSystem.dmg` and `BaseSystem.chunklist`. If an input is omitted, it is marked `skipped`; use `--require-efi` or `--require-recovery` to make that input mandatory. CI runs unit tests against synthetic fixtures, not the developer's private EFI or Recovery files.

This is a structural presence/config-reference check only. It does not validate Apple chunklist contents, code signatures, driver/kext compatibility, OpenCore semantics with `ocvalidate`, or actual guest boot. No macOS guest is started.
