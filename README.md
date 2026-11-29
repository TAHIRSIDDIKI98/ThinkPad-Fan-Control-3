# TPFanCtrl3 — ThinkPad Fan Control for Windows 10 & 11

**Quiet when idle. Cool under load. Back on BIOS control 5 seconds after anything goes wrong.**

TPFanCtrl3 is a native C++26 replacement for TPFanControl and TPFanCtrl2. It drives the ThinkPad
Embedded Controller through [PawnIO](https://pawnio.eu/), so fan control keeps working with
**Windows 11 Core Isolation / Memory Integrity (HVCI)** enabled — exactly where the old
`TVicPort` / `WinRing0` kernel drivers are blocked. One self-contained ~1 MB executable, no
runtime to install, no telemetry, and drop-in `TPFanControl.ini` compatibility.

[![Latest release](https://img.shields.io/github/v/release/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3?style=flat-square&color=00b8d4&label=release)](https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/total?style=flat-square&color=00b8d4)](https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/releases)
[![Build](https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/actions/workflows/build.yml)
[![Platform](https://img.shields.io/badge/Windows-10%20%7C%2011%20%C2%B7%20x64%20%7C%20ARM64-0078D6?style=flat-square&logo=windows&logoColor=white)](#supported-thinkpads)
[![License](https://img.shields.io/badge/license-Unlicense-blue?style=flat-square)](LICENSE)

![TPFanCtrl3 thermal console with dual radial tachometers, 12-sensor heatmap and fan curve editor](docs/screenshots/tpfanctrl3-web-console.png)

*The thermal console: dual radial tachometers, a 12-sensor spectrum with peak-hold, and draggable
fan curves. The Windows app renders this layout in Direct2D; the screenshot is from the identical
browser simulator you can [run locally](#try-it-in-your-browser).*

**[Download](#download)** · [Features](#features) · [Safety model](#safety-model) · [Supported ThinkPads](#supported-thinkpads) · [FAQ](#faq) · [Build from source](#build-from-source) · [Contribute](#contributing)

---

## Download

| Build | File | Notes |
| :--- | :--- | :--- |
| **Installer (x64)** — recommended | [`TPFanCtrl3-3.1.0-setup.exe`](https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/releases/download/3.1.0/TPFanCtrl3-3.1.0-setup.exe) | Start-with-Windows task, optional service, keeps your existing `TPFanControl.ini` |
| **Installer (ARM64)** — Snapdragon X | [`TPFanCtrl3-3.1.0-setup-arm64.exe`](https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/releases/download/3.1.0/TPFanCtrl3-3.1.0-setup-arm64.exe) | Same installer, native ARM64 build |
| **Portable** — no install | [`TPFanCtrl3.exe`](https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/releases/latest/download/TPFanCtrl3.exe) | Single file; writes `TPFanControl.ini` beside itself |

All builds, ZIPs and checksums: **[Releases → 3.1.0](https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/releases/latest)**
· verify with `SHA256SUMS.txt` (`Get-FileHash .\TPFanCtrl3.exe -Algorithm SHA256`).

### 60-second install

```powershell
# 1. HVCI-safe EC access (optional but recommended: without it the app runs read-only)
winget install namazso.PawnIO

# 2. Launch the controller — accept the UAC prompt once
.\TPFanCtrl3.exe
```

3. Pick **Whisper**, **Balanced** or **Performance** in the setup wizard, and tick
   *Start with Windows* if you want it at sign-in without a UAC prompt.

> **Unverified hardware stays read-only.** Only the model validated against live EC registers on a
> physical machine unlocks fan writes automatically. Every other ThinkPad starts in read-only
> telemetry mode until you review the probe report or opt in with `AllowUnverifiedWrites=1`.

---

## Why people switch

- **It still works after Microsoft locked down the kernel.** Legacy fan tools depend on unsigned
  ring-0 drivers that Core Isolation refuses to load. TPFanCtrl3 binds to the signed PawnIO module,
  and falls back to WMI/ACPI telemetry when PawnIO is absent.
- **It stops the "yoyo".** Firmware hysteresis overshoots on short boost spikes; a 1–2 second
  turbo burst becomes a full fan ramp. EMA + ramp-up dwell smoothing removes it, with an
  instant bypass at `CriticalTempC`.
- **It fails safe, not silently.** A separate `--watchdog` process restores BIOS control (`0x80`)
  within 5 seconds if the main process hangs, crashes or is killed. That path is tested, not
  assumed.
- **Your config keeps working.** Existing `TPFanControl.ini` files load unchanged, and the built-in
  validator flags non-monotonic curves and unknown keys.

---

## Features

| | |
| :--- | :--- |
| **Per-model fan curves** | 17 ThinkPad profiles (2020–2026) with tuned Whisper / Balanced / Performance presets and a Direct2D curve editor. |
| **Dual-fan split control** | Fan 1 (CPU) and Fan 2 (dGPU) on independent curves via the `0x31` selector on P1, P16, X1 Extreme and Z16. |
| **Anti-yoyo smoothing** | `TempSmoothingAlpha` + `RampUpDwellSec` damp boost spikes; critical temperatures bypass smoothing immediately. |
| **Auto calibration & drift alerts** | Sweeps `L0..L7 + MAX64`, records real tachometer values, and warns when RPM drifts >25% below baseline (dust, bearing wear). |
| **AC / battery and per-app rules** | Performance on AC, Whisper on battery; `AppRule=blender.exe\|performance` boosts on demand; 15/30/60-minute quiet timer. |
| **Tray, hotkeys and CLI** | Classic colour icons, live temperature or RPM badges, global hotkeys, and named-pipe IPC (`--status`, `--set-mode`, `--set-level`, `--set-profile`). |
| **Standby and conflict guards** | Restores BIOS control on Modern Standby (S0ix) and lid close; warns when FanControl, NoteBook FanControl or SpeedFan are running. |
| **No baggage** | Static `/MT` CRT, zero DLLs to ship, no installer required, no network calls except an optional release check. |

---

## Safety model

Fan writes are the part that can cook a laptop, so they are constrained in four places:

1. **Allowlisted values only** — `0..7`, `64` (disengaged) and `128` (`0x80`, BIOS auto) are the
   only values that can cross the engine *and* transport boundary.
2. **Sensor validity gate** — if the CPU probe returns zero or invalid data, overrides stop and
   BIOS control resumes.
3. **Out-of-process watchdog** — a 1-second heartbeat; 5 seconds of silence restores `0x80` and the
   watchdog re-arms itself if it exits.
4. **Single EC owner** — `Global\TPFanControlEcOwner` prevents the desktop app and the Session-0
   service from fighting over the same registers.

The full contract, including SEH and SCM shutdown paths, is in
[docs/RELEASE_PLAN_V31.md](docs/RELEASE_PLAN_V31.md) (invariants S1–S8).

---

## Supported ThinkPads

### Verified on physical hardware

| Model | Machine | Evidence |
| :--- | :--- | :--- |
| **ThinkPad T14 Gen 1** | `20S0S1MC00`, BIOS `N2XET46W 1.36`, i7-10510U, Windows 11 x64, PawnIO 2.2.0, EC `0x1604/0x1600` | [Validation log](docs/T14_GEN1_HARDWARE_VALIDATION.md) — Smart `0x05` @ 70 °C = 3861 rpm, `0x07` @ 76 °C = 4291 rpm, MAX `0x40` = 3875 rpm, `0x80` restore confirmed, watchdog kill test passed |

### Profiles shipped (read-only until a report confirms the EC layout)

`X1 Carbon Gen 8–14` · `X1 Extreme Gen 3–5` · `X1 Yoga Gen 5–11` · `T14 / T14s Gen 1–7 (Intel)` ·
`T14 / T14s Gen 1–6 (AMD)` · `T14s Gen 6 (Snapdragon X)` · `T15 / T16 Gen 1–5` ·
`P1 Gen 3–9` · `P15 / P17 / P16 Gen 1–3` · `P14s / P15s / P16s Gen 1–6` · `Z13 Gen 1–2` ·
`Z16 Gen 1–2` · `L13 / L14 / L15 / L16 Gen 1–7` · `E14 / E15 / E16 Gen 1–8`

We only claim what has been measured. On an unverified model the app reads sensors, shows
temperatures and writes nothing except BIOS control — until the layout is confirmed.

**Own one of these?** Open the tray menu → **Create EC Report**. It produces a privacy-redacted
probe (partial SKU only, no username, hostname or MAC) and pre-fills a
[new-model report](https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/issues/new?template=ec_report.yml).
Confirmed layouts move into the verified table in the next release.

---

## Try it in your browser

**[Open the live demo →](https://tahirsiddiki98.github.io/ThinkPad-Fan-Control-3/)** — the whole
console (curves, dual-fan splits, sensor offsets, INI validation, fault injection) runs as a
simulation with no hardware access, on Windows, macOS or Linux. Nothing to install.

Or run it locally:

```bash
bun install
bun run dev     # http://localhost:3000
```

![EC diagnostics workspace with live hex registers, workload sliders and fault injection](docs/screenshots/tpfanctrl3-ec-diagnostics.png)

*EC Diagnostics: live register view (`0x2F`, `0x31`, `0x84–0x85`, `0x78–0xC3`), workload simulation
and deliberate fault injection for testing the safety paths.*

---

## TPFanCtrl3 vs. TPFanControl / TPFanCtrl2

| | Legacy `TPFanControl` / `TPFanCtrl2` | **TPFanCtrl3 3.1** |
| :--- | :--- | :--- |
| Windows 11 Core Isolation (HVCI) | Fails — blocked `TVicPort` / unsigned ring-0 | **PawnIO + WMI fallback** |
| Dual-fan split (Fan 1 / Fan 2) | Single curve or patched builds | **Independent curves and sliders** |
| Windows on ARM64 | Not available | **Native ARM64 build** |
| Curve editing | Hand-edit the `.ini` | **Direct2D drag editor + validator** |
| Anti-yoyo / calibration | Hysteresis only | **EMA + dwell, 9-stop calibration, drift alerts** |
| Crash / sleep safety | In-process only | **External watchdog + S0ix guard** |

---

## FAQ

<details>
<summary><strong>My ThinkPad fan pulses or sits at maximum — what do I change?</strong></summary>

Switch to **Smart Mode**, pick **Whisper** or **Balanced**, and enable smoothing
(`TempSmoothingAlpha=0.35`, `RampUpDwellSec=6`). If your top step uses `64`, keep `Lev64Norm=1`
so the BIOS watchdog does not oscillate between `64` and `7`.
</details>

<details>
<summary><strong>Does it work with Memory Integrity turned on?</strong></summary>

Yes. Install `namazso.PawnIO` once; TPFanCtrl3 binds to it at runtime. Legacy tools that ship
`TVicPort.sys` or `WinRing0x64.sys` cannot load under HVCI, which is why they fail on current
Windows 11 builds.
</details>

<details>
<summary><strong>Is it safe if the app crashes?</strong></summary>

The watchdog restores BIOS control within 5 seconds and logs
`watchdog: heartbeat lost after 5000 ms — restored BIOS control`. This was verified by hard-killing
the GUI at manual level 3 on a T14 Gen 1; the next EC read returned `0x2F=0x80`.
</details>

<details>
<summary><strong>Can I reuse my existing <code>TPFanControl.ini</code>?</strong></summary>

Drop it next to `TPFanCtrl3.exe`. `Level=`, `Level2=`, `SensorOffset1..12=`, `IgnoreSensors=`,
`ManModeExit=`, `Lev64Norm=`, `MaxReadErrors=`, `Log2File=` and `Log2csv=` load unchanged.
</details>

<details>
<summary><strong>Why does SmartScreen warn on first launch?</strong></summary>

The binaries are not Authenticode-signed yet, so unreputed downloads get the standard
*Windows protected your PC* prompt. Compare the SHA-256 against `SHA256SUMS.txt`, then choose
*More info → Run anyway*. Our signing policy is public: [docs/CODE_SIGNING_POLICY.md](docs/CODE_SIGNING_POLICY.md).
</details>

<details>
<summary><strong>Does it phone home?</strong></summary>

Only if you leave the update check on: one HTTPS `GET` to the GitHub Releases API, no identifiers.
See [docs/PRIVACY.md](docs/PRIVACY.md) for the exact request and how to disable it.
</details>

---

## Build from source

Windows 10/11, Visual Studio 2022 (17.10+) or 2026 with the C++26 toolchain, Windows SDK, and
CMake 3.25+. No third-party packages are needed to build the controller.

```powershell
cmake --preset x64-release
cmake --build --preset x64-release
ctest --test-dir build/x64 -C Release --output-on-failure

# or via MSBuild
msbuild TPFanCtrl3.sln /p:Configuration=Release /p:Platform=x64 /m

# package exe + installer + zip + SHA256SUMS.txt
powershell -ExecutionPolicy Bypass -File .\packaging\Build-ReleaseCandidate.ps1 -Version "3.1.0" -Arch x64
```

The build is `/W4` with zero warnings and a static `/MT` CRT; CI additionally fails if
`VCRUNTIME140.dll`, `MSVCP140.dll`, `ucrtbase.dll` or `d3dcompiler_47.dll` appear in the import
table.

| Document | Contents |
| :--- | :--- |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | Engine, EC register map, Direct2D pipeline, threading rules |
| [docs/BUILD_AND_TEST_WINDOWS.md](docs/BUILD_AND_TEST_WINDOWS.md) | MSVC/CMake recipes and verification playbook |
| [docs/T14_GEN1_HARDWARE_VALIDATION.md](docs/T14_GEN1_HARDWARE_VALIDATION.md) | Live PawnIO hardware evidence |
| [docs/WINGET_SUBMISSION.md](docs/WINGET_SUBMISSION.md) | `winget install TAHIRSIDDIKI98.TPFanCtrl3` manifest guide |
| [docs/PRIVACY.md](docs/PRIVACY.md) · [docs/CODE_SIGNING_POLICY.md](docs/CODE_SIGNING_POLICY.md) | Network and signing guarantees |

---

## Contributing

The most valuable contribution is not code — it is **one EC report from a ThinkPad we have never
measured**. Each confirmed report turns a read-only profile into a verified one, and it is a
five-minute job: tray menu → **Create EC Report** → paste into the issue form.

- [CONTRIBUTING.md](CONTRIBUTING.md) — build, coding rules, and how to add a verified model
- [SECURITY.md](SECURITY.md) — private disclosure for anything touching EC writes or the updater
- [CHANGELOG.md](CHANGELOG.md) — what changed and when
- [Issues](https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/issues) — bugs, model reports, ideas

If TPFanCtrl3 fixed your fan noise, a ⭐ helps other ThinkPad owners find it — GitHub search ranks
on stars, and that is how most people get here.

---

<div align="center">

**TPFanCtrl3** · ThinkPad fan control · TPFanControl alternative · Windows 11 HVCI-safe EC access ·
dual-fan curves · T14, X1 Carbon, P1, P16, Z16, L14, E14 thermal profiles

Public domain under the [Unlicense](LICENSE). PawnIO is separate GPL-2.0 software and is not bundled.

</div>
