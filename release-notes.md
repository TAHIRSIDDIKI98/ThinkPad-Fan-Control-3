## TPFanCtrl3 v3.0.0-rc1 (Windows x64)

ThinkPad fan control rebuilt in C++26 — a single self-contained executable with no VC++ redistributable,
no Qt and no third-party libraries.

### Highlights

- **Direct EC fan control and real RPM** through PawnIO, safe under HVCI / Core Isolation, with a
  four-level fallback chain: PawnIO direct EC → TVicPort → native WMI/ACPI → virtual dry-run.
- **Verified on real hardware** — ThinkPad T14 Gen 1, machine type `20S0S1MC00` (i7-10510U):
  - 6637 RPM measured at EC `0x2F = 0x40` (profile ceiling raised to 6666 after measurement)
  - ~4257 RPM at level 7, 3275–3676 RPM in BIOS-controlled mode
  - BIOS `0x80` control restored on every exit path, including crashes (SEH handler) and service stop
- **Static CRT (`/MT`)** — `dumpbin /dependents` shows only OS DLLs; no vcruntime/msvcp/ucrtbase.
- **Three UIs**: Direct2D modern console, classic dialog, and an always-on-top mini-HUD; plus tray
  control with hotkeys and a session-0 Windows service mode (`-i` / `-u`).
- **Package-tested**: clean release build with 0 warnings, `ctest` 100% pass, service
  install → run → stop → uninstall verified with no Event Log errors.

### Install

**Portable — just run it.** Double-click `TPFanCtrl3.exe` and accept the Windows UAC prompt.
The executable always requests administrator rights (fan control talks to the embedded controller),
so Windows asks once per launch; there is no separate "run as administrator" step and no installer,
DLL or runtime to place first. First launch creates `TPFanControl.ini` beside the exe.

**Full install** — elevated PowerShell in the extracted folder:

```powershell
powershell -ExecutionPolicy Bypass -File .\Install-TPFanCtrl3.ps1
```

Add `-InstallService` to also register the headless Windows service.

For direct EC fan control and the RPM tachometer, install PawnIO 2.2 or newer once:

```powershell
winget install namazso.PawnIO
```

PawnIO ships the ThinkPad EC modules (`LpcThinkpadEC.bin`, `LpcACPIEC.bin`) in
`C:\Program Files\PawnIO\`, so nothing has to be copied by hand — start the app afterwards and the
status row shows the live EC port pair, fan level register and real RPM.

Without PawnIO the app still starts and reads temperatures, but it cannot drive the fan; the WMI
fallback tier has no fan write path. This is the only optional dependency.

Uninstall: `powershell -ExecutionPolicy Bypass -File .\Uninstall-TPFanCtrl3.ps1`
(add `-PurgeConfig` to remove saved INI and logs).

### What is in the package

| File | Purpose |
|---|---|
| `TPFanCtrl3.exe` | The application (x64, static CRT) |
| `Install-TPFanCtrl3.ps1` | Program Files install, Start Menu shortcut, optional service |
| `Uninstall-TPFanCtrl3.ps1` | Removes service, shortcuts and program files |
| `INSTALL.txt` | Short quick-start instructions |
| `LICENSE.txt` | License |
| `RELEASE-NOTES.md` | This document |

A standalone `TPFanCtrl3.exe` and `SHA256SUMS.txt` are attached to this release as well.

### Known limitations

- The binary is **not code-signed**, so Windows SmartScreen may show "Windows protected your PC"
  on first launch: click **More info → Run anyway**. Signing requires a certificate the project does
  not have.
- Only **x64** is built; there is no ARM64 package for this release.
- Without PawnIO the app still runs in WMI mode: real temperatures, but no raw EC fan writes or RPM.
  This is by design, not a failure.
- Lid-close, suspend/resume (`PBT_APMSUSPEND`) and AC↔battery profile switching have not been
  exercised on hardware yet.
- The native UI (tabs, gauge arcs, heatmap, glitch shader, mini-HUD, classic dialog, DPI 100/125/150%)
  has not had a full manual visual pass.

### Reporting issues

Please include your ThinkPad model and machine type, the Windows build, your PawnIO version, and
`TPFanControl.log` from the application folder. Fan-control bugs are almost always EC-layout specific,
so the model string matters more than anything else.

### Checksums

See `SHA256SUMS.txt`. Verify with:

```powershell
Get-FileHash .\TPFanCtrl3.exe -Algorithm SHA256
```
