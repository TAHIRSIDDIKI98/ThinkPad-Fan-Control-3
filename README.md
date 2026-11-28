<div align="center">

# TPFanCtrl3 — ThinkPad Fan Control for 2020–2026 Laptops

**Zero-Dependency Native Windows 10/11 Fan Control, Dual-Fan Curve Editor & Thermal HUD for Modern Lenovo ThinkPads**

[![Platform](https://img.shields.io/badge/Platform-Windows%2010%2F11%20(x64%20%26%20ARM64)-00F0FF?style=for-the-badge&logo=windows&logoColor=black)](#supported-20202026-thinkpad-matrix)
[![C++26](https://img.shields.io/badge/Engine-Native%20C%2B%2B26%20%2B%20Direct2D-FF2A3C?style=for-the-badge&logo=cplusplus&logoColor=white)](#building-from-source)
[![Web Sim](https://img.shields.io/badge/Interactive-Web%20Simulation%20(Port%203000)-00FF9F?style=for-the-badge&logo=react&logoColor=black)](#interactive-web-simulation--ini-tuning-console)
[![Security](https://img.shields.io/badge/HVCI%20%2F%20Core%20Isolation-PawnIO%20%26%20WMI%20Safe-00FF9F?style=for-the-badge)](#tiered-hvci-safe-hardware-architecture)
[![Dependencies](https://img.shields.io/badge/External%20Deps-Zero%20(Single%20.EXE)-FCEE0A?style=for-the-badge)](#why-tpfanctrl3)
[![License](https://img.shields.io/badge/License-Unlicense-1F2B3D?style=for-the-badge)](LICENSE)

*Built for **ThinkPad X1 Carbon, X1 Extreme, X1 2-in-1, T14 / T14s, T16, P1, P16, P14s, Z13, Z16, L14–L16, and E14–E16** across **Intel Core / Core Ultra**, **AMD Ryzen / Ryzen AI**, and **Qualcomm Snapdragon X (ARM64)**.*

</div>

---

## Interactive Web Simulation & INI Tuning Console

Want to test **TPFanCtrl3** curves, `TPFanControl.ini` configs, dual-fan profiles, and fault-handling flows directly in a browser—even on macOS, Linux, or before flashing a `TPFanControl.ini` onto your ThinkPad? This repository includes a **full interactive TypeScript + React web simulation** mirroring the C++26 `SmartCurveEngine`, `ModelDatabase`, `IniConfig`, and `VirtualEcTransport`:

<div align="center">

![TPFanCtrl3 Interactive Web Console — Dual Tachometers, Spectrum Heatmap & Step Curve Editor](docs/screenshots/tpfanctrl3-web-console.png)

*Main **Curves** Console: Live 60fps dual radial tachometers (`0x31` split), 12-sensor spectrum heatmap with `↑XX°` peak-hold & inline offsets, and draggable step-curve editor.*

![TPFanCtrl3 EC Diagnostics & Thermal Workload Fault Simulator](docs/screenshots/tpfanctrl3-ec-diagnostics.png)

***EC Diagnostics & Sim** Tab: Real-time hex register readout (`0x2F`, `0x31`, `0x84–0x85`, `0x78–0xC3`), `UseTWR` toggle, workload sliders, and safety fault injection.*

</div>

### Quick Launch (Browser Console on Port 3000)

```bash
npm install
npm run dev
```

Open **`http://localhost:3000`** in any modern browser (or use the live preview when running in AI Studio).

### What You Can Do in the Web Simulation

| Workspace Area | Interactive Features |
| :--- | :--- |
| **Dual Radial Tachometers & Mode Switcher** | Switch live between `BIOS`, `Smart 1`, `Smart 2`, and `Manual` (`0–7`, `MAX 64` Disengaged), toggle AC / Battery auto-switching, `°C`/`°F` conversion, and link/unlink Fan 1 + Fan 2 sliders |
| **Spectrum Sensor Heatmap (12 EC Channels)** | Inspect live hex registers `0x78–0x7F` & `0xC0–0xC3`, view persistent `↑XX°` peak-hold readouts (`Clear Peaks`), click any sensor to ignore it, and tune inline `-`/`+` `SensorOffset1..12` values |
| **Curves Tab (Draggable Step Editor)** | Drag curve breakpoints on the live chart, switch **Whisper / Balanced / Performance** acoustic presets, and configure independent CPU/GPU fan curves on dual-fan models (`0x31`) |
| **ThinkPad Catalog (14 Models)** | Preview SMBIOS profiles, RPM limits, and topology for 2020–2026 X1, T, P, Z, L, and E series (Intel, AMD Ryzen, Snapdragon X ARM64) and apply their factory curve presets |
| **INI Validator & Export Tab** | Edit or paste raw `TPFanControl.ini`, catch non-monotonic steps / `Lev64Norm` / dual-fan warnings live, and click **Export INI** to download a ready-to-use `TPFanControl.ini` for `TPFanCtrl3.exe` |
| **EC Diagnostics & Sim Tab** | Toggle **`Sandbox`** (resets synthetic peaks on state switch), adjust **CPU / GPU / Ambient** thermal load sliders, toggle `UseTWR`, and inject **`EC Error`**, **`Fan Stall`**, or **`Lid Closed`** faults to trigger the **Emergency Protocol** overlay + screen-space glitch effect |
| **Classic Dialog & Mini-HUD Modes** | Switch live from `Modern Dark` to the nostalgic **Classic Win32 Dialog** (`Standard` & `Slim`, showing `0x40 Disengaged / Full Speed`) or floating **Mini-HUD** |

> **Hardware Note**: The web simulation uses the safe in-memory `VirtualEcTransport` thermal physics model and **never accesses physical EC ports**. For real Windows 10/11 hardware fan control via PawnIO / WMI, build and run the native C++26 binary **`TPFanCtrl3.exe`** below.

---

## Why TPFanCtrl3?

Classic `TPFanControl` / `TPFanCtrl2` utilities stopped short of modern 2020–2026 ThinkPad hardware, Windows 11 Memory Integrity (HVCI), Snapdragon X ARM64 laptops, and split CPU/GPU workstation cooling. **TPFanCtrl3** is a ground-up native **C++26 + Direct2D** upgrade delivered as a **single self-contained executable (`TPFanCtrl3.exe`)** with zero external DLL requirements:

- **Full 2020–2026 ThinkPad Fleet Support**: Embedded SMBIOS auto-detection and tailored Whisper / Balanced / Performance acoustic profiles (`dBA`-calibrated) across `X1`, `T`, `P`, `Z`, `L`, and `E` series ThinkPads.
- **60fps Cyberpunk Direct2D HUD, Mini-HUD & Classic Toggle**: GPU-accelerated dark console (`ID2D1DeviceContext` + DXGI swap chain) featuring **smooth 60fps glowing radial arc tachometers** with Peak-RPM reticle ticks and crimson redline shifts, an always-on-top **Compact Floating Mini-HUD** overlay, a **flickering neon-red Emergency Protocol** overlay with auto-scrolling fault logs, a **Direct2D HLSL screen-space glitch pixel shader** triggered at high thermal thresholds, and a **1-click live switch** to the classic Win32 dialog (`Standard` & `SlimDialog`).
- **Spectrum Sensor Heatmap & Inline Calibration**: Color-shifting 5-stop gradient bars (`#00F0FF -> #00FF9F -> #FCEE0A -> #FF7A00 -> #FF2A3C`) across all 12 ThinkPad EC thermal registers (`0x78–0x7F`, `0xC0–0xC3`) with session peak-hold ticks, warming/cooling trend glyphs (`▲`/`▼`), click-to-ignore, and inline `-`/`+` `SensorOffset1..12` calibration.
- **Auto AC/Battery Switching & Independent Dual-Fan Curves**: Automatically shifts between AC (`Balanced`/`Performance`) and Battery (`Whisper`) thermal curves on `PBT_APMPOWERSTATUSCHANGE` in both Desktop and Service modes, paired with tactile Fan 1 & Fan 2 sliders (`0–7`, `MAX 64`, `BIOS 128`) and draggable step-curve breakpoint nodes.
- **Live EC Diagnostics & Dry-Run Sandbox Tab**: Built-in **EC Diagnostics** stage showing live hex/raw/biased register readouts (`0x2F`, `0x31`, `0x84–0x85`, `0x78–0xC3`) plus an interactive thermal workload simulator (`CPU` / `GPU` / `Ambient` sliders, **EC Error**, and **Fan Stall** fault injection) without touching physical fans.
- **HVCI / Core Isolation Ready (`PawnIO` -> `TVicPort` -> `WMI/ACPI`)**: Dynamically probes signed **PawnIO** (`PawnIOLib.dll` + `LpcThinkpadEC.bin` / `LpcACPIEC.bin`) first, falls back to `TVicPort.dll`, then built-in Windows WMI/ACPI thermal zones, and finally the Virtual Thermal Simulator.
- **Atomic Auto-Save INI & Headless Service (`-s`)**: Curve, offset, and mode changes atomically auto-save to `TPFanControl.ini` (`Write + MoveFileExW`) alongside `Export INI`, while the Session-0 service (`-i` / `-u`) logs telemetry and restores BIOS `0x80` on lid close, sleep, stop, or read-error fail-safe.

---

## Supported 2020–2026 ThinkPad Matrix

| Series | Models & Generations (2020–2026) | Silicon Platforms | Cooling & EC Topology |
| :--- | :--- | :--- | :--- |
| **X1** | X1 Carbon Gen 8–14 Aura · X1 Yoga / 2-in-1 Gen 5–11 · X1 Extreme Gen 3–5 | Intel Core (10th–13th Gen) & Core Ultra (Series 1/2/3) | Dual mini-fan unified (`0x1604/0x1600`) & Independent `0x31` split on X1 Extreme |
| **T** | T14 / T14s Gen 1–7 · T15 / T16 Gen 1–5 · **T14s Gen 6 ARM64** | Intel Core / Core Ultra, AMD Ryzen / Ryzen AI PRO, **Snapdragon X Elite** | Single blower (`Type1_1604`) + Native WMI/ACPI on Snapdragon X ARM64 |
| **P** | P1 Gen 3–9 · P15 / P17 · P16 Gen 1–3 · P14s / P15s / P16s Gen 1–6 | Intel Core / Core Ultra H/HX & AMD Ryzen PRO | **Independent Dual-Fan (`0x31` CPU + dGPU)** & Vapor Chamber curves |
| **Z** | Z13 Gen 1–2 · Z16 Gen 1–2 | AMD Ryzen PRO & Ryzen H + Radeon RX | Dual-fan (`Z16` independent `0x31` selector + `+2°C` boost hysteresis) |
| **L** | L13 / L14 / L15 / L16 Gen 1–7 | Intel Core / Core Ultra & AMD Ryzen | Single enterprise blower (`Type1_1604`) |
| **E** | E14 / E15 / E16 Gen 1–8 | Intel Core / Core Ultra & AMD Ryzen / Ryzen AI | Single fan (`Type1_1604` + WMI/ACPI fallback) |

---

## Tiered HVCI-Safe Hardware Architecture

```text
  TPFanCtrl3.exe (Single Self-Contained Binary · /MT Static CRT · x64 & ARM64)
  ├── Tier 2a: PawnIO Runtime Bind     ──▶ PawnIOLib.dll + LpcThinkpadEC / LpcACPIEC (HVCI Safe)
  ├── Tier 2b: TVicPort Runtime Bind   ──▶ TVicPort.dll (Legacy x64, 0x1604/0x1600 & 0x66/0x62)
  ├── Tier 1 : Native Windows WMI/ACPI ──▶ MSAcpi_ThermalZoneTemperature + PowrProf (Zero-Driver)
  └── Tier 3 : Virtual EC Simulator    ──▶ Safe dry-run physics model for curve & INI tuning
```

### ThinkPad 2020–2026 EC Register Map Reference

- **Port Pairs**: Primary Type 1 (`0x1604` ctrl / `0x1600` data) with automatic Type 2 (`0x66` ctrl / `0x62` data) handshake failover on timeout.
- **Fan Control & Tachometer**: `0x31` selects Fan 1 (`0x00`) or Fan 2 (`0x01`), `0x2F` writes discrete duty (`0–7`, `64` Disengaged, `0x80` BIOS Auto), and `0x84..0x85` reads 16-bit RPM with `> 0x1FFF` glitch suppression.
- **12-Sensor Thermal Matrix**: Primary bank `0x78–0x7F` (sensors 1–8: `cpu`, `aps`, `npu`/`crd`, `gpu`, `no5`, `vrm`, `bat`, `skn`) + extended bank `0xC0–0xC3` (sensors 9–12: `bus`, `pci`, `pwr`, `xc3`).

---

## Command-Line Flags, Service Mode & Global Hotkeys

| Flag / Shortcut | Action | Notes |
| :--- | :--- | :--- |
| `TPFanCtrl3.exe` | Launch Desktop Console & Tray Icon | Single-instance mutex (`Global\TPFanControlMutex01`) |
| `TPFanCtrl3.exe -i` (`-q`) | Install Headless Windows Service | Registers `TPFanCtrl3` auto-start service (`-q` suppresses dialogs) |
| `TPFanCtrl3.exe -u` (`-q`) | Uninstall Windows Service | Stops active service cleanly before removal |
| `TPFanCtrl3.exe -s` | Run as Session-0 Windows Service | Dispatched by SCM; restores BIOS `0x80` on stop/shutdown |
| `TPFanCtrl3.exe -d` | Enable Verbose Diagnostics | Streams PawnIO/EC register traces to `TPFanControl.log` |
| `Ctrl + Shift + B / S / M` | Switch **BIOS** / **Smart** / **Manual** | Global desktop hotkeys (`Hotkeys=1` in INI) |
| `Ctrl + Shift + 1 / 2` | Switch **Smart Mode 1** / **Smart Mode 2** | Instant thermal/acoustic preset switch |

---

## Backward-Compatible `TPFanControl.ini` Support

Existing `TPFanControl.ini` files load directly with zero migration needed. Legacy `TPFanCtrl2` keys (`Level=`, `Level2=`, `SensorOffset1..12=`, `IgnoreSensors=`, `ManModeExit=`, `Lev64Norm=`, `MaxReadErrors=`, `Log2File=`, `Log2csv=`) work alongside new `TPFanCtrl3` extensions (`ModelProfile=`, `DualFanIndependent=`, `ManFanSpeed2=`, `ManualFansLinked=`, `Fan2Level=`, `ThermalProfile=`, `TransportMode=`). Built-in **INI Validator & One-Click Export** checks monotonic breakpoints, `Lev64Norm` pulsing risks, and hardware compatibility before saving.

---

## Building from Source (Zero External Packages Required)

No NuGet packages, `vcpkg` manifests, or external SDKs are needed—only standard Windows 10/11 SDK headers and Visual Studio 2022 (`v143` 17.10+) or Visual Studio 2026 with **C++26** (`/std:c++latest` + `/Zc:__cplusplus`) and **CMake 3.25+**.

### Visual Studio 2022 / MSBuild (`x64` & `ARM64`)
```powershell
msbuild TPFanCtrl3.sln /p:Configuration=Release /p:Platform=x64 /m
msbuild TPFanCtrl3.sln /p:Configuration=Release /p:Platform=ARM64 /m
```
Standalone executables are written to `bin\x64\Release\TPFanCtrl3.exe` and `bin\ARM64\Release\TPFanCtrl3.exe`.

### CMake Presets & Unit Tests
```powershell
cmake --preset x64-release
cmake --build --preset x64-release
ctest --test-dir build/x64 -C Release --output-on-failure
```

### Release Candidate (`.exe`) Packaging & Windows Installation
End users on Windows 10/11 need the compiled standalone **`TPFanCtrl3.exe`** (built with MSVC `/MT` static CRT on Windows). After resolving the open T14 Gen 1 hardware checks (`O-1`..`O-3`, `O-7`) in `docs/SESSION_LOG_V3_WINDOWS_MSVC_T14GEN1.md`, generate a verified Release Candidate ZIP + SHA-256 checksum bundle on Windows:

```powershell
# Builds Release TPFanCtrl3.exe, runs ctest, verifies /MT via dumpbin, and writes dist\TPFanCtrl3-v3.0.0-rc1-win-x64.zip
powershell -ExecutionPolicy Bypass -File .\packaging\Build-ReleaseCandidate.ps1 -Version "3.0.0-rc1" -Arch x64
```

Users can either run **`TPFanCtrl3.exe`** portably (**Run as administrator**), or install it cleanly to `C:\Program Files\TPFanCtrl3\` (Start Menu shortcut + optional Session-0 service):

```powershell
powershell -ExecutionPolicy Bypass -File .\Install-TPFanCtrl3.ps1 -InstallService
powershell -ExecutionPolicy Bypass -File .\Uninstall-TPFanCtrl3.ps1
```

### Windows 11 & ThinkPad T14 Gen 1 Validation Docs
- [MASTERPROMPT.md](MASTERPROMPT.md) — Step-by-step Windows 11 handover constitution & 7-phase checklist
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — Complete codebase, EC register map & Direct2D shader blueprint
- [docs/BUILD_AND_TEST_WINDOWS.md](docs/BUILD_AND_TEST_WINDOWS.md) — MSVC `/W4` build playbook, `/MT` binary checks & fix recipes
- [docs/T14_GEN1_HARDWARE_VALIDATION.md](docs/T14_GEN1_HARDWARE_VALIDATION.md) — Real-hardware ThinkPad T14 Gen 1 safety & verification guide
- [docs/SESSION_LOG_V3_WINDOWS_MSVC_T14GEN1.md](docs/SESSION_LOG_V3_WINDOWS_MSVC_T14GEN1.md) — Chronological MSVC / T14 Gen 1 build log & open hardware defects (`O-1`..`O-7`)

### Running the Web Simulation Build & Type Check
```bash
npm install
npm run lint     # TypeScript strict check (tsc --noEmit)
npm run build    # Production bundle verification
npm run dev      # Interactive simulator on http://localhost:3000
```

---

<div align="center">

**Keywords**: *ThinkPad Fan Control · TPFanControl Windows 11 · ThinkPad X1 Carbon Gen 8–14 Fan Control · ThinkPad P1 P16 Dual Fan Control · ThinkPad T14 T14s AMD Ryzen & Snapdragon X ARM64 · PawnIO HVCI Safe ThinkPad EC Tool*

Released into the public domain under the **Unlicense** — see [LICENSE](LICENSE).

</div>
