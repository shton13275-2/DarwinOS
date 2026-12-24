[CmdletBinding(SupportsShouldProcess = $true, ConfirmImpact = "Medium")]
param(
    [string]$OutputRoot = (Join-Path $env:LOCALAPPDATA "DarwinOS\Assets\macOS26"),
    [string]$OpenCoreRoot,
    [string]$PythonPath,
    [ValidatePattern('^\d+\.\d+\.\d+$')]
    [string]$OpenCoreVersion = "1.0.8",
    [string]$BoardId = "Mac-CFF7D910A743CAAF",
    [string]$MachineId = "00000000000000000"
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

function Write-Step {
    param([string]$Message)
    Write-Host ("[DarwinOS] " + $Message) -ForegroundColor Cyan
}

function Resolve-Python {
    if ($PythonPath) {
        $candidate = Get-Command $PythonPath -ErrorAction SilentlyContinue
        if ($candidate) { return $candidate.Source }
        if (Test-Path -LiteralPath $PythonPath -PathType Leaf) {
            return (Resolve-Path -LiteralPath $PythonPath).Path
        }
        throw "Python executable was not found: $PythonPath"
    }

    foreach ($name in @("py.exe", "python.exe", "python3.exe")) {
        $candidate = Get-Command $name -ErrorAction SilentlyContinue
        if ($candidate) { return $candidate.Source }
    }
    throw "Python 3 was not found. Install Python 3 or pass -PythonPath."
}

function Test-RecoveryPair {
    param([string]$Directory)
    $dmg = Join-Path $Directory "BaseSystem.dmg"
    $chunklist = Join-Path $Directory "BaseSystem.chunklist"
    $hasDmg = Test-Path -LiteralPath $dmg -PathType Leaf
    $hasChunklist = Test-Path -LiteralPath $chunklist -PathType Leaf

    if ($hasDmg -xor $hasChunklist) {
        throw "A partial Recovery download already exists at '$Directory'. Existing files were preserved; inspect or move that directory before retrying."
    }
    if ($hasDmg -and $hasChunklist) {
        if ((Get-Item -LiteralPath $dmg).Length -le 0 -or (Get-Item -LiteralPath $chunklist).Length -le 0) {
            throw "An empty Recovery file exists at '$Directory'. Existing files were preserved."
        }
        return $true
    }
    return $false
}

if ([string]::IsNullOrWhiteSpace($OutputRoot)) {
    throw "OutputRoot cannot be empty."
}
if ($BoardId -notmatch '^Mac-[A-Fa-f0-9]{16}$') {
    throw "BoardId must look like Mac- followed by 16 hexadecimal characters."
}
if ($MachineId -notmatch '^[A-Za-z0-9]{1,32}$') {
    throw "MachineId contains unsupported characters."
}

$output = [System.IO.Path]::GetFullPath($OutputRoot)
$openCoreDestination = Join-Path $output "OpenCore-$OpenCoreVersion-RELEASE"
$recoveryDestination = Join-Path $output "com.apple.recovery.boot"

Write-Step "Target: macOS 26 Tahoe online Recovery"
Write-Step "Output: $output"

if (-not (Test-Path -LiteralPath $output -PathType Container)) {
    if ($PSCmdlet.ShouldProcess($output, "Create DarwinOS asset directory")) {
        New-Item -ItemType Directory -Path $output -Force | Out-Null
    } else {
        Write-Step "WhatIf: output directory creation skipped."
        return
    }
}

if ($OpenCoreRoot) {
    $openCorePath = (Resolve-Path -LiteralPath $OpenCoreRoot -ErrorAction Stop).Path
} else {
    $openCorePath = $openCoreDestination
    $macrecoveryCandidate = Join-Path $openCorePath "Utilities\macrecovery\macrecovery.py"
    if (-not (Test-Path -LiteralPath $macrecoveryCandidate -PathType Leaf)) {
        if (Test-Path -LiteralPath $openCorePath) {
            throw "OpenCore destination exists but does not contain Utilities\macrecovery\macrecovery.py. It was not overwritten: $openCorePath"
        }

        $archive = Join-Path $output "OpenCore-$OpenCoreVersion-RELEASE.zip"
        $staging = Join-Path $output (".OpenCore-staging-" + [guid]::NewGuid().ToString("N"))
        $url = "https://github.com/acidanthera/OpenCorePkg/releases/download/$OpenCoreVersion/OpenCore-$OpenCoreVersion-RELEASE.zip"

        if ($PSCmdlet.ShouldProcess($openCoreDestination, "Download and extract official OpenCorePkg $OpenCoreVersion")) {
            try {
                Write-Step "Downloading official OpenCorePkg $OpenCoreVersion..."
                Invoke-WebRequest -Uri $url -OutFile $archive
                if ((Get-Item -LiteralPath $archive).Length -le 0) {
                    throw "OpenCore release archive is empty."
                }
                Expand-Archive -LiteralPath $archive -DestinationPath $staging
                $stagedMacrecovery = Join-Path $staging "Utilities\macrecovery\macrecovery.py"
                if (-not (Test-Path -LiteralPath $stagedMacrecovery -PathType Leaf)) {
                    throw "Downloaded OpenCore archive does not contain the expected macrecovery.py."
                }
                Move-Item -LiteralPath $staging -Destination $openCoreDestination
                Write-Step "OpenCorePkg extracted to $openCoreDestination"
            } finally {
                if (Test-Path -LiteralPath $staging) {
                    Remove-Item -LiteralPath $staging -Recurse -Force
                }
                if (Test-Path -LiteralPath $archive) {
                    Remove-Item -LiteralPath $archive -Force
                }
            }
        } else {
            Write-Step "WhatIf: OpenCore download skipped."
            return
        }
    }
}

$macrecovery = Join-Path $openCorePath "Utilities\macrecovery\macrecovery.py"
if (-not (Test-Path -LiteralPath $macrecovery -PathType Leaf)) {
    throw "macrecovery.py was not found under OpenCore root: $openCorePath"
}

if (Test-RecoveryPair -Directory $recoveryDestination) {
    Write-Step "Recovery image and chunklist already exist; reusing them without downloading."
} else {
    if ($PSCmdlet.ShouldProcess($recoveryDestination, "Download macOS 26 Recovery from Apple using OpenCore macrecovery")) {
        $python = Resolve-Python
        New-Item -ItemType Directory -Path $recoveryDestination -Force | Out-Null
        Write-Step "Running macrecovery.py for Tahoe (latest catalog)..."
        Push-Location $output
        try {
            & $python $macrecovery -b $BoardId -m $MachineId -os latest download
            $downloadExitCode = $LASTEXITCODE
        } finally {
            Pop-Location
        }
        if ($downloadExitCode -ne 0) {
            throw "macrecovery.py failed with exit code $downloadExitCode. Any partial files were preserved for inspection."
        }

        # macrecovery writes into the current directory's com.apple.recovery.boot.
        if (-not (Test-RecoveryPair -Directory $recoveryDestination)) {
            throw "macrecovery.py finished but BaseSystem.dmg and BaseSystem.chunklist were not both found."
        }
        Write-Step "Recovery files downloaded and basic size checks passed."
    } else {
        Write-Step "WhatIf: Recovery download skipped."
        return
    }
}

Write-Step "Preparation complete. No EFI partition was formatted, no config.plist was edited, and no VM disk was overwritten."
Write-Step "Next: validate the supplied EFI tree with scripts/validate-darwinos-assets.py and the matching ocvalidate."
