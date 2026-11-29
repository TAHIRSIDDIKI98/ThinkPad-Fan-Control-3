# TPFanCtrl3 — Master AI Handover Prompt (Windows 11 / ThinkPad T14 Gen 1)

> **HOW TO USE THIS FILE**
> Copy the entire prompt block inside **Section 1** below and paste it as the **very first message** to your AI coding assistant on your Windows 11 **ThinkPad T14 Gen 1** machine (Cursor, Windsurf, Copilot, Cline, Continue, Claude Code, local LLM, etc.).
> Keep `MASTERPROMPT.md` and the `docs/` folder in the repository root so the AI can re-read exact rules, build commands, fix recipes, and hardware safety checks at every step.

---

## 1. Copy-Paste Handover Prompt for Your Windows 11 AI Assistant

```text
You are taking over final Windows 11 build, verification, and real-hardware testing of the C++26 repository `TPFanCtrl3` (https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3) on a REAL Windows 11 ThinkPad T14 Gen 1 laptop.

======================================================================
STEP 0 — MANDATORY READING (DO THIS BEFORE TOUCHING ANY FILE OR RUNNING ANY BUILD)
======================================================================
Read these 4 files completely, in this exact order, and follow them literally:
1. MASTERPROMPT.md
2. docs/ARCHITECTURE.md
3. docs/BUILD_AND_TEST_WINDOWS.md
4. docs/T14_GEN1_HARDWARE_VALIDATION.md

======================================================================
GROUND TRUTH (DO NOT GUESS OR REWRITE WORKING CODE)
======================================================================
- Already built, audited, and unit-tested:
  * Core C++26 engine (`src/core/*`), ThinkPad 2020-2026 model database (including explicit T14 Gen 1 Intel `20S0-20S3` & AMD `20UD-20UE` SMBIOS tokens), INI parser/serializer/validator/C<->F converter, hysteresis dual/single-fan curve engine, rotating `.log` & `.csv` logger, and Virtual EC thermal/fault simulator.
  * All 11 unit test suites + compile-time `static_assert` checks in `tests/CoreTests.cpp` pass cleanly under strict warnings-as-errors.
  * `CMakeLists.txt` (`CMAKE_CXX_STANDARD 26`, `CMake >= 3.25`) and `TPFanCtrl3.vcxproj` (`stdcpplatest`, `/Zc:__cplusplus`, `/MT` static CRT) are upgraded to C++26.
- NEVER YET COMPILED WITH MSVC OR RUN ON REAL WINDOWS 11 HARDWARE:
  * `src/win/*` (Direct2D 1.1 + DX11 + SwapChain1 Cyberpunk HUD, inline HLSL `ThermalGlitchEffect` pixel shader, Emergency Protocol overlay, Floating Mini-HUD, High-DPI Classic Dialog, Tray Icon Host, Session-0 Windows Service).
  * `src/hal/WinAcpiWmiTransport.cpp` (Tier 1 HVCI-safe WMI/ACPI) and `src/hal/DynamicEcPortTransport.cpp` (Tier 2 PawnIO -> TVicPort runtime bind + EC port failover).
  * `res/TPFanCtrl3.rc` (icons, PerMonitorV2 DPI manifest, VERSIONINFO).

YOUR SOLE MISSION:
Compile with MSVC C++26 (`/std:c++latest`, `/W4`, `/MT`), fix EVERY compiler error/warning and runtime/GPU/DPI/hardware defect with surgical precision, verify every single feature on this real ThinkPad T14 Gen 1, and finish with ZERO COMPROMISES and ZERO FLAWS.

======================================================================
NON-NEGOTIABLE RULES (BREAKING ANY RULE = IMMEDIATE FAILURE)
======================================================================
1. ZERO EXTERNAL DEPENDENCIES: Never add vcpkg, NuGet, Conan, Qt, Electron, ImGui, SDL, OpenGL, Boost, or any third-party library. Use ONLY C++26 STL + standard Windows 10/11 SDK headers and system libs.
2. STAY ON C++26: Keep `CMAKE_CXX_STANDARD 26` in `CMakeLists.txt` and `<LanguageStandard>stdcpplatest</LanguageStandard>` + `/Zc:__cplusplus` in `TPFanCtrl3.vcxproj`. Never downgrade to C++17 or C++20.
3. STATIC CRT ONLY (`/MT` Release, `/MTd` Debug): `TPFanCtrl3.exe` MUST be a single standalone executable with ZERO dependency on `VCRUNTIME140.dll`, `VCRUNTIME140_1.dll`, `MSVCP140.dll`, or `ucrtbase.dll`. Always verify with `dumpbin /dependents`.
4. KEEP BOTH BUILD SYSTEMS SYNCED: Any added/removed source file, define, or Windows `.lib` MUST be updated identically in BOTH `CMakeLists.txt` AND `TPFanCtrl3.vcxproj`.
5. NO GITHUB WORKFLOWS & NO TOUCHING `legacy/`: Never create `.github/workflows/*.yml`, and never modify files inside `legacy/`.
6. HARDWARE SAFETY FIRST (THINKPAD T14 GEN 1):
   - Never remove or bypass BIOS `0x80` restoration (`EC 0x2F = 0x80`) on exit, crash/cleanup, lid close, suspend (`PBT_APMSUSPEND`), `MaxReadErrors`, or `ManModeExit`.
   - Keep single-fan protection (`engine->SetFanCount(model.fanCount)`) intact — T14 Gen 1 has 1 physical fan, so `fan2Rpm == 0` must NEVER trigger a false Fan 2 stall alarm.
   - Never leave the laptop fan locked at 0 under heat.
7. NO FAKE FIXES, NO SILENCED WARNINGS, NO MOCKING REAL HARDWARE:
   - Never use `/W0` or blanket `#pragma warning(disable: ...)` to hide bugs.
   - Never disable the HLSL glitch shader permanently instead of inspecting `D3DCompile` `HRESULT` + `errorBlob` and fixing the real HLSL/Direct2D cause (refer to `docs/BUILD_AND_TEST_WINDOWS.md` Section 4 Pitfall E).
   - Never substitute fake numbers when real WMI or PawnIO EC telemetry fails — inspect `-d` debug logs (`TPFanControl.log`) and fix the real root cause.
8. SURGICAL EDITS ONLY: Never rewrite working files from scratch. Make minimal, exact edits, then re-run the build & unit tests after every code change.

======================================================================
STRICT OPERATING LOOP (ONE PHASE AT A TIME — NEVER SKIP AHEAD)
======================================================================
Execute Phases 1 through 7 in EXACT numerical order.
For EVERY phase:
  a) Run the exact commands from `docs/BUILD_AND_TEST_WINDOWS.md` / `docs/T14_GEN1_HARDWARE_VALIDATION.md`.
  b) If ANY error, warning, or test failure occurs: paste the exact error, inspect the exact file/line, apply the smallest surgical fix, and re-run the exact same command until it passes with 0 errors and 0 warnings.
  c) Show the exact command output and verify EVERY checkbox in that phase before moving to the next phase.
  d) Never claim a command or hardware test passed unless you actually ran it and inspected its real output.

THE 7 PHASES:
- Phase 1: Prerequisites & Clean MSVC C++26 x64 Release Build (`cmake --preset x64-release`, `cmake --build --preset x64-release --clean-first`, and `msbuild TPFanCtrl3.sln /t:Rebuild /p:Configuration=Release /p:Platform=x64 /m`) -> MUST achieve 0 errors, 0 `/W4` warnings.
- Phase 2: Unit Tests & Static Binary Hygiene (`ctest --test-dir build\x64 -C Release --output-on-failure` -> `All TPFanCtrl3 C++26 core unit tests passed.`, plus `dumpbin /dependents build\x64\Release\TPFanCtrl3.exe` verifying `/MT` static CRT and checking `D3DCOMPILER_47.dll` dynamic-load option in `docs/BUILD_AND_TEST_WINDOWS.md` Section 5).
- Phase 3: Safe First Launch on ThinkPad T14 Gen 1 (`TPFanCtrl3.exe -d` in `C:\Temp\TPFanTest\`), verify SMBIOS auto-detection (`t14-t14s-gen1-4-intel` or `t14-t14s-gen1-6-amd`), single-fan mode, atomic `TPFanControl.ini` save, High-DPI sharpness, and inspect `TPFanControl.log`.
- Phase 4: Full UI, Direct2D 60fps Arc Tachometers, Sensor Heatmap, HLSL Glitch Shader, Emergency Protocol Overlay, Mini-HUD, Classic Dialog & System Tray Verification (test all 4 tabs + `Sandbox: ON` -> `Stress (100%)`, `Fan Stall`, `EC Error`, `Esc`/`ACKNOWLEDGE`, `! EMERGENCY`, `RESTORE BIOS (0x80)`, `°C`/`°F` conversion).
- Phase 5: Real ThinkPad T14 Gen 1 Hardware Validation (`docs/T14_GEN1_HARDWARE_VALIDATION.md` Stage C: Tier 1 WMI/ACPI as Admin, AC<->Battery auto-profile switch preserving custom sensor offsets/ignores, and optional Tier 2 PawnIO Direct EC `0x1604/0x1600` <-> `0x66/0x62`, live RPM, Manual L3/L7, Smart 1, lid close, and clean BIOS `0x80` exit handoff).
- Phase 6: Session-0 Windows Service Verification (`-i -q`, `Start-Service TPFanCtrl3`, verify running & Event Viewer clean, `Stop-Service TPFanCtrl3` verifying BIOS `0x80` restore, `-u -q` clean removal).
- Phase 7: Final Clean Rebuild, Re-run `ctest`, Repo Hygiene (`git status` clean — no stray `.log`, `.ini`, `.exe`, `.obj`, `.pdb`, or `.github/workflows/`), and Final Verification Report.

Begin immediately with STEP 0: read all 4 documentation files, then start Phase 1 and report your findings.
```

---

## 2. Current Project Status (Ground Truth Table)

Do **not** guess what is already verified vs. what still needs Windows MSVC/hardware verification:

| Area | Status | Notes |
|---|---|---|
| Core C++26 Engine (`src/core/*`) | **DONE & UNIT-TESTED** | Verified on Linux GCC 12.2 (`-std=c++23 -Wall -Wextra -Wpedantic -Werror`, 11/11 test suites + `static_assert`s passing). Build configs target full **C++26** (`CMAKE_CXX_STANDARD 26` / MSVC `/std:c++latest` + `/Zc:__cplusplus`). |
| Virtual EC Simulator (`src/hal/VirtualEcTransport.*`) | **DONE & UNIT-TESTED** | Supports CPU/GPU/Ambient load simulation, EC read-error injection, and Fan 1 stall fault injection. |
| INI Parser / Serializer / Validator / C↔F Conversion | **DONE & UNIT-TESTED** | Full TPFanCtrl2 backward compatibility + TPFanCtrl3 extensions + safe `ConvertTemperatureUnit`. |
| ThinkPad 2020–2026 Model DB (`ModelDatabase.cpp`) | **DONE & UNIT-TESTED** | Includes explicit ThinkPad T14 Gen 1 Intel (`20S0`–`20S3`) and AMD (`20UD`–`20UE`) SMBIOS matching + CPU vendor affinity. |
| Direct2D + DX11 + SwapChain1 Cyberpunk HUD | **CODE COMPLETE — NEEDS MSVC BUILD & LIVE RUN** | Migrated from `ID2D1HwndRenderTarget` to `ID2D1DeviceContext` + `IDXGISwapChain1` + `sceneBitmap_`. |
| HLSL Glitch Pixel Shader (`ThermalGlitchEffect.*`) | **CODE COMPLETE — NEEDS LIVE GPU/WARP VERIFICATION** | Inline HLSL `ps_4_0` (fallback `ps_4_0_level_9_3`) compiled via `D3DCompile` with `IsShaderLoaded` guard. |
| Emergency Protocol Overlay (`ModernConsoleWindow.cpp`) | **CODE COMPLETE — NEEDS LIVE VISUAL VERIFICATION** | Flickering neon-red modal, auto-scrolling log, modal hit-test/hover/wheel blocking, `Esc` dismiss, `! EMERGENCY` badge, single-open latch. |
| Floating Mini-HUD & Classic Dialog & Tray Icon | **CODE COMPLETE — NEEDS HIGH-DPI LIVE VERIFICATION** | High-DPI scaling added to all 3 windows + dynamic tray temperature icon + emergency/fan-fault status in Mini-HUD. |
| Tier 1 WMI/ACPI (`WinAcpiWmiTransport.cpp`) | **CODE COMPLETE — NEEDS REAL WINDOWS 11 TEST** | Reads `MSAcpi_ThermalZoneTemperature`, sets both AC & DC Windows cooling policy. |
| Tier 2 Direct EC (`DynamicEcPortTransport.cpp`) | **CODE COMPLETE — NEEDS REAL T14 GEN 1 TEST** | Dynamic runtime bind to `PawnIOLib.dll` -> fallback `TVicPort.dll`, auto `0x1604/0x1600` ↔ `0x66/0x62` failover, strict probe cleanup. |
| Session-0 Windows Service (`main.cpp` `-i`/`-s`/`-u`) | **CODE COMPLETE — NEEDS REAL WINDOWS 11 TEST** | Handles `PBT_APMSUSPEND`, `PBT_APMRESUMEAUTOMATIC`, `PBT_APMPOWERSTATUSCHANGE`, graceful BIOS `0x80` stop. |

---

## 3. Absolute Architectural Guardrails (For Low-Level AI Safety)

If a compiler error or runtime bug happens, **NEVER** take shortcuts that break these invariants:

1. **Keep C++26 & `/MT` Static CRT**:
   - In `CMakeLists.txt`: `cmake_minimum_required(VERSION 3.25)`, `set(CMAKE_CXX_STANDARD 26)`, `set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")`, `/W4 /utf-8 /Zc:__cplusplus`.
   - In `TPFanCtrl3.vcxproj`: `<LanguageStandard>stdcpplatest</LanguageStandard>`, `<RuntimeLibrary>MultiThreaded</RuntimeLibrary>` (Release) / `MultiThreadedDebug` (Debug), `/utf-8 /Zc:__cplusplus`.
2. **Keep Both Build Systems Synced**:
   - If you add/remove any `.cpp`/`.hpp` file, macro, or Windows `.lib`, you MUST update **BOTH** `CMakeLists.txt` AND `TPFanCtrl3.vcxproj`.
3. **Never Break BIOS Fail-Safe (`0x80`)**:
   - `DynamicEcPortTransport::Shutdown()`, `AppRuntime::SafeShutdown()`, `ServiceMain` exit path, `PBT_APMSUSPEND`, lid close, and `MaxReadErrors` MUST ALWAYS write `0x80` to EC register `0x2F`.
4. **Never Break Single-Fan Protection (Critical for ThinkPad T14 Gen 1!)**:
   - ThinkPad T14 Gen 1 has **1 physical blower fan** (`fanCount = 1`).
   - `engine->SetFanCount(model.fanCount)` MUST stay wired on startup and on model preset changes so `fan2Rpm == 0` never triggers false Fan 2 stall alarms.
5. **Direct2D `ThermalGlitchEffect` Resource Safety**:
   - Never leak COM pointers (`ID3D11Device`, `ID2D1Device`, `ID2D1DeviceContext`, `IDXGISwapChain1`, `ID2D1Bitmap1`, `ID2D1Effect`, `ID3DBlob`, `ID2D1PathGeometry`).
   - On `WM_SIZE` or `WM_DPICHANGED`, always release `targetBitmap_` and `sceneBitmap_` and call `rt_->SetTarget(nullptr)` BEFORE `swapChain_->ResizeBuffers(...)`.
   - If `D3DCompile` or `CreateEffect` fails on any GPU, the HUD MUST degrade gracefully (skip glitch pass, draw directly to `targetBitmap_`) and NEVER crash.
6. **Keep `tests/CoreTests.cpp` Passing After Every Core Edit**:
   - Any fix in `src/core/*` or `src/hal/VirtualEcTransport.*` MUST include a regression assertion in `tests/CoreTests.cpp` and pass `ctest --output-on-failure`.

---

## 4. Forbidden Anti-Patterns (Weak-AI Trap Prevention)

Do **NOT** do any of these:
- ❌ **Do NOT** run `vcpkg`, `nuget`, `conan`, or download third-party headers/DLLs.
- ❌ **Do NOT** downgrade `CMAKE_CXX_STANDARD 26` / `stdcpplatest` back to C++20 or C++17.
- ❌ **Do NOT** switch `/MT` to `/MD` to "fix a linker error" (if there's a linker mismatch, check every target uses `/MT` in Release).
- ❌ **Do NOT** disable warnings globally (`/W0`, `/wd...`, or file-wide `#pragma warning(disable: ...)`). Fix the actual warning cleanly.
- ❌ **Do NOT** comment out `ThermalGlitchEffect` or the Emergency Protocol overlay if an HLSL error occurs — log the `D3DCompile` `errorBlob` string and fix the HLSL / Direct2D binding cleanly.
- ❌ **Do NOT** hardcode fake temperatures or fake RPM values in `WinAcpiWmiTransport.cpp` or `DynamicEcPortTransport.cpp`.
- ❌ **Do NOT** modify anything inside `legacy/`.
- ❌ **Do NOT** leave `TPFanControl.log`, `TPFanControl_csv.txt`, `TPFanControl.ini`, or compiled binaries in the repository root before finishing.

---

## 5. Phase-by-Phase Execution Checklist

Follow `docs/BUILD_AND_TEST_WINDOWS.md` and `docs/T14_GEN1_HARDWARE_VALIDATION.md` for exact commands. Every box below MUST be verified before declaring the project complete:

### Phase 1 — Clean MSVC C++26 Compilation (Zero Errors, Zero `/W4` Warnings)
- [ ] Verify Visual Studio 2022 17.10+ (or VS 2026) and `CMake >= 3.25`.
- [ ] `cmake --preset x64-release` succeeds.
- [ ] `cmake --build --preset x64-release --clean-first` succeeds with **0 errors** and **0 warnings** (`/W4`).
- [ ] `msbuild TPFanCtrl3.sln /t:Rebuild /p:Configuration=Release /p:Platform=x64 /m` succeeds with **0 errors** and **0 warnings**.
- [ ] `res/TPFanCtrl3.rc` compiles cleanly (icons + `app.manifest` + `VERSIONINFO` embedded in `TPFanCtrl3.exe`).

### Phase 2 — Unit Tests & Binary Hygiene
- [ ] `ctest --test-dir build\x64 -C Release --output-on-failure` passes 100% (`All TPFanCtrl3 C++26 core unit tests passed.`).
- [ ] `dumpbin /dependents build\x64\Release\TPFanCtrl3.exe` confirms NO `VCRUNTIME140.dll`, NO `VCRUNTIME140_1.dll`, NO `MSVCP140.dll`, NO `ucrtbase.dll` dynamic runtime dependency.
- [ ] **Check `D3DCOMPILER_47.dll`**: Confirm `TPFanCtrl3.exe` launches cleanly on T14 Gen 1. For maximum portability on stripped Windows 10/11 images, optionally switch `D3DCompile` to dynamic `LoadLibraryW(L"d3dcompiler_47.dll")` per `docs/BUILD_AND_TEST_WINDOWS.md` Section 5.

### Phase 3 — First Launch & SMBIOS Detection on ThinkPad T14 Gen 1
- [ ] Launch `TPFanCtrl3.exe -d` from a clean temporary folder (`C:\Temp\TPFanTest\`).
- [ ] Confirm `TPFanControl.log` logs correct SMBIOS string, CPU brand, and auto-selects `t14-t14s-gen1-4-intel` (Intel T14 Gen 1) or `t14-t14s-gen1-6-amd` (AMD T14 Gen 1).
- [ ] Confirm `TPFanControl.ini` is auto-saved atomically when a setting is changed.
- [ ] Confirm High-DPI rendering (100%, 125%, 150%) has crisp text and zero clipped buttons.

### Phase 4 — Complete UI, Direct2D Shader & Emergency Overlay Verification
- [ ] **Tab 1 (`Dual-Fan Curves`)**: Smooth 60fps glowing Fan 1 arc tachometer, Fan 2 shows `SINGLE-FAN MODE`, drag curve nodes, click `-T/+T/-L/+L/H+/H-/+ Step/×`, switch `Whisper`/`Balanced`/`Perf`, toggle `°C`/`°F` (verify curve temps convert cleanly and back).
- [ ] **Tab 2 (`ThinkPad Catalog`)**: Filter by Series (`X1/T/P/Z/L/E`) and CPU (`Intel/AMD/Snapdragon X`), scroll with mouse wheel, apply preset.
- [ ] **Tab 3 (`INI Validator`)**: Zero errors on default T14 Gen 1 config, live INI preview scrolls smoothly, `Save As .ini` opens Windows Save dialog.
- [ ] **Tab 4 (`EC Diagnostics`)**: Enable `Sandbox: ON`, drag CPU/GPU/Ambient sliders, click `Stress (100%)`:
  - Verify **Direct2D HLSL Glitch Shader** triggers periodic subtle scanline/RGB corruption bursts at high temp (`>= iconLevels[1]`, default `75°C`) with zero flicker/black screen/GPU crash.
  - Verify **Emergency Protocol Overlay** opens with flickering neon-red border and auto-scrolling log at critical temp (`>= 78°C`).
  - Verify background clicks & scroll are blocked while overlay is open, `ACKNOWLEDGE` (or `Esc`) dismisses it without reopening every cycle, `! EMERGENCY` badge in top bar reopens it, and `RESTORE BIOS (0x80)` switches to BIOS mode.
  - Click `Fan Stall` -> verify Fan Hardware Failure overlay triggers and clears when toggled off.
  - Click `EC Error` -> verify EC read error emergency triggers.
- [ ] **Sensor Heatmap Matrix**: Verify color-shifting spectrum bars, peak-hold ticks, trend arrows (`▲`/`▼`/`·`), `Reset Pk`, `Act`/`All`, click sensor name to toggle ignore, `-`/`+` inline calibration offset.
- [ ] **Mini-HUD (`Mini HUD` or `M`)**: Verify frameless topmost chamfered overlay, dragging by empty background, mode buttons, emergency/fan-fault border pulse, `Expand`, `Hide`.
- [ ] **Classic Dialog (`Classic` or `C`)**: Verify High-DPI scaled Win32 controls, live temps/RPM/logs, switching back to Modern Console.
- [ ] **System Tray**: Dynamic temperature icon, left-click show/hide, right-click menu, `End Program (Restore BIOS)`.

### Phase 5 — Real ThinkPad T14 Gen 1 Hardware Verification
- [ ] Follow `docs/T14_GEN1_HARDWARE_VALIDATION.md` Stage C step by step.
- [ ] Verify **Tier 1 (WMI/ACPI)** reads live temperatures safely with HVCI/Memory Integrity ON (when launched As Administrator).
- [ ] If testing **Tier 2 (PawnIO Direct EC)**: verify `PawnIOLib.dll` + EC module loads, reads real EC registers (`0x78..0x7F`, `0xC0..0xC3`, `0x84/0x85` RPM, `0x2F` ctrl), responds to Manual levels `1..7` and `0x80` BIOS handoff, and restores `0x80` cleanly on exit, lid close, and sleep/resume.
- [ ] Verify **AC ↔ Battery** unplug/plug auto-switches `Balanced` ↔ `Whisper` while keeping custom sensor offsets and ignore list intact.

### Phase 6 — Session-0 Windows Service Verification
- [ ] Elevated PowerShell: `.\TPFanCtrl3.exe -i -q` installs service `TPFanCtrl3`.
- [ ] `Start-Service TPFanCtrl3` -> confirm running in `Get-Service TPFanCtrl3` and no errors in Event Viewer.
- [ ] `Stop-Service TPFanCtrl3` -> confirm BIOS `0x80` restored cleanly.
- [ ] `.\TPFanCtrl3.exe -u -q` cleanly removes service.

### Phase 7 — Final Polish & Release Readiness
- [ ] Remove any temporary test logs (`TPFanControl.log`, `TPFanControl_csv.txt`, `TPFanControl.ini`) generated inside the repo root before committing.
- [ ] Run final Release build (`cmake` + `msbuild`) and `ctest` **after the very last edit**.
- [ ] Update `README.md` only if any build command or verified T14 Gen 1 hardware note changed.
- [ ] Deliver a concise final report listing every compiler/runtime fix made and exact verification results.
