# TPFanCtrl3 — Project Contract

**This file contains facts, not opinions.** Every AI role reads it before producing anything. If a
statement here conflicts with the code, the code wins — and the conflict is a defect to report, not
something to work around.

Last verified against the repository at commit `917b398` (2026-11-29).

---

## 1. Identity

| Field | Value |
|---|---|
| Product name | TPFanCtrl3 |
| Repository | `TAHIRSIDDIKI98/ThinkPad-Fan-Control-3` |
| Current release | `3.1.0` (tag `3.1.0`, published) |
| Planned next release | `3.1.1` — hardening hotfix, no new features |
| Licence | The Unlicense (public domain) |
| Language | C++26 (`/std:c++latest`, `/Zc:__cplusplus`), Win32, Direct2D 1.1 + D3D11 |
| Platforms | Windows 10/11, `x64` and `ARM64` |
| Runtime | Static `/MT` CRT, no redistributable, no DLLs shipped |
| Footprint | ~1 MB executable |
| Network | No telemetry. One optional HTTPS request to the GitHub Releases API when `CheckForUpdates=1` |
| UI | Direct2D modern console, classic dialog, mini HUD, tray icon; optional browser simulator |

## 2. Non-negotiable invariants (S1–S8)

These come from `docs/RELEASE_PLAN_V31.md` §2 and are enforced in code. **A change that weakens any
of them is rejected, regardless of who asked.**

| ID | Invariant |
|---|---|
| S1 | Only `{0,1,2,3,4,5,6,7,64,128}` may ever be written to the fan control register (`0x2F`). |
| S2 | Every fan write is read back and compared to the commanded value. |
| S3 | No fan command is issued unless a valid CPU temperature exists in that cycle. |
| S4 | Every exit path restores BIOS control (`0x80`), including crash, SEH, Ctrl+C, suspend and service stop. |
| S5 | A hung main process must never leave a pinned fan: an external watchdog restores `0x80` within 5 s. |
| S6 | Single-fan models never touch the fan-2 selector (`0x31`). |
| S7 | An unverified model never writes a non-`0x80` value without explicit user consent (`AllowUnverifiedWrites=1`). |
| S8 | No direct EC writes when the watchdog is not running. |

## 3. Engineering constraints

- **Zero warnings** at `/W4`. Warnings are fixed, never suppressed (`#pragma warning`, `/wd`, blanket
  clang-tidy disables are not acceptable).
- C++26 with `/Zc:__cplusplus`; no exceptions thrown across module boundaries; no RTTI dependency.
- `CMakeLists.txt` and `TPFanCtrl3.vcxproj` stay in sync when source files are added or removed.
- `legacy/` is reference material from TPFanCtrl2 and is **never modified**.
- No new third-party runtime dependency without an explicit decision record (ADR).
- Hardware writes only through `IEcTransport::WriteFanLevel`; no raw register writes.
- Every claim in docs or UI must be traceable to a measurement or to code.

## 4. Repository map

| Path | Contents |
|---|---|
| `src/core/` | Platform-independent domain logic, unit-tested. `SmartCurveEngine`, `IniConfig`, `EcMemoryMap`, `ModelDatabase`, `UpdateCheck`, `EcDiagnostics`, `WatchdogPolicy`, `FileLogger`. |
| `src/hal/` | Transports: `DynamicEcPortTransport` (PawnIO → TVicPort), `WinAcpiWmiTransport`, `VirtualEcTransport`. |
| `src/win/` | Win32 host: `main.cpp` (entry, CLI, IPC, service), `ModernConsoleWindow`, `ClassicDialogWindow`, `MiniHudWindow`, `TrayIconHost`, `SetupWizard`, `WatchdogProcess`, `AutoStart`, `WinSystemGuards`. |
| `tests/CoreTests.cpp` | 23 test functions covering the core plus `constexpr` static assertions (`grep -cE "^(static )?void [A-Za-z_0-9]+\(\)" tests/CoreTests.cpp`). |
| `res/` | Icons, manifest, `VERSIONINFO` (currently `3.1.0.0`). |
| `packaging/` | `TPFanCtrl3.iss` (Inno Setup), `Build-ReleaseCandidate.ps1`, winget manifests. |
| `docs/` | Architecture, build guide, hardware validation, release plan, privacy, signing policy, winget guide, growth playbook. |
| `docs/screenshots/` | Console screenshots and `social-preview.png`. |
| `.github/workflows/build.yml` | x64 build + tests + dumpbin gate, ARM64 build, release assembly on `3.*` tags. |
| `.github/workflows/pages.yml` | Browser simulator build and GitHub Pages deploy. |
| `src/App.tsx`, `src/components/`, `src/engine/` | Browser simulator (React 19 + Vite + Tailwind 4). |

## 5. Build, test and package commands

```powershell
cmake --preset x64-release
cmake --build --preset x64-release --config Release
ctest --test-dir build/x64 -C Release --output-on-failure

cmake --preset arm64-release
cmake --build --preset arm64-release --config Release

# MSBuild alternative
msbuild TPFanCtrl3.sln /p:Configuration=Release /p:Platform=x64 /m

# Package: exe + Inno installer + zip + SHA256SUMS.txt into dist/
powershell -ExecutionPolicy Bypass -File .\packaging\Build-ReleaseCandidate.ps1 -Version "3.1.0" -Arch x64
```

Web simulator:

```bash
bun install
bun run lint          # tsc --noEmit
bun run dev           # Vite dev server, port 3000
bun x vite build --base=/ThinkPad-Fan-Control-3/
```

CI gates that must stay green: `Build & Test (Windows x64 /MT C++26)`, `Build (Windows ARM64 /MT
C++26)`, `Publish browser demo`. The x64 job fails if `VCRUNTIME140.dll`, `VCRUNTIME140_1.dll`,
`MSVCP140.dll`, `ucrtbase.dll` or `d3dcompiler_47.dll` appears in the import table.

## 6. CLI surface

| Token | Effect |
|---|---|
| *(none)* | Launch tray + console (or configured UI). |
| `--status` | Forwarded over IPC; prints one line: `OK: mode=… max_c=… f1_rpm=… f2_rpm=… ctrl=0x… verified=… owner=… watchdog=ALIVE|OFF`. |
| `--set-mode bios\|smart\|manual` | Switch mode. |
| `--set-level N` | Manual fan level; `N` must be in the S1 allowlist. |
| `--set-profile whisper\|balanced\|performance` | Apply a thermal preset and switch to Smart mode. |
| `--quiet-timer M` | Quiet timer in minutes, `0..240`. |
| `--setup` | Force the first-run setup wizard. |
| `--watchdog --pid N --fan-count N --profile ID` | External watchdog child process (alias `-w`). |
| `-i` / `/i`, `-u` / `/u` | Install / uninstall the Windows service (requires admin). |
| `-s` / `/s` | Run as the Session-0 service. |
| `-q` / `/q` | Suppress interactive dialogs. |
| `-d` / `/d` | Verbose logging. |

The manifest requires administrator elevation. IPC commands are only forwarded when a desktop
instance is running; otherwise the CLI prints `ERROR: TPFanCtrl3 desktop instance is not running.`
There is **no `--version` flag yet** (M0 adds one).

## 7. Runtime constants

| Constant | Value | Source of truth |
|---|---|---|
| Watchdog heartbeat interval | 1000 ms | `src/win/main.cpp` (`kWatchdogHeartbeatIntervalMs`) |
| Watchdog timeout | 5000 ms | `src/win/WatchdogProcess.cpp` |
| Poll cycle in the shipped ini | 5 s (`Cycle=5`) | `TPFanControl.ini` |
| EC port pairs | `0x1604/0x1600`, `0x66/0x62` | `src/core/EcMemoryMap.cpp` |
| Fan selector | `0x31` (`0` CPU, `1` GPU/AUX) | `src/core/EcMemoryMap.cpp` |
| Fan control register | `0x2F` | `src/core/EcMemoryMap.cpp` |
| Tachometer | `0x84` LSB, `0x85` MSB | `src/core/EcMemoryMap.cpp` |
| Temperature bank | `0x78..0x7F`, `0xC0..0xC3` | `src/core/EcMemoryMap.cpp` |
| EC ownership mutex | `Global\TPFanControlEcOwner` | `src/win/WinSystemGuards.cpp` |

## 8. Configuration

`TPFanControl.ini` sits beside the executable. It is **drop-in compatible** with TPFanControl /
TPFanCtrl2. Keys include `Active` (`1` BIOS, `2` Smart, `3` Manual), `Cycle`, `ManFanSpeed`,
`Level=`/`Level2=`, `SensorOffset1..12`, `IgnoreSensors`, `ManModeExit`, `Lev64Norm`,
`MaxReadErrors`, `Log2File`, `Log2csv`, `AllowUnverifiedWrites`, `TempSmoothingAlpha`,
`RampUpDwellSec`, `CriticalTempC`, `AppRule`, `QuietTimerMins`, `CalibratedRpm1`/`2`,
`DriftWarnPct`, `StartWithWindows`, `CheckForUpdates`.

`src/core/IniConfig.cpp` is the authority for parsing, defaults, validation and serialisation.

## 9. Hardware truth

**The only physically verified machine is a ThinkPad T14 Gen 1 `20S0S1MC00`**, BIOS
`N2XET46W (1.36)`, Intel i7-10510U, PawnIO 2.2.0, EC `0x1604/0x1600`, Windows 11 x64.

Measured there (see `docs/T14_GEN1_HARDWARE_VALIDATION.md`):

| Check | Result |
|---|---|
| Smart `0x05` @ 70 °C | 3861 rpm |
| Smart `0x07` @ 76 °C | 4291 rpm |
| Manual L3 / L5 | 3059–3080 rpm / 3841–3926 rpm |
| Manual MAX (`0x40`) | 3875 rpm |
| BIOS restore on exit | `0x2F=0x80`, logged `RestoreBiosControl: fan 0 -> 0x80 OK` |
| Watchdog kill test | BIOS control restored, no lingering processes |

`src/core/ModelDatabase.cpp` defines 17 ThinkPad profiles (2020–2026). All except the T14 Gen 1 are
unverified and therefore read-only by default:

```
x1c-gen8-11-intel            x1c-gen12-14-ultra        x1-extreme-gen3-5
x1-2in1-yoga-gen5-11         t14-t14s-gen1-4-intel     t14-t14s-gen5-7-ultra
t14-t14s-gen1-6-amd          t14s-gen6-snapdragon      t15-t16-gen1-5
p1-gen3-6-intel              p1-gen7-9-ultra           p16-gen1-3-workstation
p14s-p16s-gen1-6             z13-gen1-2-amd            z16-gen1-2-amd
l13-l14-l15-l16-gen1-7       e14-e15-e16-gen1-8
```

Adding a verified model requires a real EC report from that machine. No model may be described as
"supported" or "verified" without one.

## 10. Licence rules

| Source | Licence | Permitted use |
|---|---|---|
| WinCraft (`Warzonesiddiki/WinCraft`) | MIT | Patterns and data, with attribution in `THIRD-PARTY-NOTICES.md` |
| winutil, Win11Debloat | MIT | Tweak/app-removal data only, with attribution |
| Czkawka, Kudu | MIT | Feature benchmark; algorithms reimplemented |
| LibreHardwareMonitor | MPL-2.0 | Reference only (C#); optional external companion |
| BleachBit | GPL-3.0 | **Never copied, never bundled.** Optional external tool the user installs |
| smartmontools | GPL-2.0 | **Never copied, never bundled.** Optional external tool |
| PawnIO | GPL-2.0 | Separate user-installed driver, never bundled |

MPL-2.0 permits file-level reuse only; MIT/Apache-2.0 require the notice; GPL/AGPL code cannot enter
an Unlicense codebase at all. When in doubt: reimplement from behaviour, do not copy.

## 11. Claim policy

May be stated publicly only if measured or visible in code:

- temperatures, RPM, wattage, file sizes, timing;
- the verified-hardware table above;
- behaviour covered by a test in `tests/CoreTests.cpp` or a documented manual gate.

Never state: "works on all ThinkPads", "faster than X", "cooler by N degrees", FPS/latency numbers,
or compatibility with a model that has not submitted an EC report.

## 12. Current state and known defects

Release `3.1.0` shipped binaries that were compiled **before** the repository URL fix, so the in-app
updater and the EC-report button still resolve to the upstream fork. `3.1.1` rebuilds and fixes this.

Open defects scheduled for `3.1.1` (full detail in `docs/ROADMAP_V4.md` §M0):

1. Control pipe created without `PIPE_REJECT_REMOTE_CLIENTS`.
2. `TerminateThread` in `ControlPipeServer::Stop()`.
3. Watchdog falls back to the `p1-gen7-9-ultra` profile when `--profile` is missing.
4. Updater download has no size cap or redirect limit.
5. `--set-level` can produce a transient `0x40` write before the requested level.
6. CLI IPC forwarding runs before `-i`/`-u` handling.
7. `--set-level 128` leaves the app in Manual mode with BIOS control.
8. `IsAutoStartEnabled()` blocks the UI thread for up to 15 s.
9. CLI/IPC parsing lives in `main.cpp` and is not unit-tested.
10. Uninstall leaves ini/logs/CSV/EC reports and does not purge a legacy `Run` key.
11. Browser demo binds `0.0.0.0`, ignores reduced-motion, has no error boundary, favicon or download CTA.

Documentation drift (fix in `3.1.1`): `docs/ARCHITECTURE.md` says 14 profiles and 14 test suites;
the code has 17 profiles and 23 test functions; `README.md` correctly says 17.

## 13. Human-only actions

An AI role may prepare these but must never claim they were performed:

- running the app on physical hardware (fan writes, suspend, lid, kill tests);
- signing an Authenticode release (SignPath application and approval);
- publishing a GitHub release, tag or package-manager submission;
- uploading the social preview image;
- accepting a Microsoft Store or winget listing;
- approving a change that touches S1–S8.

## 14. Canonical vocabulary

| Term | Meaning |
|---|---|
| verified model | A machine whose EC layout was confirmed by a physical report |
| read-only mode | Sensors and UI work; no fan writes except `0x80` |
| BIOS control | `0x80` written to `0x2F`; firmware owns the fan |
| quiet timer | Temporary noise cap that reverts automatically |
| profile | A model entry in `ModelDatabase` with curves and fan count |
| preset | Whisper / Balanced / Performance curve set |
| tier | Transport priority: PawnIO → TVicPort → WMI → simulator |
| watchdog | Separate process that restores BIOS control when the heartbeat stops |
