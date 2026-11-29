# Changelog

All notable changes to TPFanCtrl3 are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Fixed

- Repository links in the README, installer metadata, update check and EC report now point at the
  canonical repository instead of the upstream fork.

## [3.1.0] — 2026-11-29

First release verified against live hardware.

### Added

- **Safety invariants S1–S8.** Allowlisted EC writes at the engine and transport boundary, shared
  `RestoreBiosControl` path, CPU sensor validity gate, external out-of-process watchdog, EC
  ownership mutex, Modern Standby (S0ix) and lid-close guards.
- **Verified-model policy.** `ModelDatabase` tracks verification state and evidence for all 17
  ThinkPad profiles. Unverified hardware is read-only unless `AllowUnverifiedWrites=1` is set after
  an explicit confirmation.
- **EC diagnostics.** Read-only register probe with a privacy-redacted report and a pre-filled issue
  link; optional guarded 256-byte scan.
- **Thermal intelligence.** Anti-yoyo EMA + ramp-up dwell smoothing with critical-temperature
  bypass, 9-stop auto calibration (`L0..L7 + MAX64`) and fan health drift alerts.
- **Desktop ergonomics.** First-run setup wizard, elevated Task Scheduler auto-start, status strip,
  per-app profile rules, quiet timer, CLI named-pipe IPC, history graph, Direct2D curve editor,
  global hotkeys and dynamic tray temperature badges.
- **ARM64 build** for Snapdragon X ThinkPads, WMI/ACPI telemetry profile.
- **Browser simulator** for curves, INI validation and fault injection without hardware access.

### Fixed

- Watchdog heartbeat was pulsed once per `Cycle`; with the shipped `Cycle=5` the heartbeat landed
  exactly on the 5 s timeout and the watchdog exited, leaving the app read-only. The heartbeat now
  runs on a dedicated 1 s timer and an exited watchdog is re-armed automatically.

### Verified

Measured on a ThinkPad T14 Gen 1 (`20S0S1MC00`, BIOS `N2XET46W 1.36`, i7-10510U, PawnIO 2.2.0):

| Check | Result |
| :--- | :--- |
| Smart 1 | `0x2F=0x05` at 70 °C → 3861 rpm; `0x2F=0x07` at 76 °C → 4291 rpm |
| Manual L3 / L5 | 3059–3080 rpm / 3841–3926 rpm, readback matched |
| Manual MAX (`0x40`) | 3875 rpm |
| Exit restore | `RestoreBiosControl: fan 0 -> 0x80 OK`, next read `0x2F=0x80` |
| Watchdog kill test | BIOS control restored, no lingering processes |
| Second instance | Single-instance guard, EC never contended |

## [3.0.0-rc1] — 2026-11-28

### Added

- First public pre-release: Direct2D console, smart/manual/BIOS modes, `TPFanControl.ini` parser and
  validator, C++26 core with unit tests, PawnIO and WMI transports, x64 build.

[Unreleased]: https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/compare/3.1.0...HEAD
[3.1.0]: https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/compare/3.0.0-rc1...3.1.0
[3.0.0-rc1]: https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/releases/tag/3.0.0-rc1
