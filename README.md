<div align="center">

# TPFanCtrl3 (TPFanControl 3) — ThinkPad Fan Control & Overheating Fix for Windows 10/11

[![Platform](https://img.shields.io/badge/Platform-Windows%2010%2F11%20(x64%20%26%20ARM64)-00F0FF?style=for-the-badge&logo=windows&logoColor=black)](#supported-lenovo-thinkpad-models-20202026-intel-amd-ryzen--snapdragon-arm64)
[![C++26](https://img.shields.io/badge/Engine-Native%20C%2B%2B26%20%2B%20Direct2D-FF2A3C?style=for-the-badge&logo=cplusplus&logoColor=white)](#building-from-source-c26--cmake)
[![Web Sim](https://img.shields.io/badge/Interactive-Web%20Simulation%20(Port%203000)-00FF9F?style=for-the-badge&logo=react&logoColor=black)](#interactive-web-fan-curve-simulator--tpfancontrolini-generator)
[![Security](https://img.shields.io/badge/HVCI%20%2F%20Core%20Isolation-PawnIO%20%26%20WMI%20Safe-00FF9F?style=for-the-badge)](#windows-11-core-isolation-hvci-safe--powered-by-pawnio)
[![Dependencies](https://img.shields.io/badge/External%20Deps-Zero%20(Single%20.EXE)-FCEE0A?style=for-the-badge)](#quick-download--60-second-setup)
[![License](https://img.shields.io/badge/License-Unlicense-1F2B3D?style=for-the-badge)](LICENSE)

</div>

**TPFanCtrl3 v3.1** fixes Lenovo ThinkPad overheating, CPU thermal throttling, and loud or pulsing fan noise on **Windows 10 and Windows 11** (`x64` and Snapdragon `ARM64`) without disabling **Core Isolation / Memory Integrity (HVCI)**. Built from the ground up in native **C++26 + Direct2D** as a self-contained executable with static `/MT` CRT, it pairs **PawnIO** HVCI-safe Embedded Controller access, independent dual-fan curves (`0x31` CPU + GPU), an out-of-process crash watchdog, and drop-in `TPFanControl.ini` compatibility.

---

## Quick Download & 60-Second Setup

You can run **TPFanCtrl3** either as a full system install (`TPFanCtrl3-3.1.0-setup.exe`) or as a portable single file (`TPFanCtrl3.exe`) with zero VC++ redistributables or DLLs:

1. **Download `TPFanCtrl3-3.1.0-setup.exe` or standalone `TPFanCtrl3.exe`** from [**GitHub Releases**](https://github.com/TAHIRSIDDIKI98/TPFanCtrl3/releases).
2. **Install the signed PawnIO driver** once from an elevated PowerShell/Terminal so Windows 11 Memory Integrity (HVCI) stays enabled:
   ```powershell
   winget install namazso.PawnIO
   ```
   *(PawnIO is GPL-2.0 software maintained by namazso and is installed separately, not bundled. Without PawnIO, TPFanCtrl3 launches safely in read-only WMI temperature monitor mode.)*
3. **Launch `TPFanCtrl3.exe` as Administrator** (Windows shows a UAC prompt once so the controller can talk to the ThinkPad EC).
4. **Pick your thermal curve & auto-start option in the Setup Wizard**: choose **Whisper** (quiet office/battery silence), **Balanced**, or **Performance** (anti-throttling / workstation load), and optionally tick **"Start with Windows"** to create an elevated Task Scheduler startup entry with zero UAC prompts on sign-in.

> **Safety First on Unverified Models**: Only hardware physically verified against live EC registers unlocks fan writes automatically. All other 2020–2026 ThinkPads boot into safe **read-only telemetry mode** until you review the EC probe report or explicitly opt in (`AllowUnverifiedWrites=1`).

---

## Fix ThinkPad Overheating, Thermal Throttling & Loud Fan Noise

Modern ThinkPad firmware often swings between silent heat-soak and sudden high-pitched fan bursts (`~4200–6600 RPM`). **TPFanCtrl3 v3.1** solves both sides cleanly:

- **Native Direct2D Fan Curve Editor & Anti-Yoyo Smoothing**: Drag thermal breakpoints visually in the **Curves** workspace, configure independent **Smart Mode 1 / Smart Mode 2** curves, and damp short CPU boost spikes with **EMA + Ramp-Up Dwell Smoothing** (`TempSmoothingAlpha`, `RampUpDwellSec`) while always bypassing smoothing instantaneously at critical temperatures (`CriticalTempC`).
- **Auto Fan Calibration & Fan Health Drift Alerts**: Sweep stops `L0..L7 + MAX64` automatically to record your laptop's real tachometer curve (`CalibratedRpm1/2`) and warn you when dust buildup or bearing wear causes RPM to drop more than `25%` below baseline.
- **Independent Dual-Fan Control (`0x31` Selector)**: Drive Fan 1 (`CPU`) and Fan 2 (`dGPU` / RTX) on separate thermal curves on dual-fan workstations (`P1`, `P16`, `X1 Extreme`, `Z16`), or link both fans symmetrically.
- **Auto AC / Battery, Per-App Rules & Quiet Timer**: Automatically switch from **Performance** on AC to **Whisper** on battery, boost fans automatically when apps like `blender.exe` or `cinebench.exe` run (`AppRule=exe|action`), or cap noise temporarily with a **15m / 30m / 60m Quiet Timer**.
- **Power-User Tray Modes, Hotkeys & CLI IPC**: Switch between classic color tray icons, live **CPU temperature text badges**, or **RPM indicators**; control modes from scripts via CLI IPC (`TPFanCtrl3.exe --status`, `--set-mode smart`, `--set-profile Whisper`); and customize global hotkeys (`Ctrl+Shift+B/S/M/1/2`).

---

## Windows 11 Core Isolation (HVCI) Safe — Powered by PawnIO

Legacy tools (`TPFanControl`, `TPFanCtrl2`, `TVicPort`, `WinRing0`) rely on blocked or insecure kernel drivers that fail when Windows 11 **Core Isolation / Memory Integrity (HVCI)** is active. **TPFanCtrl3** uses a hardened 4-tier hardware backend and strict safety architecture:

```text
  TPFanCtrl3.exe (Single Self-Contained Binary · C++26 · /MT Static CRT · x64 & ARM64)
  ├── Tier 2a: PawnIO Runtime Bind     ──▶ PawnIOLib.dll + LpcThinkpadEC / LpcACPIEC (Windows 11 HVCI Safe)
  ├── Tier 2b: TVicPort Runtime Bind   ──▶ TVicPort.dll (Legacy x64 fallback: 0x1604/0x1600 & 0x66/0x62)
  ├── Tier 1 : Native Windows WMI/ACPI ──▶ MSAcpi_ThermalZoneTemperature + PowrProf (Zero-Driver Monitor)
  └── Tier 3 : Virtual EC Simulator    ──▶ Safe in-memory physics sandbox for offline INI & curve tuning
```

### Hardware Safety Guarantees (v3.1 Invariants S1–S8)

1. **Allowlisted EC Writes Only**: Only discrete ThinkPad EC stops (`0–7`, `64` Disengaged, `128 / 0x80` BIOS Auto) can ever pass the engine or transport boundary.
2. **External Out-of-Process Watchdog (`--watchdog`)**: A lightweight sibling process tracks a live heartbeat every second and automatically restores BIOS fan control (`0x80`) within 5 seconds if the main UI or service hangs or crashes.
3. **CPU Sensor Validity Gate**: If the CPU temperature probe reports invalid or zero telemetry, fan overrides stop immediately and BIOS `0x80` takes over.
4. **Modern Standby (S0ix) & Conflict Detection**: Restores BIOS control on Modern Standby display-off / sleep transitions (`PBT_APMSUSPEND`) and alerts you if conflicting controllers (e.g., NoteBook FanControl, FanControl, SpeedFan) are active.
5. **EC Ownership Arbitration & Crash Safety**: A named machine mutex (`Global\TPFanControlEcOwner`) coordinates between Desktop GUI and Session-0 Windows Service (`-s`), while SEH and SCM shutdown handlers guarantee BIOS `0x80` handoff on exit.

---

## Supported Lenovo ThinkPad Models (2020–2026 Intel, AMD Ryzen & Snapdragon ARM64)

> *We only claim what we have measured. Unverified models run read-only.*

**TPFanCtrl3** ships built-in SMBIOS detection and tuned thermal presets for 17 ThinkPad hardware families spanning 2020–2026:

| Series | Models | Silicon | EC layout | Verified? | Evidence |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **X1** | ThinkPad X1 Carbon Gen 8–11 (`2020–2023`) | Intel Core | Classic (`0x1604/0x1600`, unified dual fan) | **Expected — read-only until reported** | — |
| **X1** | ThinkPad X1 Carbon Gen 12–14 Aura (`2024–2026`) | Intel Core Ultra | Classic / unconfirmed (kernel bug 221228) | **Expected — read-only until reported** | — |
| **X1** | ThinkPad X1 Extreme Gen 3–5 (`2020–2022`) | Intel Core | Classic (`0x31` dual-fan split) | **Expected — read-only until reported** | — |
| **X1** | ThinkPad X1 Yoga / 2-in-1 Gen 5–11 (`2020–2026`) | Intel Core / Core Ultra | Classic (`0x1604/0x1600`) | **Expected — read-only until reported** | — |
| **T** | ThinkPad T14 / T14s Gen 1–4 (`2020–2023`) | Intel Core | Classic (`0x1604/0x1600`, single fan) | **Verified** (T14 Gen 1 `20S0S1MC00`) | [T14 Gen 1 Validation](docs/T14_GEN1_HARDWARE_VALIDATION.md) (`6637 RPM` at `0x40`, `L7 ~4257 RPM`, `0x80` restore verified) |
| **T** | ThinkPad T14 / T14s Gen 5–7 (`2024–2026`) | Intel Core Ultra | Classic / unconfirmed (kernel bug 221228) | **Expected — read-only until reported** | — |
| **T** | ThinkPad T14 / T14s Gen 1–6 (`2020–2026`) | AMD Ryzen / Ryzen AI PRO | Classic (`0x1604/0x1600`) | **Expected — read-only until reported** | — |
| **T** | ThinkPad T14s Gen 6 (`2024–2026`) | Qualcomm Snapdragon X Elite (ARM64) | WMI/ACPI only (no x86 EC I/O) | **Unverified — WMI/ACPI read-only** | — |
| **T** | ThinkPad T15 / T16 Gen 1–5 (`2020–2026`) | Intel Core / Core Ultra & AMD | Classic (`0x1604/0x1600`) | **Expected — read-only until reported** | — |
| **P** | ThinkPad P1 Gen 3–6 (`2020–2023`) | Intel Core | Classic (`0x31` dual-fan split) | **Expected — read-only until reported** | — |
| **P** | ThinkPad P1 Gen 7–9 (`2024–2026`) | Intel Core Ultra | Classic / unconfirmed (kernel bug 221228) | **Expected — read-only until reported** | — |
| **P** | ThinkPad P15 / P17 / P16 Gen 1–3 (`2020–2026`) | Intel Core | Classic (`0x31` dual-fan split) | **Expected — read-only until reported** | — |
| **P** | ThinkPad P14s / P15s / P16s Gen 1–6 (`2020–2026`) | Intel Core / Core Ultra & AMD | Classic (`0x1604/0x1600`) | **Expected — read-only until reported** | — |
| **Z** | ThinkPad Z13 Gen 1–2 (`2022–2024`) | AMD Ryzen PRO | Classic (historical TPFanCtrl2 map) | **Expected — read-only until reported** | — |
| **Z** | ThinkPad Z16 Gen 1–2 (`2022–2024`) | AMD Ryzen H + Radeon RX | Classic (`0x31` dual-fan split) | **Expected — read-only until reported** | — |
| **L** | ThinkPad L13 / L14 / L15 / L16 Gen 1–7 (`2020–2026`) | Intel Core / Core Ultra & AMD | Classic or `NonStandard` (`0x93/0x95` `TPACPI_FAN_NS`) | **Expected — read-only until reported** | — |
| **E** | ThinkPad E14 / E15 / E16 Gen 1–8 (`2020–2026`) | Intel Core / Core Ultra & AMD Ryzen AI | Classic or `NonStandard` (`E14 Gen 7` bug 220796) | **Expected — read-only until reported** | — |

Have an unverified ThinkPad model? Click **Create EC Report** inside TPFanCtrl3 (tray menu or console) to copy a privacy-redacted EC diagnostic probe (`0x2F`, `0x31`, `0x84–0x85`, `0x93/0x95`, `0x78–0xC3`) and open a pre-filled GitHub issue in seconds.

---

## Interactive Web Fan Curve Simulator & TPFanControl.ini Generator

Test curves, dual-fan profiles, sensor offsets, and safety fault behaviors right in your browser (Windows, macOS, or Linux) before saving a `TPFanControl.ini` to your ThinkPad:

<div align="center">

![TPFanCtrl3 Direct2D and Web Fan Curve Console showing dual radial RPM tachometers, 12-sensor spectrum heatmap, and ThinkPad smart fan curve editor](docs/screenshots/tpfanctrl3-web-console.png)

*Interactive **Curves** Console: 60fps dual radial tachometers (`0x31` split), 12-sensor spectrum heatmap with `↑XX°` peak-hold & inline offsets, and draggable fan curve editor.*

![TPFanCtrl3 EC Diagnostics workspace displaying hex EC register map, thermal workload simulator, and hardware fault injection controls](docs/screenshots/tpfanctrl3-ec-diagnostics.png)

***EC Diagnostics & Sim** Tab: Live hex EC registers (`0x2F`, `0x31`, `0x84–0x85`, `0x78–0xC3`), `UseTWR` mode, workload sliders, and safety fault testing.*

</div>

```bash
npm install
npm run dev   # Opens the interactive simulator at http://localhost:3000
```

---

## TPFanCtrl3 vs. TPFanControl / TPFanCtrl2 (What's New)

| Feature | Legacy `TPFanControl` / `TPFanCtrl2` | **TPFanCtrl3 v3.1 (C++26)** |
| :--- | :--- | :--- |
| **Windows 11 Core Isolation (HVCI)** | Fails (`TVicPort` / unsigned ring0 blocked) | **Supported via signed PawnIO** (`LpcThinkpadEC`) + WMI fallback |
| **Dual-Fan (`0x31`) Split Curves** | Single global curve or limited patch | **Independent Fan 1 (CPU) + Fan 2 (GPU) curves & sliders** |
| **Windows on ARM64 (Snapdragon X)** | Not supported (x86 only) | **Native ARM64 build + WMI/ACPI profile** |
| **UI & Curve Editing** | Basic Win32 dialog & manual `.ini` text edits | **60fps Direct2D HUD, visual drag curve editor, Mini-HUD & Classic toggle** |
| **Anti-Yoyo & Fan Calibration** | Hysteresis only | **EMA + dwell smoothing, 9-stop auto calibration & RPM drift alerts** |
| **Crash & Sleep Fail-Safe** | In-process only | **External `--watchdog` (5s BIOS `0x80` restore) + Modern Standby S0ix guard** |
| **`TPFanControl.ini` Compatibility** | Native format | **100% backward-compatible + validator & auto-fix** |

---

## Troubleshooting & FAQ

<details>
<summary><strong>How do I stop my ThinkPad fan from pulsing or running at max speed constantly?</strong></summary>

1. Switch to **Smart Mode** and choose the **Whisper** or **Balanced** preset in the **Curves** tab.
2. Enable **Anti-Yoyo Smoothing** (`TempSmoothingAlpha=0.35`, `RampUpDwellSec=6`) so brief 1–2 second Windows background CPU spikes do not ramp the fan up unnecessarily.
3. Make sure `Lev64Norm=1` is enabled (the default) if your top curve step uses `64` (Disengaged), preventing BIOS watchdog oscillation between `64` and `7`.

</details>

<details>
<summary><strong>Does TPFanControl work on Windows 11 24H2/25H2 with Core Isolation (Memory Integrity) turned on?</strong></summary>

Yes. Unlike legacy `TPFanControl` and `TPFanCtrl2` (which depend on `TVicPort.sys`, blocked by Microsoft HVCI), **TPFanCtrl3** binds dynamically to **PawnIO** (`winget install namazso.PawnIO`), which is signed for Windows 11 Core Isolation / Memory Integrity while exposing safe ThinkPad LPC Embedded Controller access.

</details>

<details>
<summary><strong>How do I fix ThinkPad T14 / X1 Carbon / P1 overheating under load?</strong></summary>

Select the **Performance** preset for your exact ThinkPad model profile (for dual-fan `P1` / `X1 Extreme` / `P16` models, enable independent Fan 1 CPU + Fan 2 GPU sensors), adjust your curve breakpoints downward by `3–5°C` for earlier ramp-up, and keep **Auto AC/Battery Switching** enabled so plugged-in workloads automatically use **Performance** while battery sessions stay cool and quiet on **Whisper**.

</details>

<details>
<summary><strong>Can I migrate my existing <code>TPFanControl.ini</code> from TPFanCtrl2?</strong></summary>

Yes—drop your existing `TPFanControl.ini` right next to `TPFanCtrl3.exe`. Classic keys (`Level=`, `Level2=`, `SensorOffset1..12=`, `IgnoreSensors=`, `ManModeExit=`, `Lev64Norm=`, `MaxReadErrors=`, `Log2File=`, `Log2csv=`) work unmodified alongside v3.1 keys, and the built-in **INI Validator** highlights any warnings or non-monotonic steps automatically.

</details>

<details>
<summary><strong>Why does Windows SmartScreen warn when launching <code>TPFanCtrl3.exe</code>?</strong></summary>

Community-built binaries that are not yet backed by an established EV/SignPath reputation may trigger a Windows Defender SmartScreen prompt (*Windows protected your PC*). Verify the SHA-256 hash against `SHA256SUMS.txt` using `Get-FileHash .\TPFanCtrl3.exe -Algorithm SHA256`, inspect our public [Code Signing Policy](docs/CODE_SIGNING_POLICY.md), and click **More info → Run anyway** if the checksum matches.

</details>

---

## Building from Source (C++26 & CMake)

Requirements on Windows 10/11: Visual Studio 2022 (`17.10+`) or Visual Studio 2026 with C++26 (`/std:c++latest` + `/Zc:__cplusplus`), Windows 10/11 SDK, and CMake `3.25+` (zero external third-party runtime packages).

```powershell
# Configure, build (/MT static CRT, /W4), and run C++ core unit tests
cmake --preset x64-release
cmake --build --preset x64-release
ctest --test-dir build/x64 -C Release --output-on-failure

# Or build via MSBuild (x64 / ARM64)
msbuild TPFanCtrl3.sln /p:Configuration=Release /p:Platform=x64 /m
msbuild TPFanCtrl3.sln /p:Configuration=Release /p:Platform=ARM64 /m

# Package standalone EXE, Installer (if Inno Setup is installed), ZIP & SHA256SUMS.txt
powershell -ExecutionPolicy Bypass -File .\packaging\Build-ReleaseCandidate.ps1 -Version "3.1.0" -Arch x64
```

### Architecture, Packaging & Validation Documentation

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — C++26 engine, EC register map, and Direct2D architecture
- [docs/T14_GEN1_HARDWARE_VALIDATION.md](docs/T14_GEN1_HARDWARE_VALIDATION.md) — ThinkPad T14 Gen 1 live PawnIO hardware validation evidence
- [docs/SESSION_LOG_V3_WINDOWS_MSVC_T14GEN1.md](docs/SESSION_LOG_V3_WINDOWS_MSVC_T14GEN1.md) — Windows MSVC build & T14 Gen 1 hardware bring-up log
- [docs/BUILD_AND_TEST_WINDOWS.md](docs/BUILD_AND_TEST_WINDOWS.md) — MSVC `/W4`, static `/MT`, and verification playbook
- [docs/RELEASE_PLAN_V31.md](docs/RELEASE_PLAN_V31.md) — v3.1 "Verified" engineering contract & invariants S1–S8
- [docs/CODE_SIGNING_POLICY.md](docs/CODE_SIGNING_POLICY.md) & [docs/PRIVACY.md](docs/PRIVACY.md) — Release signing policy and telemetry-free network guarantee
- [docs/WINGET_SUBMISSION.md](docs/WINGET_SUBMISSION.md) — Winget (`TAHIRSIDDIKI98.TPFanCtrl3`) and [Inno Setup](packaging/TPFanCtrl3.iss) installer guide

---

<div align="center">

ThinkPad fan control, TPFanControl Windows 11, TPFanCtrl2 alternative, Lenovo ThinkPad overheating fix, ThinkPad loud fan noise fix, Core Isolation HVCI PawnIO fan controller, ThinkPad dual fan control, T14 Gen 1–7, X1 Carbon Gen 8–14, ThinkPad P1 P16 workstation cooling, Snapdragon ARM64 ThinkPad.

Released into the public domain under the **Unlicense** — see [LICENSE](LICENSE).

</div>
