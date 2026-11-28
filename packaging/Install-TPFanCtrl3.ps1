<#
.SYNOPSIS
    Installs TPFanCtrl3.exe into Program Files, creates a Start Menu shortcut, and optionally installs the Session-0 Service.
.EXAMPLE
    powershell -ExecutionPolicy Bypass -File .\Install-TPFanCtrl3.ps1
    powershell -ExecutionPolicy Bypass -File .\Install-TPFanCtrl3.ps1 -InstallService -EnableAutoStart
#>
[CmdletBinding()]
param(
    [string]$InstallDir = "$env:ProgramFiles\TPFanCtrl3",
    [switch]$InstallService,
    [switch]$CreateDesktopShortcut,
    [switch]$EnableAutoStart
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw "Install-TPFanCtrl3.ps1 must be run from an Administrator PowerShell prompt."
}

$sourceExe = Join-Path $PSScriptRoot "TPFanCtrl3.exe"
if (-not (Test-Path $sourceExe)) {
    $fallbackExe = Join-Path $PSScriptRoot "..\build\x64\Release\TPFanCtrl3.exe"
    if (Test-Path $fallbackExe) {
        $sourceExe = (Resolve-Path $fallbackExe).Path
    } else {
        throw "TPFanCtrl3.exe not found next to Install-TPFanCtrl3.ps1. Build or extract the Release Candidate first."
    }
}

# Stop existing service/process safely so BIOS 0x80 control is restored before replacing binary
$svc = Get-Service -Name "TPFanCtrl3" -ErrorAction SilentlyContinue
if ($svc -and $svc.Status -eq "Running") {
    Write-Host "==> Stopping running TPFanCtrl3 service..." -ForegroundColor Yellow
    Stop-Service -Name "TPFanCtrl3" -Force
    $svc.WaitForStatus("Stopped", [TimeSpan]::FromSeconds(10))
}

$runningProcs = Get-Process -Name "TPFanCtrl3" -ErrorAction SilentlyContinue
if ($runningProcs) {
    throw "TPFanCtrl3.exe is currently running. Please exit it from the system tray first so it restores BIOS fan control cleanly."
}

New-Item -ItemType Directory -Path $InstallDir -Force | Out-Null
$destExe = Join-Path $InstallDir "TPFanCtrl3.exe"
Copy-Item -Path $sourceExe -Destination $destExe -Force

$uninstallSrc = Join-Path $PSScriptRoot "Uninstall-TPFanCtrl3.ps1"
if (Test-Path $uninstallSrc) {
    Copy-Item -Path $uninstallSrc -Destination (Join-Path $InstallDir "Uninstall-TPFanCtrl3.ps1") -Force
}

$licenseSrc = Join-Path $PSScriptRoot "LICENSE.txt"
if (-not (Test-Path $licenseSrc)) {
    $licenseSrc = Join-Path $PSScriptRoot "..\LICENSE"
}
if (Test-Path $licenseSrc) {
    Copy-Item -Path $licenseSrc -Destination (Join-Path $InstallDir "LICENSE.txt") -Force
}

# Create Start Menu shortcut
$startMenuDir = Join-Path $env:ProgramData "Microsoft\Windows\Start Menu\Programs\TPFanCtrl3"
New-Item -ItemType Directory -Path $startMenuDir -Force | Out-Null
$wsh = New-Object -ComObject WScript.Shell
$shortcut = $wsh.CreateShortcut((Join-Path $startMenuDir "TPFanCtrl3.lnk"))
$shortcut.TargetPath = $destExe
$shortcut.WorkingDirectory = $InstallDir
$shortcut.Description = "TPFanCtrl3 ThinkPad Fan Control"
$shortcut.Save()

if ($CreateDesktopShortcut) {
    $deskShortcut = $wsh.CreateShortcut((Join-Path ([Environment]::GetFolderPath("CommonDesktopDirectory")) "TPFanCtrl3.lnk"))
    $deskShortcut.TargetPath = $destExe
    $deskShortcut.WorkingDirectory = $InstallDir
    $deskShortcut.Description = "TPFanCtrl3 ThinkPad Fan Control"
    $deskShortcut.Save()
}

if ($InstallService) {
    Write-Host "==> Registering TPFanCtrl3 Windows Service (-i -q)..." -ForegroundColor Cyan
    & $destExe -i -q | Out-Null
    if ($LASTEXITCODE -ne 0) {
        Write-Warning "TPFanCtrl3 service installation returned exit code $LASTEXITCODE."
    } else {
        Write-Host "    Service 'TPFanCtrl3' registered. Start it with: Start-Service TPFanCtrl3" -ForegroundColor Green
    }
}

if ($EnableAutoStart) {
    Write-Host "==> Registering elevated Windows sign-in scheduled task (TPFanCtrl3)..." -ForegroundColor Cyan
    & schtasks.exe /Create /F /TN "TPFanCtrl3" /SC ONLOGON /RL HIGHEST /TR "`"$destExe`"" | Out-Null
    if ($LASTEXITCODE -ne 0) {
        Write-Warning "Scheduled task registration returned exit code $LASTEXITCODE."
    } else {
        Write-Host "    Auto-start scheduled task 'TPFanCtrl3' registered (ONLOGON, HIGHEST)." -ForegroundColor Green
    }
}

Write-Host ""
Write-Host "TPFanCtrl3 installed to: $InstallDir" -ForegroundColor Green
if (-not (Test-Path "$env:ProgramFiles\PawnIO\PawnIOLib.dll")) {
    Write-Host "Note: PawnIOLib.dll was not detected in '$env:ProgramFiles\PawnIO\'." -ForegroundColor Yellow
    Write-Host "      Without PawnIO, TPFanCtrl3 uses Tier 1 WMI/ACPI temperatures (no raw EC RPM/fan writes)." -ForegroundColor Yellow
    Write-Host "      To enable HVCI-safe Direct EC control, install PawnIO (winget install namazso.PawnIO)" -ForegroundColor Yellow
    Write-Host "      PawnIO already ships the required EC modules in '$env:ProgramFiles\PawnIO\'." -ForegroundColor Yellow
}
