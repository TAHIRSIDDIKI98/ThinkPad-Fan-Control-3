<#
.SYNOPSIS
    Builds, tests, verifies static CRT hygiene, and packages TPFanCtrl3 Release EXE, Installer (if Inno Setup is present), ZIP + SHA-256 checksums.
.EXAMPLE
    .\packaging\Build-ReleaseCandidate.ps1 -Version "3.1.0" -Arch x64
#>
[CmdletBinding()]
param(
    [string]$Version = "3.1.0",
    [ValidateSet("x64", "ARM64")]
    [string]$Arch = "x64",
    [switch]$SkipTests
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
Push-Location $RepoRoot

try {
    # Ensure CMake is reachable if installed in default location
    $cmakeDefault = "C:\Program Files\CMake\bin"
    if (-not (Get-Command cmake -ErrorAction SilentlyContinue) -and (Test-Path $cmakeDefault)) {
        $env:PATH = "$cmakeDefault;$env:PATH"
    }

    if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
        throw "CMake >= 3.25 was not found on PATH. Install CMake or run from Developer PowerShell."
    }

    $preset = if ($Arch -eq "ARM64") { "arm64-release" } else { "x64-release" }
    $buildDir = Join-Path $RepoRoot "build\$($Arch.ToLower())"
    $exePath = Join-Path $buildDir "Release\TPFanCtrl3.exe"

    Write-Host "==> Configuring CMake preset '$preset' (C++26 /MT)..." -ForegroundColor Cyan
    & cmake --preset $preset
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed ($LASTEXITCODE)." }

    Write-Host "==> Building Release ($Arch) cleanly..." -ForegroundColor Cyan
    & cmake --build --preset $preset --clean-first
    if ($LASTEXITCODE -ne 0) { throw "CMake build failed ($LASTEXITCODE)." }

    if (-not $SkipTests -and $Arch -eq "x64") {
        Write-Host "==> Running ctest suite..." -ForegroundColor Cyan
        & ctest --test-dir $buildDir -C Release --output-on-failure
        if ($LASTEXITCODE -ne 0) { throw "ctest failed ($LASTEXITCODE)." }
    }

    if (-not (Test-Path $exePath)) {
        throw "Expected binary not found: $exePath"
    }

    # Verify static /MT CRT linkage and dynamic d3dcompiler loading if dumpbin is available
    $dumpbin = Get-Command dumpbin.exe -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty Source
    if (-not $dumpbin) {
        $dumpbin = Get-ChildItem "C:\Program Files*\Microsoft Visual Studio" -Recurse -Filter "dumpbin.exe" -ErrorAction SilentlyContinue |
                   Where-Object { $_.FullName -match "Hostx64\\x64" } |
                   Select-Object -First 1 -ExpandProperty FullName
    }

    if ($dumpbin) {
        Write-Host "==> Verifying /MT static CRT and dynamic shader DLL hygiene via dumpbin..." -ForegroundColor Cyan
        $deps = & $dumpbin /dependents $exePath | Out-String
        $forbidden = @("VCRUNTIME140.dll", "VCRUNTIME140_1.dll", "MSVCP140.dll", "ucrtbase.dll", "d3dcompiler_47.dll")
        foreach ($dll in $forbidden) {
            if ($deps -match [regex]::Escape($dll)) {
                throw "Binary hygiene verification FAILED: $exePath depends on $dll!"
            }
        }
        Write-Host "    PASS: Zero forbidden VC runtime or static d3dcompiler DLLs found." -ForegroundColor Green
    } else {
        Write-Warning "dumpbin.exe not found on PATH; run 'dumpbin /dependents $exePath' manually before releasing."
    }

    $distRoot = Join-Path $RepoRoot "dist"
    $archLower = $Arch.ToLower()
    $pkgName = "TPFanCtrl3-v$Version-win-$archLower"
    $stageDir = Join-Path $distRoot $pkgName
    $zipPath = Join-Path $distRoot "$pkgName.zip"
    $standaloneName = if ($Arch -eq "ARM64") { "TPFanCtrl3-arm64.exe" } else { "TPFanCtrl3.exe" }
    $standaloneDistExe = Join-Path $distRoot $standaloneName
    $hashFile = Join-Path $distRoot "SHA256SUMS.txt"

    if (Test-Path $stageDir) { Remove-Item $stageDir -Recurse -Force }
    if (Test-Path $zipPath) { Remove-Item $zipPath -Force }
    New-Item -ItemType Directory -Path $stageDir -Force | Out-Null

    Copy-Item $exePath (Join-Path $stageDir "TPFanCtrl3.exe")
    Copy-Item $exePath $standaloneDistExe -Force
    Copy-Item (Join-Path $RepoRoot "LICENSE") (Join-Path $stageDir "LICENSE.txt")
    if (Test-Path (Join-Path $RepoRoot "release-notes.md")) {
        Copy-Item (Join-Path $RepoRoot "release-notes.md") (Join-Path $stageDir "RELEASE-NOTES.md")
    }
    Copy-Item (Join-Path $PSScriptRoot "Install-TPFanCtrl3.ps1") (Join-Path $stageDir "Install-TPFanCtrl3.ps1")
    Copy-Item (Join-Path $PSScriptRoot "Uninstall-TPFanCtrl3.ps1") (Join-Path $stageDir "Uninstall-TPFanCtrl3.ps1")

    @"
TPFanCtrl3 v$Version ($Arch) - Release Package
=================================================

Quick Portable Run (No Install Required):
  1. Double-click TPFanCtrl3.exe and click Yes on the Windows UAC prompt.
     The app always asks for administrator rights because fan control talks to
     the embedded controller; Windows shows the prompt once per launch.
  2. On first launch the Setup Wizard lets you verify your ThinkPad profile,
     enable "Start with Windows" (scheduled task, no UAC prompt on sign-in),
     and open the PawnIO installer link if direct EC control is not yet active.
  3. First run writes TPFanControl.ini next to the exe.

For Direct EC Fan Control and the RPM Tachometer (recommended):
  Install PawnIO 2.2 or newer from an elevated terminal:
       winget install namazso.PawnIO
  PawnIO ships the required EC modules (LpcThinkpadEC.bin, LpcACPIEC.bin) in
  C:\Program Files\PawnIO\ - nothing needs to be copied by hand.
  Start TPFanCtrl3.exe afterwards; the status bar shows the live EC port pair,
  model verification status, watchdog state, and real RPM.
  Without PawnIO the app still starts and shows temperatures, but it cannot
  drive the fan (the fallback WMI tier has no fan write path).

Full System Installation (Program Files + Start Menu + Optional Auto-Start/Service):
  1. Use TPFanCtrl3-$Version-setup.exe (recommended), OR open elevated PowerShell:
       powershell -ExecutionPolicy Bypass -File .\Install-TPFanCtrl3.ps1
     (Add -InstallService to register the headless Session-0 Windows Service.)

Windows SmartScreen:
  Unsigned builds may show "Windows protected your PC" on first launch.
  Click "More info" -> "Run anyway", or verify SHA256SUMS.txt first.

Uninstall:
  Use Windows Settings -> Installed Apps (if installed via setup.exe), or run:
  powershell -ExecutionPolicy Bypass -File .\Uninstall-TPFanCtrl3.ps1
"@ | Set-Content -Path (Join-Path $stageDir "INSTALL.txt") -Encoding UTF8

    Compress-Archive -Path "$stageDir\*" -DestinationPath $zipPath -CompressionLevel Optimal

    # Optionally build Inno Setup installer if ISCC.exe is installed
    $setupExe = $null
    $iscc = Get-Command iscc.exe -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty Source
    if (-not $iscc -and (Test-Path "C:\Program Files (x86)\Inno Setup 6\ISCC.exe")) {
        $iscc = "C:\Program Files (x86)\Inno Setup 6\ISCC.exe"
    }
    # winget's default per-user install does not add ISCC.exe to PATH.
    $isccPerUser = Join-Path $env:LOCALAPPDATA "Programs\Inno Setup 6\ISCC.exe"
    if (-not $iscc -and (Test-Path $isccPerUser)) {
        $iscc = $isccPerUser
    }
    $issFile = Join-Path $PSScriptRoot "TPFanCtrl3.iss"
    if ($iscc -and (Test-Path $issFile)) {
        Write-Host "==> Building Inno Setup installer ($Arch)..." -ForegroundColor Cyan
        & $iscc "/DVersion=$Version" "/DArch=$archLower" "/DSourceExe=$exePath" "/O$distRoot" $issFile
        if ($LASTEXITCODE -ne 0) { throw "Inno Setup compilation failed ($LASTEXITCODE)." }
        $expectedSetup = if ($Arch -eq "ARM64") { "TPFanCtrl3-$Version-setup-arm64.exe" } else { "TPFanCtrl3-$Version-setup.exe" }
        $candidateSetup = Join-Path $distRoot $expectedSetup
        if (Test-Path $candidateSetup) {
            $setupExe = $candidateSetup
        }
    } else {
        Write-Warning "Inno Setup (ISCC.exe) not found; skipping setup.exe packaging."
    }

    $hashLines = @()
    $standaloneHash = (Get-FileHash $standaloneDistExe -Algorithm SHA256).Hash.ToLowerInvariant()
    $zipHash = (Get-FileHash $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
    $hashLines += "$standaloneHash  $standaloneName"
    $hashLines += "$zipHash  $pkgName.zip"
    if ($setupExe) {
        $setupHash = (Get-FileHash $setupExe -Algorithm SHA256).Hash.ToLowerInvariant()
        $hashLines += "$setupHash  $(Split-Path $setupExe -Leaf)"
    }
    $hashLines | Set-Content -Path $hashFile -Encoding ASCII

    Write-Host ""
    Write-Host "Release package built successfully:" -ForegroundColor Green
    Write-Host "  Standalone : $standaloneDistExe"
    Write-Host "  Archive    : $zipPath"
    if ($setupExe) { Write-Host "  Installer  : $setupExe" }
    Write-Host "  Checksums  : $hashFile"
}
finally {
    Pop-Location
}
