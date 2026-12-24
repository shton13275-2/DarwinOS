$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$setupScript = Join-Path $repoRoot "scripts/Setup-DarwinOS.ps1"
$prepareScript = Join-Path $repoRoot "scripts/Prepare-macOS26.ps1"
$pwsh = (Get-Command pwsh -ErrorAction Stop).Source
$tempRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("DarwinOS-Setup-CI-" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $tempRoot -Force | Out-Null

function Invoke-Setup {
    param([string[]]$Arguments)
    & $pwsh -NoLogo -NoProfile -NonInteractive -File $setupScript @Arguments | Out-Host
    return $LASTEXITCODE
}

try {
    Write-Host "Test 1: PowerShell parser"
    $tokens = $null
    $parseErrors = $null
    [void][System.Management.Automation.Language.Parser]::ParseFile($setupScript, [ref]$tokens, [ref]$parseErrors)
    if ($parseErrors.Count -gt 0) {
        $parseErrors | ForEach-Object { Write-Error $_.Message }
        throw "Setup script contains PowerShell syntax errors."
    }
    $prepareTokens = $null
    $prepareParseErrors = $null
    [void][System.Management.Automation.Language.Parser]::ParseFile($prepareScript, [ref]$prepareTokens, [ref]$prepareParseErrors)
    if ($prepareParseErrors.Count -gt 0) {
        $prepareParseErrors | ForEach-Object { Write-Error $_.Message }
        throw "macOS 26 preparation script contains PowerShell syntax errors."
    }
    Write-Host "PASS: PowerShell syntax for setup and macOS 26 preparation"



    $validRoot = Join-Path $tempRoot "valid"
    $validConfigDir = Join-Path $validRoot "EFI/OC"
    New-Item -ItemType Directory -Path $validConfigDir -Force | Out-Null
    @'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict/></plist>
'@ | Set-Content -LiteralPath (Join-Path $validConfigDir "config.plist") -Encoding UTF8

    Write-Host "Test 2: valid EFI config"
    $code = Invoke-Setup @("-SkipHostChecks", "-EfiSource", $validRoot)
    if ($code -ne 0) { throw "Valid EFI fixture should pass; exit code was $code." }
    Write-Host "PASS: valid config.plist accepted"

    $invalidRoot = Join-Path $tempRoot "invalid"
    $invalidConfigDir = Join-Path $invalidRoot "EFI/OC"
    New-Item -ItemType Directory -Path $invalidConfigDir -Force | Out-Null
    "<plist><dict></plist>" | Set-Content -LiteralPath (Join-Path $invalidConfigDir "config.plist") -Encoding UTF8

    Write-Host "Test 3: malformed EFI config"
    $code = Invoke-Setup @("-SkipHostChecks", "-EfiSource", $invalidRoot)
    if ($code -eq 0) { throw "Malformed config.plist must fail." }
    Write-Host "PASS: malformed config.plist rejected"

    Write-Host "Test 4: EFI copy requires OpenCore schema validator"
    $destination = Join-Path $tempRoot "destination"
    New-Item -ItemType Directory -Path $destination -Force | Out-Null
    $code = Invoke-Setup @("-SkipHostChecks", "-EfiSource", $validRoot, "-EfiDestination", $destination, "-CopyEfi")
    if ($code -eq 0) { throw "EFI copy must fail closed when ocvalidate is unavailable." }
    if (Test-Path -LiteralPath (Join-Path $destination "EFI")) {
        throw "EFI files were copied despite missing ocvalidate."
    }
    Write-Host "PASS: EFI copy safely blocked without ocvalidate"

    Write-Host "All DarwinOS setup automation tests passed."
}
finally {
    Remove-Item -LiteralPath $tempRoot -Recurse -Force -ErrorAction SilentlyContinue
}

# The final test intentionally expects a non-zero child exit code; do not leak it as this suite's exit code.
exit 0
