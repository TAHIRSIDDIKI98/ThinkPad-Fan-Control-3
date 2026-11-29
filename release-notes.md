## TPFanCtrl3 v3.1.0 "Verified" (Windows x64 & ARM64)

Self-contained native C++26 ThinkPad fan controller and Direct2D thermal console with zero external runtime dependencies (`/MT` static CRT).

### What's New in v3.1.0 "Verified"

- **Hardware Safety & Fail-Safe Hardening (Invariants S1–S8)**:
  - Strict EC fan write allowlist (`{0..7, 64, 128}`) enforced at both engine and EC transport boundaries.
  - Shared `RestoreBiosControl` path restoring BIOS `0x80` on service stop, desktop close, crash/SEH, Ctrl+C, suspend, and lid close.
  - CPU-temperature validity gate: holds BIOS `0x80` if the CPU probe reads invalid/0, refusing manual/smart writes until live CPU telemetry returns.
  - External out-of-process watchdog (`TPFanCtrl3.exe --watchdog`) monitors a live shared heartbeat and automatically restores BIOS `0x80` within 5 seconds if the main controller ever hangs or terminates unexpectedly.
  - Inter-process EC ownership mutex (`Global\TPFanControlEcOwner`) preventing desktop and Session-0 service instances from fighting over EC registers.
- **Verified-Only Model Policy & 17-Profile Truth Matrix**:
  - `ModelDatabase` now tracks `verified` status and real-hardware `evidence` links across all 17 ThinkPad profiles (`X1`, `T`, `P`, `Z`, `L`, `E`, 2020–2026).
  - Unverified hardware defaults to **read-only** monitoring (zero blind writes outside BIOS `0x80` restore) unless you explicitly enable `AllowUnverifiedWrites=1` after reviewing the first-run confirmation prompt.
- **Read-Only EC Diagnostics & `TPACPI_FAN_NS` Plumbing**:
  - Live `EcDiagnostics` probes EC layout (`Classic`, `NonStandard` `0x93/0x95`, `Unknown`), builds a privacy-redacted hardware report (partial SKU `PF1A****`, no username/hostname/MAC), optionally runs a guarded 256-byte scan, and generates a one-click pre-filled GitHub issue URL.
- **v3.1 Thermal Intelligence & Desktop Ergonomics**:
  - **First-Run Setup Wizard** (`--setup`), **Auto-Start with Windows** via elevated Task Scheduler task (no UAC prompt on sign-in), and persistent **Status Strip** (model verification, EC layout, watchdog status, active owner, PawnIO version).
  - **Anti-Yoyo EMA + Dwell Smoothing** (`TempSmoothingAlpha`, `RampUpDwellSec`) with instant critical-temperature safety bypass.
  - **Auto Fan Calibration Sweep** (`L0..L7 + MAX64`) + **Fan Health Drift Alert** (`CalibratedRpm1`, `DriftWarnPct`).
  - **Modern Standby S0ix Guard** + conflicting thermal-tool scanner (Lenovo Vantage / NoteBook FanControl / FanControl / SpeedFan).
  - **Per-App Auto Profile Rules** (`AppRule=exe|action`), **Quiet Timer** (`QuietTimerMins`), **CLI Named-Pipe IPC** (`--status`, `--set-mode`, `--set-level`, `--set-profile`, `--quiet-timer`), **Zoomable 5M/30M History Graph**, **Direct2D Curve Editor**, **Customizable Global Hotkeys**, and **Dynamic Tray Temperature Modes**.
  - **Privacy-Preserving Release Check** against GitHub Releases + SHA-256 checksum verification + Authenticode status inspection (never auto-installs).

### Install & Downloads

1. **Direct Installer (Recommended)**: Download and run `TPFanCtrl3-3.1.0-setup.exe` (x64) or `TPFanCtrl3-3.1.0-setup-arm64.exe` (Snapdragon ARM64). Includes optional **"Start automatically at Windows sign-in"** Task Scheduler integration and optional Session-0 Windows Service setup, while preserving existing `TPFanControl.ini` files on upgrade. Silent winget-compatible flags: `/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-`.
2. **Standalone Portable Executable**: Download `TPFanCtrl3.exe` directly and run it anywhere—first launch writes `TPFanControl.ini` beside the exe and opens the Setup Wizard.
3. **Direct EC Control Driver (HVCI / Core Isolation Safe)**: Install PawnIO 2.2 or newer separately (not bundled due to GPL-2.0):
   ```powershell
   winget install namazso.PawnIO
   ```
   Without PawnIO, TPFanCtrl3 runs cleanly in WMI/ACPI temperature-monitor mode without writing EC fan speeds.

### Signing & SmartScreen Notice

- Unsigned CI builds may trigger a Windows Defender SmartScreen warning on first run (*More info → Run anyway*) until SignPath/code-signing credentials are attached to releases. Always compare downloaded files against `SHA256SUMS.txt` (`Get-FileHash .\TPFanCtrl3.exe -Algorithm SHA256`).

### Hardware Verification (this build)

Measured on **ThinkPad T14 Gen 1 `20S0S1MC00`**, BIOS `N2XET46W (1.36)`, Intel Core i7-10510U,
PawnIO 2.2.0, EC port pair `0x1604/0x1600`, Windows 11 x64:

| Check | Observed |
|---|---|
| Transport | PawnIO Direct EC; live `0x2F` readback matched every commanded value |
| Idle / load CPU | 56–69 °C idle-to-light load, 76 °C during a manual ramp |
| Smart 1 (Balanced) | `0x2F=0x05` at 70 °C (3861 rpm), `0x2F=0x07` at 76 °C (4291 rpm) |
| Manual L3 | `0x2F=0x03`, 3059–3080 rpm |
| Manual L5 | `0x2F=0x05`, 3841–3926 rpm |
| Manual MAX (0x40) | `0x2F=0x40`, 3875 rpm |
| BIOS restore on exit | `RestoreBiosControl: fan 0 -> 0x80 OK`, next read `0x2F=0x80` |
| Watchdog kill test | GUI hard-terminated at L3: BIOS control restored, log `watchdog: heartbeat lost after 5000 ms — restored BIOS control`, no lingering processes |
| Second instance | Single-instance guard focuses the running tray app; the EC is never contended |

One regression was found and fixed during this verification: the watchdog heartbeat was pulsed only
once per `Cycle`, so the shipped `Cycle=5` ini beat exactly at the 5 s timeout and the watchdog
exited, leaving the app read-only. The heartbeat now runs on its own 1 s timer independent of
`Cycle`, and an exited watchdog is re-armed automatically.

### Checksums & Hardware Validation Scope

- Full SHA-256 digests are published in `SHA256SUMS.txt` alongside release assets.
- Hardware fan control has been physically validated on **ThinkPad T14 Gen 1 (`20S0S1MC00`, Intel i7-10510U)** via PawnIO direct EC. Other 2020–2026 ThinkPad profiles run in read-only mode until community EC diagnostic reports confirm register layouts.
