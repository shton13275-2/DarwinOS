[CmdletBinding()]
param(
    [string]$EfiSource,
    [string]$EfiDestination,
    [string]$OvmfCode,
    [string]$OvmfVarsTemplate,
    [string]$OpenCoreDisk,
    [string]$SystemDisk,
    [string]$OutputRoot = (Join-Path $env:LOCALAPPDATA "DarwinOS\Assets"),
    [ValidateRange(16, 4096)]
    [int]$DiskSizeGB = 128,
    [switch]$PrepareStorage,
    [switch]$CopyEfi,
    [switch]$SkipHostChecks
)
$ErrorActionPreference = "Stop"
$script:Failures = 0
$script:Warnings = 0
function Write-Check {
    param([ValidateSet("OK", "WARN", "FAIL", "INFO")][string]$Status, [string]$Message)
    $color = switch ($Status) { "OK" { "Green" } "WARN" { "Yellow" } "FAIL" { "Red" } default { "Cyan" } }
    Write-Host ("[{0}] {1}" -f $Status, $Message) -ForegroundColor $color
    if ($Status -eq "FAIL") { $script:Failures++ }
    if ($Status -eq "WARN") { $script:Warnings++ }
}
function Resolve-ExistingFile {
    param([string]$Path, [string]$Label)
    if ([string]::IsNullOrWhiteSpace($Path)) { Write-Check "WARN" "$Label is not specified."; return $null }
    $resolved = Resolve-Path -LiteralPath $Path -ErrorAction SilentlyContinue
    if (-not $resolved -or -not (Test-Path -LiteralPath $resolved.Path -PathType Leaf)) {
        Write-Check "FAIL" "$Label was not found: $Path"; return $null
    }
    Write-Check "OK" "$($Label): $($resolved.Path)"
    return $resolved.Path
}
Write-Host ""
Write-Host "DarwinOS Setup / Host preflight" -ForegroundColor Cyan
Write-Host "Target guest: macOS 26 Tahoe"
Write-Host ""
if (-not $SkipHostChecks) {
try {
    $os = Get-CimInstance Win32_OperatingSystem
    $cpu = Get-CimInstance Win32_Processor | Select-Object -First 1
    $computer = Get-CimInstance Win32_ComputerSystem
    Write-Check "INFO" "OS: $($os.Caption) ($($os.Version))"
    Write-Check "INFO" "CPU: $($cpu.Name)"
    Write-Check "INFO" "Logical processors: $($computer.NumberOfLogicalProcessors)"
    if ($cpu.VMMonitorModeExtensions -and $cpu.VirtualizationFirmwareEnabled) {
        Write-Check "OK" "CPU virtualization extensions are available and enabled in firmware."
    } elseif (-not $cpu.VirtualizationFirmwareEnabled) {
        Write-Check "FAIL" "Firmware virtualization is disabled or unavailable. Enable Intel VT-x/AMD-V in BIOS/UEFI, then rerun."
    } else { Write-Check "WARN" "CPU virtualization capability could not be confirmed." }
} catch { Write-Check "WARN" "Host diagnostics could not be completed: $($_.Exception.Message)" }

try {
    $dismOutput = (& dism.exe /Online /Get-FeatureInfo /FeatureName:HypervisorPlatform 2>&1 | Out-String)
    if ($dismOutput -match "State\s*:\s*Enabled") {
        Write-Check "OK" "Windows Hypervisor Platform optional feature is enabled."
    } elseif ($dismOutput -match "State\s*:\s*Disabled") {
        Write-Check "WARN" "Windows Hypervisor Platform optional feature is disabled."
    } else {
        Write-Check "WARN" "Windows Hypervisor Platform state could not be determined."
    }
} catch {
    Write-Check "WARN" "WHPX feature state query failed: $($_.Exception.Message)"
}
} else {
    Write-Check "INFO" "Host-specific BIOS/virtualization checks skipped (test mode)."
}

$qemu = Get-Command "qemu-system-x86_64.exe" -ErrorAction SilentlyContinue
if (-not $qemu) { $qemu = Get-Command "qemu-system-x86_64" -ErrorAction SilentlyContinue }
if ($qemu) {
    Write-Check "OK" "QEMU: $($qemu.Source)"
    try { $qemuVersion = (& $qemu.Source --version 2>&1 | Select-Object -First 1); Write-Check "INFO" "$qemuVersion" }
    catch { Write-Check "WARN" "QEMU version query failed." }
} else { Write-Check "WARN" "qemu-system-x86_64 was not found on PATH. Configure its path in DarwinOS or add it to PATH." }
$qemuImg = Get-Command "qemu-img.exe" -ErrorAction SilentlyContinue
if (-not $qemuImg) { $qemuImg = Get-Command "qemu-img" -ErrorAction SilentlyContinue }
if ($qemuImg) { Write-Check "OK" "qemu-img: $($qemuImg.Source)" }
elseif ($PrepareStorage) { Write-Check "FAIL" "qemu-img is required for -PrepareStorage but was not found on PATH." }
else { Write-Check "WARN" "qemu-img was not found on PATH. Storage preparation will be unavailable." }
$efiValidationPassed = $false
$ocvalidate = Get-Command "ocvalidate.exe" -ErrorAction SilentlyContinue
if (-not $ocvalidate) { $ocvalidate = Get-Command "ocvalidate" -ErrorAction SilentlyContinue }
if (-not [string]::IsNullOrWhiteSpace($EfiSource)) {
    $efiRoot = Resolve-Path -LiteralPath $EfiSource -ErrorAction SilentlyContinue
    if (-not $efiRoot -or -not (Test-Path -LiteralPath (Join-Path $efiRoot.Path "EFI\OC\config.plist") -PathType Leaf)) {
        Write-Check "FAIL" "EFI source must contain EFI\OC\config.plist: $EfiSource"
    } else {
        $configPath = Join-Path $efiRoot.Path "EFI\OC\config.plist"
        try {
            $xml = New-Object System.Xml.XmlDocument
            $xml.Load($configPath)
            if ($xml.DocumentElement.Name -ne "plist") { throw "Root XML element is not plist." }
            Write-Check "OK" "config.plist is well-formed XML."
            $efiValidationPassed = $true
        } catch { Write-Check "FAIL" "config.plist could not be parsed: $($_.Exception.Message)" }
        if ($ocvalidate) {
            $efiValidationPassed = $false
            & $ocvalidate.Source $configPath
            if ($LASTEXITCODE -eq 0) { Write-Check "OK" "ocvalidate passed."; $efiValidationPassed = $true }
            else { Write-Check "FAIL" "ocvalidate returned exit code $LASTEXITCODE." }
        } else {
            if ($CopyEfi) { $efiValidationPassed = $false; Write-Check "FAIL" "ocvalidate is required for -CopyEfi. Add the matching OpenCore Utilities directory to PATH." }
            else { Write-Check "WARN" "ocvalidate was not found on PATH. XML parsing is not a substitute for OpenCore schema validation." }
        }
    }
} elseif ($CopyEfi) { Write-Check "FAIL" "-CopyEfi requires -EfiSource." }
if ($CopyEfi) {
    if ([string]::IsNullOrWhiteSpace($EfiDestination)) { Write-Check "FAIL" "-CopyEfi requires -EfiDestination." }
    elseif ($efiValidationPassed) {
        $destination = Resolve-Path -LiteralPath $EfiDestination -ErrorAction SilentlyContinue
        if (-not $destination -or -not (Test-Path -LiteralPath $destination.Path -PathType Container)) {
            Write-Check "FAIL" "EFI destination does not exist: $EfiDestination"
        } else {
            $sourceEfi = Join-Path (Resolve-Path -LiteralPath $EfiSource).Path "EFI"
            if (-not (Test-Path -LiteralPath $sourceEfi -PathType Container)) { Write-Check "FAIL" "EfiSource must be the parent directory containing an EFI folder." }
            else {
                $targetEfi = Join-Path $destination.Path "EFI"
                if (Test-Path -LiteralPath $targetEfi) {
                    $backup = "$targetEfi.backup.$(Get-Date -Format 'yyyyMMdd-HHmmss')"
                    Copy-Item -LiteralPath $targetEfi -Destination $backup -Recurse
                    Write-Check "INFO" "Existing EFI backed up to: $backup"
                }
                Copy-Item -LiteralPath $sourceEfi -Destination $destination.Path -Recurse -Force
                Write-Check "OK" "EFI files copied to $targetEfi"
            }
        }
    } else { Write-Check "WARN" "EFI copy skipped because config.plist validation did not pass." }
}
if ($PrepareStorage) {
    $varsSource = Resolve-ExistingFile -Path $OvmfVarsTemplate -Label "OVMF_VARS template"
    if ($varsSource -and $qemuImg) {
        $vmDirectory = Join-Path $OutputRoot "macOS26"
        New-Item -ItemType Directory -Path $vmDirectory -Force | Out-Null
        $varsTarget = Join-Path $vmDirectory "OVMF_VARS.fd"
        $diskTarget = if ([string]::IsNullOrWhiteSpace($SystemDisk)) { Join-Path $vmDirectory "macOS26.qcow2" } else { $SystemDisk }
        $createdVars = $false
        try {
            if (-not (Test-Path -LiteralPath $varsTarget)) {
                Copy-Item -LiteralPath $varsSource -Destination $varsTarget
                $createdVars = $true
                Write-Check "OK" "Created per-VM OVMF variables: $varsTarget"
            } else { Write-Check "INFO" "Keeping existing OVMF variables; no overwrite: $varsTarget" }
            if (Test-Path -LiteralPath $diskTarget) { Write-Check "INFO" "Keeping existing system disk; no overwrite: $diskTarget" }
            else {
                $diskDirectory = Split-Path -Parent $diskTarget
                if ($diskDirectory) { New-Item -ItemType Directory -Path $diskDirectory -Force | Out-Null }
                & $qemuImg.Source create -f qcow2 $diskTarget ($DiskSizeGB.ToString() + "G")
                if ($LASTEXITCODE -ne 0) { throw "qemu-img exited with code $LASTEXITCODE." }
                Write-Check "OK" "Created sparse qcow2 system disk: $diskTarget"
            }
            $manifest = [ordered]@{ schemaVersion = 1; guest = "macOS 26 Tahoe"; ovmfCode = $OvmfCode; ovmfVars = $varsTarget; openCoreDisk = $OpenCoreDisk; systemDisk = $diskTarget; createdAt = (Get-Date).ToString("o") }
            $manifestPath = Join-Path $vmDirectory "darwinos-assets.json"
            $manifest | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $manifestPath -Encoding UTF8
            Write-Check "OK" "Wrote asset manifest: $manifestPath"
        } catch {
            if ($createdVars -and (Test-Path -LiteralPath $varsTarget)) { Remove-Item -LiteralPath $varsTarget -Force }
            Write-Check "FAIL" "Storage preparation failed: $($_.Exception.Message)"
        }
    } elseif (-not $varsSource) { Write-Check "FAIL" "Cannot prepare storage without an OVMF_VARS template." }
}
if (-not [string]::IsNullOrWhiteSpace($OvmfCode)) { [void](Resolve-ExistingFile -Path $OvmfCode -Label "OVMF_CODE") }
if (-not [string]::IsNullOrWhiteSpace($OpenCoreDisk)) { [void](Resolve-ExistingFile -Path $OpenCoreDisk -Label "OpenCore disk") }
if (-not [string]::IsNullOrWhiteSpace($SystemDisk)) {
    if (Test-Path -LiteralPath $SystemDisk -PathType Leaf) { Write-Check "OK" "System disk: $SystemDisk" }
    else { Write-Check "WARN" "System disk does not exist yet: $SystemDisk" }
}
Write-Host ""
Write-Host ("Finished: {0} failure(s), {1} warning(s)." -f $script:Failures, $script:Warnings)
if ($script:Failures -gt 0) { exit 1 }
exit 0
