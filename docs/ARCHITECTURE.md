# TPFanCtrl3 — Complete Technical Architecture Map

This document is the exact blueprint of the codebase so any engineer or AI assistant can locate every symbol, register, render pass, and safety invariant without guessing.

---

## 1. Repository File Map

```text
TPFanCtrl3/
├── CMakeLists.txt                   # CMake 3.25+ C++26 build (static /MT CRT, WIN32 app + CoreTests)
├── CMakePresets.json                # x64-release and arm64-release VS 2022 presets
├── TPFanCtrl3.sln                   # Visual Studio 2022/2026 Solution (Debug/Release x64 & ARM64)
├── TPFanCtrl3.vcxproj               # MSBuild C++26 (stdcpplatest) project (keep synced with CMakeLists.txt)
├── MASTERPROMPT.md                  # AI handover constitution & phase checklist
├── docs/
│   ├── ARCHITECTURE.md              # This file
│   ├── BUILD_AND_TEST_WINDOWS.md    # Exact MSVC/CMake commands + known Windows fix recipes
│   └── T14_GEN1_HARDWARE_VALIDATION.md # ThinkPad T14 Gen 1 real-hardware safety test guide
├── res/
│   ├── TPFanCtrl3.rc                # Icons, manifest (PerMonitorV2 DPI), VERSIONINFO (3.0.0.0)
│   ├── app.manifest                 # Common-Controls v6 + PerMonitorV2 DPI awareness
│   ├── resource.h                   # Control IDs, menu IDs, icon IDs, WM_APP_TRAY_CALLBACK
│   └── *.ico                        # App icon & colored tray icons (bw/blue/yellow/orange/red)
├── src/
│   ├── core/                        # Platform-independent C++26 domain logic (unit-tested)
│   │   ├── Types.hpp                # All enums, AppConfig, ThinkPadModelProfile, TelemetrySnapshot
│   │   ├── EcMemoryMap.hpp/.cpp     # 2020-2026 ThinkPad EC register map + RPM glitch filter + discrete stops
│   │   ├── ModelDatabase.hpp/.cpp   # 14 ThinkPad profiles (X1/T/P/Z/L/E 2020-2026), SMBIOS matcher
│   │   ├── IniConfig.hpp/.cpp       # TPFanControl.ini parser, serializer, validator, C<->F converter
│   │   ├── SmartCurveEngine.hpp/.cpp# Hysteresis engine, peak-hold, trends, glitch & emergency triggers
│   │   ├── FrameBudgetMonitor.hpp/.cpp # 60fps (16.67ms) Direct2D frame budget & drop logger
│   │   └── FileLogger.hpp/.cpp      # Thread-safe rotating TPFanControl.log, CSV & frame-budget logs
│   ├── hal/                         # Hardware Abstraction Layer (Tiered Transports)
│   │   ├── IEcTransport.hpp         # Abstract transport interface
│   │   ├── DynamicEcPortTransport.hpp/.cpp # Tier 2: PawnIOLib.dll -> TVicPort.dll + EC port failover
│   │   ├── WinAcpiWmiTransport.hpp/.cpp    # Tier 1: HVCI-safe WMI MSAcpi_ThermalZoneTemperature + Power Policy
│   │   └── VirtualEcTransport.hpp/.cpp     # Tier 3: Safe thermal & fault simulator (Sandbox)
│   └── win/                         # Native Windows 10/11 GUI, Shader, Tray & Service Host
│       ├── main.cpp                 # Entry point (wWinMain), CLI flags (-s/-i/-u/-q/-d), Service + Desktop host
│       ├── ModernConsoleWindow.hpp/.cpp # Direct2D 1.1 + DX11 + SwapChain1 Cyberpunk HUD + Emergency Overlay
│       ├── ThermalGlitchEffect.hpp/.cpp # Custom ID2D1EffectImpl + ID2D1DrawTransform + inline HLSL shader
│       ├── MiniHudWindow.hpp/.cpp   # Frameless topmost Direct2D compact floating HUD
│       ├── ClassicDialogWindow.hpp/.cpp # High-DPI Win32 classic TPFanControl layout
│       └── TrayIconHost.hpp/.cpp    # Shell_NotifyIconW + GDI dynamic temperature icon + context menu
├── tests/
│   └── CoreTests.cpp                # 14 C++26 unit test suites + constexpr static_assert checks
└── legacy/                          # Reference TPFanCtrl2 legacy source/ini files (DO NOT MODIFY)
```

---

## 2. Core Data Flow

```text
[Hardware / Simulator]
   IEcTransport::ReadTelemetry(EcRawState)
          │
          ▼
[SmartCurveEngine::StepCycle(timestamp)]
   1. Applies SensorOffsets & IgnoreSensors -> computes biasedTempC, peakTempC, trendDir, maxTempC
   2. Evaluates Glitch trigger: maxTempC >= iconLevels[1] -> glitchActive, glitchIntensity [0.28..1.0]
   3. Evaluates Thermal Emergency: maxTempC >= min(manModeExit, iconLevels[2]) -> criticalThermalEvent
   4. Evaluates Fan Hardware Stall: active fan command (fanCount_ aware) with 0 RPM for >=2 cycles -> fanHardwareFailure
   5. Evaluates Smart hysteresis curve (Fan 1, and Fan 2 if dualFanIndependent) or Manual / BIOS 0x80
   6. Writes fan command via IEcTransport::WriteFanLevel(fanIndex, level)
   7. Populates TelemetrySnapshot (including logs, csvRows, emergencyLog, 60-sample history)
          │
          ▼
[AppRuntime::SyncAllViews() in src/win/main.cpp]
   ├── FileLogger (flushes pendingFileLogs & pendingCsvRows to disk)
   ├── ModernConsoleWindow::SyncFromState(...)
   ├── ClassicDialogWindow::SyncFromState(...)
   ├── MiniHudWindow::SyncFromState(...)
   └── TrayIconHost::Update(...)
```

---

## 3. ThinkPad Embedded Controller (EC) Register Map

Defined in `src/core/EcMemoryMap.cpp`:

| Register / Port | Hex Address | Purpose |
|---|---|---|
| Type 1 EC Command / Data | `0x1604` / `0x1600` | Primary ThinkPad EC I/O ports (2020–2026 X1, T, P, Z, L, E) |
| Type 2 EC Command / Data | `0x66` / `0x62` | Standard ACPI EC fallback ports (automatic failover on timeout) |
| Fan Index Selector | `0x31` | `0x00` = Fan 1 (CPU), `0x01` = Fan 2 (GPU/AUX on dual-fan models) |
| Fan Duty Control | `0x2F` | `0..7` discrete speeds, `64` (`0x40`) full/disengaged, `128` (`0x80`) BIOS auto |
| Fan Tachometer RPM | `0x84` (LSB), `0x85` (MSB) | `rpm = (high << 8) | low`; values `> 0x1FFF` rejected as EC glitch |
| Thermal Sensor Bank 0 | `0x78` .. `0x7F` | Sensors 1–8 (`cpu`, `aps`, `pcm`/`crd`/`npu`/`stt`, `gpu`, `no5`, `vrm`/`x7d`, `bat`, `skn`/`x7f`) |
| Thermal Sensor Bank 1 | `0xC0` .. `0xC3` | Extended sensors 9–12 (`bus`, `pci`, `pwr`, `xc3`) |
| Bluetooth EC Toggle | Offset `58` (EDR) / `59` (Legacy) | Legacy ThinkPad EC radio toggle |

---

## 4. Direct2D + DX11 + HLSL Glitch Shader Pipeline

Implemented in `src/win/ModernConsoleWindow.cpp` + `src/win/ThermalGlitchEffect.cpp`:

1. **Factory & Registration**:
   - `ModernConsoleWindow::Create()` creates `ID2D1Factory1` and calls `RegisterThermalGlitchEffect(d2dFactory_)`.
2. **Device Stack (`CreateDeviceResources`)**:
   - `D3D11CreateDevice` with `D3D11_CREATE_DEVICE_BGRA_SUPPORT` (tries `D3D_DRIVER_TYPE_HARDWARE`, falls back to `D3D_DRIVER_TYPE_WARP`).
   - Queries `IDXGIDevice1`, sets `SetMaximumFrameLatency(1)`.
   - Creates `ID2D1Device` -> `ID2D1DeviceContext` (`rt_`).
   - Creates `IDXGISwapChain1` (`DXGI_FORMAT_B8G8R8A8_UNORM`, `DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL`, fallback `DXGI_SWAP_EFFECT_DISCARD`).
   - Creates two `ID2D1Bitmap1` surfaces (`CreateSwapChainBitmaps`):
     - `targetBitmap_`: wraps DXGI backbuffer (`D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW`).
     - `sceneBitmap_`: offscreen render target (`D2D1_BITMAP_OPTIONS_TARGET`) used only during glitch bursts.
   - Creates `glitchEffect_` via `rt_->CreateEffect(kClsidThermalGlitchEffect, &glitchEffect_)`.
3. **Per-Frame Rendering (`Render`)**:
   - Normal frame (`useGlitchPass == false`): draws directly into `targetBitmap_`.
   - High-temp periodic burst (`useGlitchPass == true`, triggered on `2.4s` cadence in `StepAnimation`):
     1. Draws entire HUD (including Emergency Protocol overlay if open) into `sceneBitmap_`.
     2. Switches `rt_->SetTarget(targetBitmap_)`.
     3. Feeds `sceneBitmap_` into `glitchEffect_` with `Time` (`glitchClockSec_`) and `Intensity` (`glitchBurstIntensity_`).
     4. Calls `rt_->DrawImage(glitchEffect_)`.
   - Calls `rt_->EndDraw()` then `swapChain_->Present(0, 0)`.
   - Handles `D2DERR_RECREATE_TARGET`, `DXGI_ERROR_DEVICE_REMOVED`, and `DXGI_ERROR_DEVICE_RESET` by calling `DiscardDeviceResources()`.

---

## 5. Threading & Synchronization Rules

- **Desktop Mode**: Single-threaded Win32 message loop on the UI thread (`msgHostHwnd` owns `WM_TIMER` polling, `WM_HOTKEY`, `WM_POWERBROADCAST`, and tray callbacks). No background worker threads mutate `AppRuntime`.
- **Service Mode (`-s`)**: `ServiceMain` runs the polling loop while `ServiceCtrlHandlerEx` runs on the SCM control thread. ALL shared state (`gSvc.engine`, `gSvc.transport`, `gSvc.config`, `gSvc.logger`) MUST be guarded by `std::lock_guard<std::mutex> lock(gSvc.runtimeMutex)`.
- **FileLogger**: Internally thread-safe via `mtx_` (`std::mutex`).

---

## 6. CLI Flags (`src/win/main.cpp`)

| Flag | Behavior |
|---|---|
| *(none)* | Launches desktop tray + Modern Dark Console (or configured `UiTheme`) |
| `-d` or `/d` | Enables verbose debug tracing to `TPFanControl.log` + `OutputDebugStringW` |
| `-q` or `/q` | Suppresses interactive MessageBox dialogs (silent mode for service install/uninstall/already-running) |
| `-i` or `/i` | Installs `TPFanCtrl3` Windows Service (`SERVICE_AUTO_START`, invokes `"<exe>" -s`) — requires Administrator |
| `-u` or `/u` | Stops and uninstalls `TPFanCtrl3` Windows Service — requires Administrator |
| `-s` or `/s` | Runs as Session-0 Windows Service via `StartServiceCtrlDispatcherW` |
