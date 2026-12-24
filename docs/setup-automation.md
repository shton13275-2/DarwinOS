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


## OpenCore schema validation with ocvalidate

The asset validator can additionally run the `ocvalidate` executable from the same OpenCore release as the EFI being checked:

```powershell
python scripts/validate-darwinos-assets.py `
  --efi-root E:\ `
  --ocvalidate C:\OpenCore-1.0.8-RELEASE\Utilities\ocvalidate\ocvalidate.exe `
  --report artifacts\assets-report.json
```

The `opencore-schema` report check records the validator output and fails the overall result when `ocvalidate` returns a non-zero exit code or cannot be run. Always use the validator shipped with the matching OpenCore version; newer validators may reject older configurations.

GitHub Actions downloads the official OpenCore 1.0.8 release and runs its `ocvalidate.exe` against that release's own `Docs/Sample.plist`. This verifies the official validator toolchain in CI. It does **not** validate a developer's private EFI unless that EFI is explicitly supplied to the local command above. No private EFI or Recovery files are uploaded, and no guest OS is booted.


## Validate a standalone config.plist

You can validate a config file without copying or mounting the complete EFI volume:

```powershell
python scripts/validate-darwinos-assets.py `
  --config-plist "C:\DarwinOS\config.plist" `
  --require-config `
  --ocvalidate "C:\OpenCore-1.0.8-RELEASE\Utilities\ocvalidate\ocvalidate.exe" `
  --report "artifacts\opencore-schema-report.json"
```

Use an `ocvalidate` executable from the exact same OpenCore release as the EFI configuration. The report contains the plist parse result and the schema validator's output. GitHub Actions exercises this same Python command against the official release's bundled Sample.plist and uploads its JSON report. No private user configuration is uploaded.

## Config diagnostics and privacy

When a config.plist is parsed, the validator also reports structural diagnostics for the main OpenCore sections, duplicate ACPI/kext/driver paths, and enabled-entry counts. For example, an ACPI -> Add list whose entries are all disabled is reported as a warning, not an automatic failure: whether those entries should be enabled depends on the target hardware and configuration.

For the macOS 26 Recovery path, it also reports whether OpenRuntime.efi and an HFS+ driver (HfsPlus.efi or OpenHfsPlus.efi) are enabled, whether VirtualSMC.kext and its Lilu dependency are enabled, and whether a SystemProductName is configured. These are readiness hints only: the validator cannot establish that the actual binaries match the OpenCore release, that the SMBIOS choice matches the selected QEMU CPU, or that the guest will boot. The report only states whether SystemProductName is present and never emits its value or any PlatformInfo identifiers.

Warnings do not fail the validation command; malformed plist data and failed schema validation still do. The JSON summary includes counts and an explicit `platformInfoIdentifiersRedacted` flag. It never copies PlatformInfo serial numbers, MLB, ROM, or UUID values into the report. The validator is diagnostic only and does not modify config.plist.


## Download macOS 26 Recovery assets and OpenCore tools

The first acquisition step is automated by `scripts/Prepare-macOS26.ps1`. It downloads the pinned official OpenCorePkg release (1.0.8) when it is not already present, then runs the bundled `Utilities/mac­recovery` tool to request the Tahoe latest Recovery catalog from Apple.

Preview the operations first:

```powershell
.\scripts\Prepare-macOS26.ps1 -WhatIf
```

Run the preparation:

```powershell
.\scripts\Prepare-macOS26.ps1
```

If OpenCorePkg is already extracted, reuse it without downloading:

```powershell
.\scripts\Prepare-macOS26.ps1 -OpenCoreRoot "C:\OpenCore-1.0.8-RELEASE"
```

The default Tahoe Recovery board identifier follows the current OpenCore install guide. You can override it with `-BoardId` and `-MachineId` when using a different Recovery catalog. Python 3 is required; use `-PythonPath` to select a specific interpreter.

The script reuses a complete non-empty Recovery pair and refuses to overwrite an incomplete pair or an existing OpenCore destination. It does not format or mount disks, copy EFI files, edit `config.plist`, create VM disks, or start QEMU. It downloads online Recovery media, not a complete offline installer; the Recovery guest still needs network connectivity to retrieve the remaining installer components.

After acquisition, validate the supplied EFI and Recovery directories with `scripts/validate-darwinos-assets.py`, and use `ocvalidate` from the exact same OpenCore release as the EFI files. The download's existence and size checks are not cryptographic verification and do not prove bootability.
