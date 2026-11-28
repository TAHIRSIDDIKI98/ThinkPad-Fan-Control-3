<#
.SYNOPSIS
    Stops and removes the TPFanCtrl3 Windows Service (restoring BIOS 0x80 fan control), shortcuts, and program files.
.EXAMPLE
    powershell -ExecutionPolicy Bypass -File .\Uninstall-TPFanCtrl3.ps1
#>
[CmdletBinding()]
param(
    [string]$InstallDir = "$env:ProgramFiles\TPFanCtrl3",
    [switch]$PurgeConfig
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw "Uninstall-TPFanCtrl3.ps1 must be run from an Administrator PowerShell prompt."
}

$installedExe = Join-Path $InstallDir "TPFanCtrl3.exe"
$svc = Get-Service -Name "TPFanCtrl3" -ErrorAction SilentlyContinue
if ($svc) {
    if ($svc.Status -eq "Running") {
        Write-Host "==> Stopping TPFanCtrl3 service (restoring BIOS 0x80)..." -ForegroundColor Yellow
        Stop-Service -Name "TPFanCtrl3" -Force
        $svc.WaitForStatus("Stopped", [TimeSpan]::FromSeconds(10))
    }
    if (Test-Path $installedExe) {
        Write-Host "==> Unregistering TPFanCtrl3 service (-u -q)..." -ForegroundColor Cyan
        & $installedExe -u -q | Out-Null
    } else {
        & sc.exe delete TPFanCtrl3 | Out-Null
    }
}

$runningProcs = Get-Process -Name "TPFanCtrl3" -ErrorAction SilentlyContinue
if ($runningProcs) {
    throw "TPFanCtrl3.exe is still running. Please close it from the tray icon first so BIOS fan control (0x80) is restored cleanly."
}

& schtasks.exe /Query /TN "TPFanCtrl3" *> $null
if ($LASTEXITCODE -eq 0) {
    Write-Host "==> Removing TPFanCtrl3 logon scheduled task..." -ForegroundColor Cyan
    & schtasks.exe /Delete /F /TN "TPFanCtrl3" | Out-Null
    if ($LASTEXITCODE -ne 0) {
        Write-Warning "Failed to remove scheduled task 'TPFanCtrl3' (exit code $LASTEXITCODE)."
    }
}

$startMenuDir = Join-Path $env:ProgramData "Microsoft\Windows\Start Menu\Programs\TPFanCtrl3"
if (Test-Path $startMenuDir) {
    Remove-Item $startMenuDir -Recurse -Force
}

$desktopLink = Join-Path ([Environment]::GetFolderPath("CommonDesktopDirectory")) "TPFanCtrl3.lnk"
if (Test-Path $desktopLink) {
    Remove-Item $desktopLink -Force
}

if (Test-Path $InstallDir) {
    if ($PurgeConfig) {
        Remove-Item $InstallDir -Recurse -Force
    } else {
        Get-ChildItem $InstallDir -Force | Where-Object {
            $_.Name -notin @("TPFanControl.ini", "TPFanControl.log", "TPFanControl_csv.txt")
        } | Remove-Item -Recurse -Force
        if ((Get-ChildItem $InstallDir -Force | Measure-Object).Count -eq 0) {
            Remove-Item $InstallDir -Force
        } else {
            Write-Host "Preserved user INI/logs in $InstallDir (pass -PurgeConfig to remove)." -ForegroundColor Yellow
        }
    }
}

Write-Host "TPFanCtrl3 uninstalled cleanly." -ForegroundColor Green
