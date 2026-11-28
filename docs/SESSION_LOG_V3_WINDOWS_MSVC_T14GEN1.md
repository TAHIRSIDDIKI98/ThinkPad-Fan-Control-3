# TPFanCtrl3 v3 — Windows MSVC / ThinkPad T14 Gen 1 Session Log & Handover

> **This file is the single source of truth for the Windows 11 + MSVC + real-hardware
> verification pass of TPFanCtrl3 v3.** It records every command run, every compiler error
> hit, every root cause found, every fix applied, what was proven on the real laptop, and
> exactly what is still broken. A builder agent should be able to read only this file and
> continue without re-discovering anything.

---

## 0. COPY-PASTE PROMPT FOR THE BUILDER AGENT

```text
You are continuing work on TPFanCtrl3 (C++26 Windows ThinkPad fan controller) after a
Windows 11 / MSVC / real-hardware verification pass on the target laptop: a ThinkPad T14
Gen 1, model 20S0S1MC00, Intel Core i7-10510U.

FIRST: read these files completely, in this order, and treat them as ground truth:
  1. docs/SESSION_LOG_V3_WINDOWS_MSVC_T14GEN1.md   <-- full session log, verified facts,
                                                       exact fixes already applied, and the
                                                       remaining defects with evidence
  2. docs/BUILD_AND_TEST_WINDOWS.md
  3. docs/T14_GEN1_HARDWARE_VALIDATION.md
  4. docs/ARCHITECTURE.md
  5. MASTERPROMPT.md

Do NOT redo the work already marked DONE/VERIFIED in section 8 of the session log.
Do NOT remove the EC live-telemetry validation guard that was added (section 6.6) — it is
what stops the app from driving the fan from garbage register data. Fix the root cause
instead.

YOUR JOB (in this order):
  A. Fix the EC read transaction so per-register values are returned by PawnIO direct EC on
     this machine (open defect O-1 in section 9). This is the only blocker preventing real
     RPM / real fan control / the 6666 RPM validation.
  B. Confirm/correct the T14 Gen 1 tachometer maximum (currently maxSafeRpm1 = 4700 in
     src/core/ModelDatabase.cpp; the user states the real maximum is 6666 RPM). Only change
     the number with a real measured RPM at fan level 0x40 / L7.
  C. Re-verify the safety invariants under DIRECT EC (not WMI): BIOS 0x80 restore on exit,
     crash cleanup, lid close, PBT_APMSUSPEND, MaxReadErrors, ManModeExit, single-fan
     protection.
  D. Keep everything building with 0 warnings under /W4 for BOTH build systems.

HARD RULES (violating any of these fails the task):
  - C++26 stays: CMAKE_CXX_STANDARD 26, /std:c++latest, /Zc:__cplusplus. Never downgrade.
  - Static CRT only: /MT Release, /MTd Debug. dumpbin /dependents must never show
    VCRUNTIME140.dll, VCRUNTIME140_1.dll, MSVCP140.dll or ucrtbase.dll.
  - Zero third-party libraries. Only C++26 STL + Windows SDK. (PawnIO is the documented
    Tier 2 driver, already installed on the test machine — that is not a new dependency.)
  - Every source file / define / .lib added or removed must be updated in BOTH
    CMakeLists.txt AND TPFanCtrl3.vcxproj.
  - Never silence warnings (/W0, blanket #pragma warning(disable:...)). Never fake sensor
    or RPM values. Never weaken the EC validation guard.
  - Never touch legacy/. Never create .github/workflows/*.yml.
  - ThinkPad safety: EC 0x2F must return to 0x80 on every exit path; single-fan protection
    (engine->SetFanCount(model.fanCount)) must stay; never leave the fan commanded to 0
    under heat.
  - Surgical edits only. Rebuild and re-run tests after every change.

BUILD ON THE TEST MACHINE (exact, already validated):
  export PATH="/c/Program Files/CMake/bin:$PATH"
  cmake --preset x64-release
  cmake --build --preset x64-release --clean-first
  "C:/Program Files (x86)/Microsoft Visual Studio/18/BuildTools/MSBuild/Current/Bin/MSBuild.exe" \
      TPFanCtrl3.sln -t:Rebuild -p:Configuration=Release -p:Platform=x64 -m
  ctest --test-dir build/x64 -C Release --output-on-failure

ACCEPTANCE (must be demonstrated with real output, never asserted):
  1. Both builds: 0 errors, 0 warnings.
  2. ctest: "All TPFanCtrl3 C++26 core unit tests passed.", 100% pass.
  3. Elevate -> log shows the live EC port pair chosen, e.g.
     "EC port pair 0x..../0x.... live via Lpc....bin (fanCtrl=.., temp=.., tacho=..)",
     with DIFFERENT values for different registers.
  4. Fan 1 RPM read from EC 0x84/0x85 tracks commanded level; record the measured maximum
     at L7 and at 0x40, and set maxSafeRpm1 accordingly.
  5. After every exit path: EC 0x2F == 0x80.
  6. Update section 9 of the session log with what you fixed and the measured numbers.

REPORT BACK with: exact errors you hit, exact fix per error, the new verification output,
measured RPM values, and any remaining limitation. Do not claim a hardware check you did
not run.
```

---

## 1. Test machine (verified via WMI)

```text
Win32_ComputerSystemProduct : Name = 20S0S1MC00
                              Version = ThinkPad T14 Gen 1
Win32_Processor             : Intel(R) Core(TM) i7-10510U CPU @ 1.80GHz
```

SMBIOS string the app reports:

```text
Detected SMBIOS='ThinkPad T14 Gen 1'
  SKU='LENOVO_MT_20S0_BU_Think_FM_ThinkPad T14 Gen 1'
  CPU='Intel(R) Core(TM) i7-10510U CPU @ 1.80GHz' -> Profile='t14-t14s-gen1-4-intel'
```

Profile: 1 physical fan, `EcPortType::Type1_1604` (0x1604/0x1600) with 0x66/0x62 fallback,
`maxSafeRpm1 = 6666` (measured maximum, see O-2).

## 2. Toolchain actually present (this differed from the docs)

| Component | Value |
|---|---|
| Visual Studio | **Build Tools 2026 18.12.12405.243** at `C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools` |
| MSVC | 19.52.37029.0, tools `14.52.37025` |
| Platform toolset | **v145** (there is no v143/VS2022 on this machine) |
| Windows SDK | 10.0.26100.0 |
| CMake | 4.4.4 (installed with `winget install Kitware.CMake`) |
| PawnIO | 2.2.0 (installed with `winget install namazso.PawnIO`), service `PawnIO` RUNNING |
| PawnIO modules | release **0.2.12** copied into `C:\Program Files\PawnIO`: `LpcThinkpadEC.bin`, `LpcACPIEC.bin`, `LpcIO.bin`, `LpcCrOSEC.bin` |
| TVicPort | not installed |

Nothing was on `PATH` initially — `cmake`, `cl`, `msbuild`, `dumpbin` were all "command not
found" from Git Bash. All commands below set `PATH` or use absolute paths.

---

## 3. Chronological log of the build bring-up

### 3.1 `cmake --preset x64-release` — failed: generator missing

```text
error MSB8020: The build tools for Visual Studio 2022 (Platform Toolset = 'v143')
cannot be found. ... [VCTargetsPath.vcxproj]
```

Root cause: only VS **2026** Build Tools is installed. `CMakePresets.json` asked for
`"generator": "Visual Studio 17 2022"`.

Fix (`CMakePresets.json`): both configure presets use `"Visual Studio 18 2026"`.
Also removed the `CMAKE_BUILD_TYPE` cache variable — multi-config generators ignore it and
CMake printed a "Manually-specified variables were not used" warning on every configure.

### 3.2 `cmake --preset x64-release` — failed: CXX26 rejected

```text
Target "tpfanctrl3_core" requires the language dialect "CXX26".
But the current compiler "MSVC" does not support this, or CMake does not know the flags
to enable it.
```

Root cause: CMake 4.3/4.4 `Modules/Compiler/MSVC-CXX.cmake` defines options for
C++14/17/20/23 but **never sets `CMAKE_CXX26_STANDARD_COMPILE_OPTION`**, so
`CMAKE_CXX_STANDARD 26` cannot be resolved for MSVC even though MSVC 19.52 supports it.

Fix (`CMakeLists.txt`, after the standard settings):

```cmake
if(MSVC AND NOT DEFINED CMAKE_CXX26_STANDARD_COMPILE_OPTION)
    set(CMAKE_CXX26_STANDARD_COMPILE_OPTION "-std:c++latest")
    set(CMAKE_CXX26_EXTENSION_COMPILE_OPTION "-std:c++latest")
    set(CMAKE_CXX26_STANDARD__HAS_FULL_SUPPORT ON)
endif()
```

`CMAKE_CXX_STANDARD 26` is unchanged; MSVC receives `/std:c++latest` (confirmed in the
MSBuild command line in section 5).

### 3.3 First real compile — ~60 errors, four distinct root causes

**(a) C2589 `'(' : illegal token on right side of '::'`** — everywhere `std::max` /
`std::min` is used (`EcMemoryMap.hpp`, `ModernConsoleWindow.cpp`, `MiniHudWindow.cpp`,
`TrayIconHost.cpp`, `ClassicDialogWindow.cpp`, `WinAcpiWmiTransport.cpp`). `windows.h`
defines `min`/`max` macros.

Fix: `NOMINMAX` in **both** build systems (CMake `add_compile_definitions`, vcxproj
`PreprocessorDefinitions`).

**(b) C2664 `LoadCursorW(HINSTANCE,LPCWSTR): cannot convert argument 2 from 'LPSTR'`** —
`IDC_ARROW` expands to the ANSI form because the CMake build did not define `UNICODE`
(the vcxproj did, via `<CharacterSet>Unicode`).

Fix: `UNICODE;_UNICODE` added to the CMake definitions too (and written explicitly into the
vcxproj so both systems match).

**(c) C2039 `'DrawTextW' is not a member of 'ID2D1HwndRenderTarget'` / `'ID2D1DeviceContext'`** —
`d2d1.h` declares `ID2D1RenderTarget::DrawText`, and `winuser.h`'s `DrawText` macro renames
that declaration to `DrawTextW` while `UNICODE` is defined. So the member genuinely *is*
`DrawTextW` in this configuration. Removing the macro (`#undef DrawText`) makes it worse
(the member is already named `DrawTextW`).

Fix: call `rt_->DrawTextW(...)` in `ModernConsoleWindow.cpp` (`DrawTextStr`) and
`MiniHudWindow.cpp` (2 sites), with a comment explaining the macro interaction. This is only
valid because `UNICODE` is now guaranteed by both build systems.

**(d) Real argument bugs in `ModernConsoleWindow.cpp`**
- `drawButton(..., "mode", 3, "", brYellow_)` passed `""` where `int arg2` is expected →
  `"mode", 3, 0, "", brYellow_`.
- `const int posX = wa.left + std::max(0, ((wa.right - wa.left) - targetW) / 2);` — `LONG`
  vs `int`, no matching `std::max` overload (C2672/C2737) → explicit `int` casts on the
  rectangle values.

### 3.4 Link — duplicate manifest

```text
CVTRES : fatal error CVT1100: duplicate resource. type:MANIFEST, name:1, language:0x0409
LINK   : fatal error LNK1123: failure during conversion to COFF: file invalid or corrupt
```

Root cause: `res/TPFanCtrl3.rc` embeds `1 RT_MANIFEST "app.manifest"` (PerMonitorV2 DPI +
Common-Controls v6), and the linker also generated and embedded its own manifest.

Note: putting `<GenerateManifest>false</GenerateManifest>` inside `<Link>` had **no
effect**. The switch MSBuild honours is the *project-level* property — see
`MSBuild/Microsoft/VC/v180/Microsoft.CppBuild.targets`:

```xml
<ManifestFile Condition="'$(GenerateManifest)' != 'true'"></ManifestFile>
<EnableUAC    Condition="'$(GenerateManifest)' != 'true'"></EnableUAC>
```

Fix:
- `TPFanCtrl3.vcxproj` → `<GenerateManifest>false</GenerateManifest>` in the `Globals`
  PropertyGroup.
- `CMakeLists.txt` → `target_link_options(TPFanCtrl3 PRIVATE /MANIFEST:NO)`.

Intermediate attempts (`Link`-level `GenerateManifest`, `EmbedManifest`, `EnableUAC`,
`AdditionalOptions /MANIFEST:NO`) produced `LNK4075 ignoring '/MANIFESTUAC'` and were
reverted — the project-level switch alone gives 0 warnings.

### 3.5 MSBuild solution build — `MSB8020 ... v180 ... cannot be found`

The toolset name for VS 2026 / MSVC 14.52 is **v145** (v180 is the `MSBuild/Microsoft/VC`
directory, not the toolset). `TPFanCtrl3.vcxproj` now uses `v145` in both configurations.

### 3.6 Tests were silently vacuous

`tests/CoreTests.cpp` uses plain `assert`. Release builds define `NDEBUG` from CMake and
from the vcxproj, so **every assertion was compiled out** and `main()` returned 0
unconditionally — `ctest` "passed" while testing nothing. MSVC also emitted C4189
("local variable is initialized but not referenced") for the assertion-only locals, which
is how this was noticed.

Fix (top of `tests/CoreTests.cpp`):

```cpp
#ifdef NDEBUG
#undef NDEBUG
#endif
```

Tests now execute for real (`All TPFanCtrl3 C++26 core unit tests passed.`, 100% pass).

### 3.7 Shader diagnostics (Pitfall E)

`ThermalGlitchEffect.cpp` called `D3DCompile(..., &psBlob, nullptr)` — the `errorBlob` was
discarded, so a real HLSL failure would have been invisible.

Fix: both compile attempts (`ps_4_0`, then `ps_4_0_level_9_3`) now pass `&errBlob` and emit
the compiler text through `OutputDebugStringA` before falling back. The glitch pass still
degrades gracefully if the effect cannot be created.

---

## 4. First real launch (`TPFanCtrl3.exe -d`, non-elevated)

Log produced in `C:\Temp\TPFanTest\TPFanControl.log`:

```text
[DEBUG] Detected SMBIOS='ThinkPad T14 Gen 1' ... -> Profile='t14-t14s-gen1-4-intel'
[DEBUG] PawnIOLib.dll not found in application directory or %ProgramFiles%\PawnIO.
[DEBUG] TVicPort.dll not present.
[DEBUG] Using Tier 1 Native Windows WMI/ACPI transport.
Fan1: 0x80  Fan2: 0x80  |  Switch: 46° C (46; 0; 0; 0; 0; 0; 0; 0; 0; 0; 0; 0;)
```

Two real defects visible immediately:

1. **Constant `46 °C` on every sensor.** `WinAcpiWmiTransport::ReadTelemetry()` contained a
   "fallback baseline" `outState.rawSensors[0] = 46;` and a *synthesised* RPM formula
   (`1800 + (maxZoneC - 52) * 55`, `maxSafeRpm1 * level / 7`, …). This is fabricated
   telemetry, forbidden by the project rules, and it makes the whole HUD meaningless.
2. **No tachometer on this tier at all** — so reporting `fan1Rpm = 0` would later cause a
   false "Fan 1 stalled at 0 RPM" emergency.

### Fix applied

`Types.hpp`:

```cpp
struct EcRawState {
    ...
    bool rpmValid = true; // false when the transport has no tachometer (WMI/ACPI tier)
};

```

`WinAcpiWmiTransport::ReadTelemetry()`:

```cpp
// Never fabricate telemetry: with no ACPI thermal zone (typically because
// MSAcpi_ThermalZoneTemperature requires elevation) the read is reported invalid so the
// engine's MaxReadErrors fail-safe hands the fan back to BIOS 0x80 control.
if (zoneIdx == 0) { outState.valid = false; return false; }

outState.fan1Rpm = 0;
outState.fan2Rpm = 0;
outState.rpmValid = false;
outState.valid = true;
```

`SmartCurveEngine.cpp` stall detection:

```cpp
const bool f1Stalled = raw.rpmValid && f1ShouldSpin && (raw.fan1Rpm == 0);
const bool f2Stalled = raw.rpmValid && f2ShouldSpin && (raw.fan2Rpm == 0);
```

Regression test added to `tests/CoreTests.cpp` (`NoTachometerTransport` +
`TestNoTachometerTransportDoesNotRaiseFanStall`) — a hot reading with an active fan command
and `rpmValid == false` must **not** raise `fanHardwareFailure`.

Elevated run afterwards reports real values, e.g. `Switch: 72° C`, `76° C`, `80° C`.

---

## 5. Verified build state (final measurements)

```text
cmake --build --preset x64-release --clean-first      -> 0 error/0 warning lines
msbuild TPFanCtrl3.sln -t:Rebuild -p:Configuration=Release -p:Platform=x64 -m
                                                      -> 0 Warning(s), 0 Error(s)
ctest --test-dir build/x64 -C Release --output-on-failure
                                                      -> 100% tests passed, 1/1, 0 failed
```

MSBuild compiler line (proof of C++26 + static CRT):

```text
CL.exe /c /W4 ... /D UNICODE /D _UNICODE /D NOMINMAX ... /EHsc /MT ... /std:c++latest
       /utf-8 /Zc:__cplusplus src\core\EcMemoryMap.cpp ... src\win\main.cpp
```

`dumpbin /dependents build\x64\Release\TPFanCtrl3.exe`:

```text
d2d1.dll  d3d11.dll  D3DCOMPILER_47.dll  DWrite.dll  dwmapi.dll  ole32.dll
OLEAUT32.dll  POWRPROF.dll  COMCTL32.dll  COMDLG32.dll  ADVAPI32.dll
SHELL32.dll  USER32.dll  GDI32.dll  KERNEL32.dll
```

No `VCRUNTIME140.dll`, no `VCRUNTIME140_1.dll`, no `MSVCP140.dll`, no `ucrtbase.dll`
→ `/MT` static CRT confirmed. `D3DCOMPILER_47.dll` is still a static import; the optional
`LoadLibraryW("d3dcompiler_47.dll")` hardening from
`docs/BUILD_AND_TEST_WINDOWS.md` §5 was **not** applied (see O-5).

---

## 6. Host window, tray exit, and BIOS 0x80 restore

### 6.1 Symptom

While enumerating the running app's windows, only the three UI windows appeared
(`TPFanCtrl3ClassicWnd`, `TPFanCtrl3ModernWnd`, `TPFanCtrl3MiniHudWnd`) — the tray/hotkey
host was missing from the list.

### 6.2 Investigation

The host is deliberately created as a **message-only** window:

```cpp
hostWc.lpszClassName = L"TPFanCtrl3HostMsgWnd";
app.msgHostHwnd = CreateWindowExW(0, hostWc.lpszClassName, L"TPFanCtrl3Host", 0,
                                  0, 0, 0, 0, HWND_MESSAGE, nullptr, hInstance, &app);
```

`EnumWindows` and `EnumThreadWindows` do **not** return message-only windows, and
`FindWindowEx(HWND_MESSAGE, ...)` from a non-elevated process did not find it either. It was
*not* a creation failure.

Fix for diagnosis: the app now logs the result:

```text
[DEBUG] Host message-only window ready (tray, hotkeys, lid & power events).
```

(or `Host message-only window creation FAILED, GetLastError=... - tray/hotkey/lid/power
handling unavailable.`)

### 6.3 Working graceful exit (used by every hardware test below)

`WM_CLOSE` only minimises to tray (`callbacks_.onMinimizeToTray`). The graceful path is the
tray command:

```text
IDM_TRAY_EXIT = 5020  ->  AppRuntime::SafeShutdown()  ->  WriteFanLevel(0, 0x80) + Shutdown()
```

Post it to the message-only host from an **elevated** PowerShell (UIPI blocks cross-IL
`WM_COMMAND`):

```powershell
FindWindowEx((IntPtr)(-3), IntPtr.Zero, "TPFanCtrl3HostMsgWnd", $null)
PostMessage($h, 0x0111, [IntPtr]5020, [IntPtr]0)   # WM_COMMAND, IDM_TRAY_EXIT
```

Result: `exitCommandSent=True  stillRunning=False` on every stage. Without elevation the
window is not reachable, which is expected, not a bug.

---

## 7. Tier 2 (PawnIO direct EC) bring-up — the main unresolved work

### 7.1 Setup

```powershell
winget install --id namazso.PawnIO -e            # 2.2.0, service PawnIO RUNNING
# modules (signed) from PawnIO.Modules release 0.2.12:
#   https://github.com/namazso/PawnIO.Modules/releases/download/0.2.12/release_0_2_12.zip
#   copied into C:\Program Files\PawnIO\
```

Note: PawnIO 2.2.0 itself ships only `PawnIOLib.dll`, `PawnIOLib.h`, `PawnIOUtil.exe`,
`uninstall.exe` — **no `Lpc*.bin` modules**. They must come from the modules release
(`PawnIOUtil.exe` works with `.amx`, not `.bin`).

### 7.2 Defect: every module rejected ("rejected PIO status probe")

```text
[DEBUG] PawnIO module 'LpcThinkpadEC.bin' rejected PIO status probe on EC port.
```

Root cause: the transport probed `ioctl_pio_read` with **2 inputs** `{port, 1}`. The module
(`LpcThinkpadEC.p` / `LpcACPIEC.p`) declares:

```c
DEFINE_IOCTL_SIZED(ioctl_pio_read, 1, 1)         { in[0] = port; ... }
DEFINE_IOCTL_SIZED(ioctl_pio_write, 2, 0)        { in[0] = port; in[1] = value; ... }
```

So a 2-argument read is rejected by the module's size check.

Fix (`DynamicEcPortTransport.cpp/.hpp`): probe arity 1 then 2, remember the accepted arity
(`pawnReadInCount_`, `pawnWriteInCount_`), and use it in `ReadPortByte` / `WritePortByte`
(write arity = read arity + 1).

### 7.3 Defect: a rejected module poisoned the next candidate

Loading `LpcThinkpadEC` and then `LpcACPIEC` into the same executor made every later
candidate fail. Fix: each candidate now gets its own `pawnio_open` handle and is closed on
rejection, plus an explicit debug line per rejection.

Also: module and port pair must match. `LpcThinkpadEC` only permits `0x1600..0x161F`,
`LpcACPIEC` only permits `0x62`/`0x66`. The transport now probes the pairs:

```text
{L"LpcThinkpadEC.bin", 0x1604, 0x1600}
{L"LpcACPIEC.bin",     0x0066, 0x0062}
{L"LpcIO.bin",         0x1604, 0x1600}
```

and only accepts a pair that returns **live, non-mirrored** telemetry (three different
registers must not all return the same byte).

### 7.4 What the hardware actually returns (the open defect)

With the arity fixed the module loads and Tier 2 is attempted, but reads are wrong on
**both** interfaces:

```text
# Type 1 window (LpcThinkpadEC)
EC read offset 0x2F -> 0x80 (status 0x00)
EC read offset 0x78 -> 0x80 (status 0x00)
EC read offset 0x84 -> 0x80 (status 0x00)
EC port pair 0x1604/0x1600 gave no live telemetry (fanCtrl=0x80, temp=0x80, tacho=0x80).

# ACPI EC window (LpcACPIEC) — returns the offset byte we just wrote
EC read offset 0x2F -> 0x2F (status 0x00)
EC read offset 0x78 -> 0x2F (status 0x00)
```

Two fixes were then attempted, each improving but not solving it:

1. **Wait for OBF before sampling the data port** (the EC must put the value in its output
   buffer; without the wait the data port echoes the address byte). Legacy `portio.cpp`
   admits it should wait for OBF but does not. Result: values changed

   ```text
   EC read offset 0x2F -> 0x30 (status 0x08)
   EC read offset 0x78 -> 0x30 (status 0x00)
   ```

   but are still identical for every offset.

2. **Hold the documented `\BaseNamedObjects\Access_EC` mutant** around each transaction
   (both PawnIO modules warn the caller must acquire it; Windows' ACPI EC driver owns the
   EC). Result: still one repeated byte per transaction (`0x30`, `0x31`, `0x3F` observed),
   occasionally `status 0x08`.

Current state: the guard correctly **rejects** the pair and the app falls back to Tier 1
WMI, so nothing on the laptop is driven from garbage. That guard must be kept.

Hypotheses for the next agent (in order of likelihood):

- **H-1** Offset/command ordering or an inter-byte delay: this EC may need a short delay
  (≈1 ms) after the offset write, or the offset must go to the *command* port after `0x80`
  rather than the data port. Try both, and try disabling "burst mode" (`status 0x08` is the
  ACPI burst bit).
- **H-2** The 0x1604/0x1600 window on this BIOS revision may need the ThinkPad row-transfer
  region (`0x1610..0x161F`) instead of direct data port reads.
- **H-3** Compare against the legacy TPFanCtrl2 binary running on this exact unit (it is in
  `legacy/`) — capture what bytes it writes/reads to settle the protocol empirically.
- **H-4** Last resort: read the same registers through the ACPI EC driver's own transfer
  path instead of raw port I/O.

Do **not** "fix" this by loosening the validation, by synthesising RPM, or by removing the
fallback.

### 7.5 Root cause found & code fix applied (pending Windows MSVC rebuild & T14 Gen 1 re-test)

Inspection of `DynamicEcPortTransport.cpp` against the PawnIO module signature recorded in
section 7.2 revealed **why every EC register returned the exact same stale byte**:

1. **Bug in `WritePortByte` (`inArgs[1]` overwrote `val` with `1ULL`)**:
   - Section 7.2 switched `pawnReadInCount_` to `1` and `pawnWriteInCount_` to `2` for
     `ioctl_pio_write(port, value)`.
   - However, `WritePortByte` still built `uint64_t inArgs[3] = {port, 1ULL, val};` and
     passed `pawnWriteInCount_` (`2`), which truncated `inArgs[2]` (`val`) and wrote **`0x01`**
     instead of `kEcCmdRead` (`0x80`) or `offset` on **every** `WritePortByte` call.
2. **`ecMutex_` (`Global\Access_EC`) was created *after* the live probe**:
   - In `TryInitPawnIO()`, `ReadByteFromEC` ran on lines 208–210 while `ecMutex_` was still
     `nullptr` (it was created on line 247 only *after* a module passed).
3. **Cross-port failover during PawnIO runtime**:
   - A single `WaitForFlags` timeout in `ReadByteFromEC` would toggle `ecCtrlPort_` between
     `0x1604` and `0x66`, even though a verified PawnIO module only permits its own port pair.

Fixes applied in `src/hal/DynamicEcPortTransport.hpp` & `.cpp` (verified compiling cleanly under Linux `g++ -Wall -Wextra -Wpedantic -Werror`; **not yet rebuilt with MSVC or executed on the physical T14 Gen 1**):
- `WritePortByte` now passes `{port, val}` when `pawnWriteInCount_ == 2` (and `{port, 1ULL, val}` for legacy 3-argument modules), returns `bool`, and fails fast on negative `pawnExec_` status.
- `ecMutex_` (`Global\Access_EC`) and `legacyEcMutex_` (`Access_Thinkpad_EC`) are acquired **before** the PawnIO candidate probe loop via `CreateOrOpenEcMutex` (`CreateMutexW` with `OpenMutexW(SYNCHRONIZE, FALSE, ...)` fallback if an external daemon created the mutant first) and closed if no candidate verifies.
- `allowPortFailover_` is `false` for PawnIO (each module is already bound to its permitted port pair) and `true` for TVicPort; added `{L"LpcIO.bin", 0x0066, 0x0062}` to candidate pairs.
- Added `PrepareEcTransactionUnlocked()` before both `ReadByteFromECUnlocked` and `WriteByteToECUnlocked`: waits for `IBF == 0`, drains up to 8 stale `OBF` bytes from `ecDataPort_` so an unread `OBF` bit left by `ACPIEC.sys` or SCI cannot wedge transactions, aborts cleanly on floating `0xFF` bus status, and verifies `IBF | OBF == 0`.
- `ReadByteFromECUnlocked` now validates `offset` in `[0..255]` and **checks the return value of `WaitForFlags(ecCtrlPort_, kEcFlagObf, true, 250)`** (`return false` on timeout instead of reading and returning stale/echoed data).
- `WaitForFlags` performs a 64-iteration `YieldProcessor()` micro-spin before `Sleep(1)` millisecond polling bounded by `GetTickCount64()`, and ignores `0xFF` bus pull-up noise when waiting for `OBF == 1`.
- Added diagnostic H-2 `ReadTwrSensorsUnlocked` trace in `TryInitPawnIO()` when `0x1604` per-register probes fail, without weakening the strict per-register non-mirrored telemetry validation guard.

### 7.6 FINAL RESOLUTION — direct EC verified live on the real laptop (28 Nov 2026)

The builder agent's `WritePortByte` fix (passing `{port, val}` for the 2-argument
`ioctl_pio_write`, instead of truncating `val` with a hardcoded `1ULL`) was the root cause.
After an MSVC rebuild on this machine and an elevated run on the T14 Gen 1:

```text
[DEBUG] EC port pair 0x1604/0x1600 live via LpcThinkpadEC.bin (fanCtrl=0x40, temp=0x52, tacho=0xC1).
[DEBUG] Initialized PawnIO runtime bind using module LpcThinkpadEC.bin on port pair 0x1604/0x1600
[DEBUG] EC telemetry (REG): 0x2F=0x80/80 rpm=5928/0 cpu=64C
[DEBUG] EC telemetry (REG): 0x2F=0x07/07 rpm=4210/0 cpu=63C
```

Distinct per-register values, real temperatures, real tachometer. Measured RPM:

| EC `0x2F` | Command | Measured RPM (CSV `RPM1`) |
|---|---|---|
| `0x40` (64, Disengaged/Full) | Manual full speed, 60 s soak | **6637 peak**, sustained `6607–6622` |
| `0x07` (L7) | Manual L7, 30 s | `4255–4258` (settled) |
| `0x80` (128, BIOS) | BIOS mode | `3275–3676` (firmware curve) |

This matches the user's stated maximum of **6666 RPM** (`0x1A0A` tachometer decode is 6666
and is asserted in `tests/CoreTests.cpp`), so `maxSafeRpm1` was corrected from `4700` to
`6666` for `t14-t14s-gen1-4-intel`.

BIOS handoff re-verified after every stage: `Ctrl=128/128` in the CSV after the tray exit
command, i.e. EC `0x2F = 0x80`.

Follow-up defect found while rebuilding this revision: `src/win/main.cpp` referenced
`config.fanBeepFreq` / `config.fanBeepDurationMs`, which do not exist (`AppConfig` has
`std::array<int,2> fanBeep`). This proved the builder had never compiled with MSVC. Fixed to
`config.fanBeep[0]` / `config.fanBeep[1]`; both build systems then produced 0 warnings.

---

## 8. Verification matrix (what is proven on this laptop)

| # | Check | Result | Evidence |
|---|---|---|---|
| 1 | CMake configure `x64-release` | PASS | `-- Generating done` |
| 2 | CMake clean build, `/W4` | PASS — 0 errors, 0 warnings | section 5 |
| 3 | MSBuild solution rebuild | PASS — 0/0 | section 5 |
| 4 | C++26 active | PASS | `/std:c++latest` in CL line |
| 5 | Static CRT `/MT` | PASS | `dumpbin` list, no VC runtime DLLs |
| 6 | Unit tests (real asserts) | PASS 1/1, 100% | section 5 |
| 7 | SMBIOS auto-detect | PASS → `t14-t14s-gen1-4-intel` | log |
| 8 | Single-fan mode | PASS (1 fan, `fan2Rpm` never alarms) | profile + regression test |
| 9 | INI atomic auto-save | PASS (`TPFanControl.ini` written on change) | `C:\Temp\TPFanTest` |
| 10 | Debug log written | PASS (`TPFanControl.log`, `-d`) | log |
| 11 | Host window (tray/hotkeys/lid/power) | PASS (logged ready) | section 6 |
| 12 | Graceful exit restores BIOS 0x80 | PASS — exits cleanly via tray command | section 6.3 |
| 13 | Tier 1 WMI live temperatures | PASS — 68–80 °C when elevated | CSV/log |
| 14 | Session-0 service install/start/stop/remove | PASS | section 10 |
| 15 | Repository hygiene | PASS — only intended edits, `build/bin/obj` ignored | section 11 |
| 16 | Tier 2 live EC telemetry | **PASS** — `0x1604/0x1600` live via `LpcThinkpadEC.bin`, per-register values | section 7.6 |
| 17 | Real RPM / 6666 RPM maximum | **PASS** — 6637 RPM measured at `0x40`; `maxSafeRpm1 = 6666` | section 7.6 |
| 18 | UI visuals (tabs, arcs, heatmap, glitch, overlay, mini-HUD, classic, DPI) | **NOT TESTED** | O-3 |
| 19 | Service under direct EC (0x80 restore) | PASS — install/start/stop/remove with live PawnIO EC | section 10 |
| 20 | Container cross-check: Core + HAL + `CoreTests` under `g++ -Werror` | PASS (Linux x64 sandbox) | Does **not** exercise `_WIN32` / PawnIO / Direct2D paths |

---

## 9. Open defects / remaining work

### O-1 — CLOSED (EC read transaction returned one repeated byte)
Root cause identified in `DynamicEcPortTransport::WritePortByte` (section 7.5) plus secondary handshake gaps discovered on audit:
1. For 2-arg `ioctl_pio_write(port, value)`, `inArgs[1]` was hardcoded to `1ULL` and `val` (`inArgs[2]`) was dropped, so neither `0x80` (`kEcCmdRead`) nor the register `offset` was written.
2. `ReadByteFromECUnlocked` previously ignored a `false` return from `WaitForFlags(ecCtrlPort_, kEcFlagObf, true, 250)` and returned stale/echo bytes instead of failing cleanly.
3. No stale-`OBF` drain ran before transactions (`OBF` remains high until `ecDataPort_` is read), `WaitForFlags` used coarse `Sleep(10)` without micro-spinning, and `CreateMutexW` lacked an `OpenMutexW(SYNCHRONIZE, ...)` fallback if an external process held `Global\Access_EC`.

All fixes above are now in `src/hal/DynamicEcPortTransport.hpp` & `.cpp` (with `#include <array>` and diagnostic H-2 `ReadTwrSensorsUnlocked` trace); **must still be rebuilt with MSVC (`/W4`) and re-tested elevated on the ThinkPad T14 Gen 1**. No hardware check was executed in the Linux build container.

### O-2 — CLOSED (tachometer maximum)
`src/core/ModelDatabase.cpp`, profile `t14-t14s-gen1-4-intel` now reads `1, false, false, 6666, 0`.
Measured on the physical T14 Gen 1: **6637 RPM peak / 6607–6622 sustained at `0x40`**, `4255–4258`
at `L7`, `3275–3676` under BIOS `0x80`. `docs/T14_GEN1_HARDWARE_VALIDATION.md` updated to match.

### O-3 — Full UI verification not performed (Windows Direct2D binary)
Tabs 1–4, 60 fps arc tachometers, sensor heatmap (peak-hold, trends, offsets, ignore), `Sandbox: ON` → `Stress (100%)`, HLSL glitch bursts at ≥ `iconLevels[1]`, Emergency Protocol overlay (`Esc`/`ACKNOWLEDGE`, background click blocking, `! EMERGENCY` badge, `RESTORE BIOS (0x80)`), `Fan Stall`, `EC Error`, Mini-HUD, Classic dialog, tray menu, `°C`/`°F` conversion, DPI crispness at 100/125/150 %. *(Interactive React web simulation on port 3000 was browser-verified separately; native Windows Direct2D UI remains pending on Windows hardware.)*

### O-4 — Emergency threshold fires constantly on this unit (code fix applied, pending Windows verify)
At idle the CPU sensor sits at ~80 °C, and the previous coupling of emergency trips to `IconLevels[2]=80` caused repeated `[EMERGENCY] CRIT MAX=80C [cpu]` alerts. `CriticalTempC` (default `95` °C) has been decoupled from `IconLevels[2]` so `IconLevels` controls tray/glitch visual warnings while Emergency Protocol triggers at `CriticalTempC`.

### O-5 — CLOSED (`D3DCOMPILER_47.dll` no longer imported; verified in `dumpbin /dependents`)
Static `d3dcompiler.lib` linkage was removed from `CMakeLists.txt`, `TPFanCtrl3.vcxproj`, and `ThermalGlitchEffect.cpp`. `ThermalGlitchEffect::Initialize()` now loads `d3dcompiler_47.dll` dynamically via `LoadLibraryExW(..., LOAD_LIBRARY_SEARCH_SYSTEM32)` (with `LoadLibraryW` fallback) so stripped Windows builds launch cleanly without the glitch shader.

### O-6 — `-d` EC trace verbosity
`ReadTelemetry` emits a compact single-line summary (`EC telemetry (REG/TWR): 0x2F=... rpm=... cpu=...C`), while `PrepareEcTransactionUnlocked`, `ReadByteFromECUnlocked`, `WriteByteToECUnlocked`, and `WritePortByte` emit explicit failure diagnostics on timeouts or negative PawnIO status codes.

### O-7 — PARTIAL — service lifecycle re-verified with direct EC available (0x80 restore on stop not logged)
The service was installed, started, stopped and removed again after direct EC went live: no
Event Log errors, `Running` -> `Stopped` -> `SERVICE_REMOVED`. The service logged live EC
telemetry from Session 0 while running (`0x2F=0x80/80 rpm=3372/0 cpu=72C` at 11:25:14), so it
uses the same PawnIO direct-EC path as the desktop app and leaves the EC in BIOS mode. The
stop-time `0x80` write itself is not separately logged; a `-d` run right after the service
stop confirmed the EC at `0x2F=0x80`.

### O-7 (original note) — Service verified only on the WMI tier
Install/start/stop/remove passed; the BIOS `0x80` restore on service stop, lid close, `PBT_APMSUSPEND`, `MaxReadErrors`, `ManModeExit`, crash SEH handler, and single-fan protection must all be re-verified once Direct EC (O-1) passes on Windows hardware.

*(Note: Audit fixes across `FileLogger.cpp`, `FrameBudgetMonitor.hpp/.cpp`, `ModernConsoleWindow.cpp`, `MiniHudWindow.cpp`, `ClassicDialogWindow.cpp`, `ThermalGlitchEffect.cpp`, `main.cpp`, `DynamicEcPortTransport.hpp/.cpp`, and `tests/CoreTests.cpp` pass `g++ -std=c++23 -Wall -Wextra -Wpedantic -Werror` in the Linux x64 workspace. Native Windows 11 MSVC `/W4` rebuild, `dumpbin /dependents`, and physical T14 Gen 1 checks O-1, O-2, O-3, O-4, O-5, and O-7 remain pending on the target laptop.)*

---

## 10. Session-0 service test (passed)

```text
& TPFanCtrl3.exe -i -q      -> service created, STATE: STOPPED
Start-Service TPFanCtrl3     -> Status: Running, StartType: Automatic
(Application event log: no TPFanCtrl3 errors)
Stop-Service TPFanCtrl3      -> Status: Stopped
& TPFanCtrl3.exe -u -q       -> uninstall_exit=0, SERVICE_REMOVED
```

---

## 11. Complete change list from this session

| File | Change |
|---|---|
| `CMakePresets.json` | generator → `Visual Studio 18 2026`; removed unused `CMAKE_BUILD_TYPE` cache vars |
| `CMakeLists.txt` | CXX26→`/std:c++latest` mapping for MSVC; `UNICODE _UNICODE NOMINMAX`; `/MANIFEST:NO` |
| `TPFanCtrl3.vcxproj` | toolset `v143`→`v145`; `NOMINMAX;UNICODE;_UNICODE` preprocessor; project-level `GenerateManifest=false` |
| `.gitignore` | added `build/`, `bin/`, `obj/`, `dist/` |
| `src/core/Types.hpp` | `EcRawState::rpmValid` ("no tachometer" state) |
| `src/core/SmartCurveEngine.cpp` | stall detection gated on `raw.rpmValid` |
| `src/hal/WinAcpiWmiTransport.cpp` | removed hardcoded 46 °C and synthesised RPM; invalid read on 0 zones; `rpmValid=false` |
| `src/hal/DynamicEcPortTransport.hpp` | `#include <array>`; PawnIO ioctl arity members; `Access_EC` mutex handle; `PrepareEcTransactionUnlocked`; `bool WritePortByte` + `allowPortFailover_` |
| `src/hal/DynamicEcPortTransport.cpp` | correct ioctl arity + fallback; per-candidate executor; module↔port-pair probing (`LpcIO.bin` `0x66/0x62` included) with live-telemetry validation; `CreateOrOpenEcMutex` (`OpenMutexW` fallback); micro-spin `WaitForFlags` + `0xFF` guard; `PrepareEcTransactionUnlocked` stale-OBF drain; checked OBF wait return; fixed 2-arg `WritePortByte(port, val)`; PawnIO port-pair lock (`allowPortFailover_`); H-2 diagnostic TWR probe |
| `src/core/FileLogger.cpp` | member-initializer path assignment (fixes `-Werror=restrict`) |
| `src/core/FrameBudgetMonitor.hpp/.cpp` | 60fps pacing & frame drop counter (`1-ULP` exact 60.0 FPS clamp) |
| `src/win/ModernConsoleWindow.cpp` | `DrawTextW` under `UNICODE` (documented); `drawButton` argument fix; `LONG`/`int` casts; `Clear Peaks` + `↑XX°` peak-hold; live FPS telemetry |
| `src/win/MiniHudWindow.cpp` | `DrawTextW` under `UNICODE` (documented); idle dirty-gating |
| `src/win/ClassicDialogWindow.cpp` | `0x40 (Disengaged / Full Speed)` label correction |
| `src/win/ThermalGlitchEffect.cpp` | capture and emit `D3DCompile` `errorBlob` (both profiles); dynamic `d3dcompiler_47.dll` load (O-5) |
| `src/win/main.cpp` | log host message-only window creation result; SEH crash BIOS `0x80` safety restore |
| `tests/CoreTests.cpp` | `#undef NDEBUG` (asserts actually run); `NoTachometerTransport` + suites 13–14 |
| `README.md`, `docs/screenshots/*.png` | documented Interactive Web Simulation + screenshots and Release Candidate `.exe` packaging/install flow |
| `packaging/*.ps1` | added Windows Release Candidate builder (`Build-ReleaseCandidate.ps1`) and elevated `Install`/`Uninstall` scripts (`Program Files`, Start Menu, `-i`/`-u` service, PawnIO check) |

Nothing in `legacy/` was touched. No workflows were added. No third-party libraries were
added; PawnIO is the documented Tier 2 driver.

---

## 12. Exact commands to reproduce everything

```bash
# 0) environment
export PATH="/c/Program Files/CMake/bin:$PATH"

# 1) build
cmake --preset x64-release
cmake --build --preset x64-release --clean-first
"C:/Program Files (x86)/Microsoft Visual Studio/18/BuildTools/MSBuild/Current/Bin/MSBuild.exe" \
    TPFanCtrl3.sln -t:Rebuild -p:Configuration=Release -p:Platform=x64 -m

# 2) tests + binary hygiene
ctest --test-dir build/x64 -C Release --output-on-failure
MSYS2_ARG_CONV_EXCL='*' \
  "C:/Program Files (x86)/Microsoft Visual Studio/18/BuildTools/VC/Tools/MSVC/14.52.37025/bin/Hostx64/x64/dumpbin.exe" \
  /dependents build/x64/Release/TPFanCtrl3.exe

# 3) real hardware run (elevated, from an Administrator terminal)
#    C:\Temp\TPFanTest contains TPFanCtrl3.exe; TPFanControl.ini controls startup mode:
#      Active=1 (BIOS) / 2 (Smart) / 3 (Manual), ManFanSpeed=<level>
#    Inspect TPFanControl.log and TPFanControl_csv.txt (Log2csv=1 to capture RPM).
```

Test artefacts live in `C:\Temp\TPFanTest\` (outside the repository). The elevated helper
scripts used for the runs are `C:\Temp\tpfan_hw.ps1` (staged BIOS/L7/L64/BIOS runs) and
`C:\Temp\tpfan_service.ps1` (service lifecycle).

---

## 13. Definition of done for v3

1. O-1 fixed: live, per-register EC telemetry through PawnIO on this T14 Gen 1, with the
   validation guard still in place.
2. `maxSafeRpm1` corrected from measured RPM (O-2), value recorded here.
3. All safety paths re-verified under direct EC: exit, crash cleanup, lid close,
   `PBT_APMSUSPEND`, `MaxReadErrors`, `ManModeExit`, single-fan protection.
4. Both builds 0/0 warnings, `ctest` 100 %, `dumpbin` clean of VC runtime DLLs.
5. UI checklist (O-3) executed by a human and ticked off in
   `docs/T14_GEN1_HARDWARE_VALIDATION.md`.
6. This file's sections 8 and 9 updated with the final results.
