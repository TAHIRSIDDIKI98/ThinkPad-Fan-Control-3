# TPFanCtrl3 v3.1 "Verified" — Implementation Specification

Status: **approved W0–W11 Mega-Release plan**
Baseline: v3.0.0-rc1 (tag `3.0.0-rc1`, commit `fa40c48` + docs commit `a6e0cf2`)
Author of this spec: testing agent; upgraded & implemented with W7–W11 mega-release scope.

This document is the contract. If an instruction here conflicts with the code, the code is
the current state and this document is the target state — report the conflict instead of
silently choosing.

---

## 0. Copy-paste prompt for the builder agent

See `docs/BUILDER_PROMPT_V31.md`. Do not start work without reading it; it contains the
never-regress invariants and the required handback format.

---

## 1. Why this release exists

v3.0.0-rc1 is a working, hardware-validated fan controller, but it is distributed badly and
it **over-promises hardware support**. Both facts were established empirically, not assumed.

### 1.1 Evidence

| Finding | Source |
|---|---|
| ThinkPad X9-14 Gen 1 (Core Ultra 268V) does **not** expose thermal registers at `0x78–0x7F` or fan registers at `0x2F/0x84`; `thinkpad_acpi` disables EC access on it | kernel bugzilla 221228 |
| ThinkPad E14 Gen 7 (Intel **and** AMD) reports "EC access misbehaving" — non-standard EC firmware | kernel bugzilla 220796 |
| The `TPACPI_FAN_NS` family (L13 Gen 2 / L13 Yoga Gen 2, L440/L540, L13 Gen 1) places fan status/control at `0x93` and speed at `0x95`, not `0x2F` | kernel patch "Fix fan speed reporting on ThinkPad L440", `tpnsfand` compatibility table |
| WinRing0 is flagged by Defender (CVE-2020-14979); FanControl V238+ and LibreHardwareMonitor migrated to PawnIO | The Verge 2025-03, FanControl releases |
| PawnIO is not on Microsoft's vulnerable-driver blocklist; some anti-cheat (FACEIT) blocked `PawnIO.sys` by certificate | Microsoft Learn blocklist docs; FanControl issue 4114 |
| `windows-latest` = Windows Server 2025 + VS 2026 (MSVC 14.52, toolset **v145**, CMake 4.3.2); `windows-11-arm` is a native ARM64 runner | actions/runner-images |
| winget accepts MSI/`exe` installers and zip+portable; **script installers are banned**; silent install required; SHA-256 required | microsoft/winget-pkgs policies |
| SmartScreen warns for any non-Store app without accrued reputation; **EV certificates no longer bypass it** | Microsoft Learn code-signing options, SmartScreen reputation |
| SignPath Foundation is free for OSS but requires CI-built, verifiable binaries + published signing policy | signpath.org/terms |
| Certum Open Source certificate from €49/yr, cloud signing, individuals with a public project | Certum resellers, Nov 2026 |
| Azure Artifact Signing ($9.99/mo) is limited to individuals in **USA/Canada** — not available here | Microsoft/Azure docs |

### 1.2 Current-state corrections (important — do not "fix" these)

While writing this spec the following were checked in the source. They differ from the
approved plan text, which was written from an earlier snapshot:

- `DynamicEcPortTransport::WriteFanLevel` **already reads back** on both the dual-fan branch
  and the single-fan branch (`src/hal/DynamicEcPortTransport.cpp:826`). The real gaps are:
  no value allowlist, no readback in `ToggleBluetooth`, no escalation when verification
  fails five times, and restore-to-`0x80` calls scattered across `main.cpp` with no shared
  helper.
- There is genuinely **no watchdog and no heartbeat anywhere** in `src/` (confirmed).
- `SmartCurveEngine::StepCycle` (`src/core/SmartCurveEngine.cpp:470`) already zeroes
  `readErrorCount` on success and forces `0x80` at `MaxReadErrors`; it does **not** check
  whether the CPU sensor reading is valid before driving fans. That is the gap.
- `ThinkPadModelProfile` is aggregate-initialised at 17 call sites in
  `src/core/ModelDatabase.cpp`; **new fields must be appended at the end of the struct**
  (after `notes`) or all 17 initialisers break.

---

## 2. Scope

### In scope

W0 safety core · W1 verified/unverified model gating · W2 EC probe + report + layout
detection · W3 non-standard layout plumbing (read-only, evidence-gated) · W4 CI, Inno
installer, signing pipeline, winget manifests, self-contained `.exe` release assets ·
W5 first-run wizard, built-in UAC-free Task Scheduler auto-start, EC ownership mutex,
update check · W6 status strip · README truth matrix & SEO overhaul ·
W7 Modern Standby (`S0ix`) dual-signal suspend guard + `LITSSVC`/Vantage conflict scanner ·
W8 anti-yoyo temperature smoothing DSP (raw-temp critical bypass) + live per-level RPM
auto-calibration + fan drift alerts · W9 per-app auto profile rules + ACL-restricted Named-Pipe
CLI IPC (`\\.\pipe\TPFanCtrl3Control`) + Quiet Timer · W10 native Direct2D Interactive Curve
& Calibration Studio + zoomable `5M`/`30M` history graphs · W11 customizable hotkeys +
3-mode dynamic tray icons (Numeric Temp / RPM Gauge / Dual Temp+Level).

### Out of scope (v3.2+)

i18n localization packs, MSIX/Microsoft Store packaging, ARM64 physical hardware validation.

### Non-negotiable constraints

1. C++26 (`CMAKE_CXX_STANDARD 26`, `/std:c++latest`, `/Zc:__cplusplus`), static CRT `/MT`.
2. **Zero third-party runtime libraries.** Build-time tools (CMake, Inno Setup, WiX) are
   fine; anything linked into the exe is not.
3. `CMakeLists.txt` and `TPFanCtrl3.vcxproj` must stay in sync for every source file added.
4. Never modify `legacy/`.
5. No new warning suppressions; `/W4` clean.
6. No fabricated sensor values anywhere.
7. BIOS `0x80` restore must survive every exit path, including crash.
8. Do not commit, tag, push, or open PRs. Leave the tree dirty for the tester.

---

## 3. Safety invariants (hard rules, each must have a test)

| # | Invariant | Enforcement |
|---|---|---|
| S1 | Only `{0,1,2,3,4,5,6,7,64,128}` may ever be written to the fan control register | allowlist in `EcMemoryMap.hpp` + check in `WriteFanLevel` |
| S2 | Every write is read back and compared | existing verify + new shared helper |
| S3 | No fan command is issued unless a valid CPU temperature exists this cycle | `SmartCurveEngine::StepCycle` gate |
| S4 | Every exit path restores `0x80` | one `RestoreBiosControl()` helper used everywhere |
| S5 | A hung process must not leave a pinned fan | watchdog process, 5 s timeout |
| S6 | Single-fan models never touch the fan-2 selector | existing `fanCount` guards preserved |
| S7 | Unverified models never write without explicit user consent | `allowUnverifiedWrites` gate |
| S8 | No EC writes when the watchdog is not running (Direct EC tier only) | owner/heartbeat handshake |

---

## 4. Architecture delta

```text
src/core/
  Types.hpp                 (+ profile.verified/evidence, snapshot status fields,
                             AppConfig::allowUnverifiedWrites / startWithWindows /
                             checkForUpdates)
  EcMemoryMap.hpp/.cpp      (+ EcLayout enum, allowlist predicate, layout-aware map)
  EcDiagnostics.hpp/.cpp    (NEW: layout detection, report builder, issue URL builder)
  WatchdogPolicy.hpp        (NEW: pure decision logic, unit-testable)
  UpdateCheck.hpp/.cpp      (NEW: semver compare, GitHub release JSON parse, checksum parse)
  HttpClient.hpp/.cpp       (NEW: WinHTTP GET wrapper, no third-party code)
  ModelDatabase.cpp         (17 profiles: verified/evidence, + ecLayout)
  SmartCurveEngine.*        (+ CPU-valid gate, write-permission gate, model status)
  IniConfig.*               (+ 3 new keys)
src/hal/
  DynamicEcPortTransport.*  (allowlist, RestoreBiosControl, raw dump API,
                             readback escalation, ecLayout plumbing)
src/win/
  WatchdogProcess.hpp/.cpp  (NEW: -w mode, heartbeat wait, restore, exit)
  AutoStart.hpp/.cpp        (NEW: schtasks-based task create/delete/query)
  EcOwnership.hpp/.cpp      (NEW: Global\TPFanControlEcOwner arbitration)
  SetupWizard.hpp/.cpp      (NEW: first-run flow)
  main.cpp                  (wire watchdog, ownership, wizard, autostart, report action)
  ModernConsoleWindow.cpp   (status strip row + report button)
tests/CoreTests.cpp         (+ ~6 new suites)
.github/workflows/build.yml (NEW)
packaging/TPFanCtrl3.iss    (NEW)
packaging/Build-ReleaseCandidate.ps1 (install package + installer + checksums)
docs/CODE_SIGNING_POLICY.md, docs/PRIVACY.md, docs/WINGET_SUBMISSION.md (provided)
```

---

## 5. W0 — Safety core

### 5.1 Value allowlist (W0.1)

`src/core/EcMemoryMap.hpp`:

```cpp
[[nodiscard]] constexpr bool IsWritableFanLevel(int level) noexcept {
    return (level >= 0 && level <= 7) || level == 64 || level == 128;
}
```

In `DynamicEcPortTransport::WriteFanLevel`, replace
`const uint8_t target = static_cast<uint8_t>(std::clamp(level, 0, 255));` with:

```cpp
if (!IsWritableFanLevel(level)) {
    lastError_ = "Rejected fan level outside allowlist: " + std::to_string(level);
    return false;
}
const uint8_t target = static_cast<uint8_t>(level);
```

Acceptance: unit test asserts `IsWritableFanLevel` true for the 10 values and false for
`-1, 8, 63, 65, 127, 129, 255`, and that a `VirtualEcTransport`-style fake records zero
writes for rejected values.

### 5.2 Shared restore helper (W0.2)

Add to `IEcTransport`? No — keep the interface stable. Add to
`DynamicEcPortTransport` (and a mirror on the fake transports used in tests):

```cpp
bool RestoreBiosControl(int fanCount);   // writes 0x80 to fan 0 and, if fanCount>=2, fan 1
```

Rules:
- writes `0x80`, verifies by readback, retries 3× with 150 ms spacing;
- logs `"RestoreBiosControl: fan N -> 0x80 OK/FAILED"` through the debug sink;
- returns `true` only if all fans verified `0x80`.

Replace every ad-hoc restore in `src/win/main.cpp` (`SafeShutdown`, `RestartElevated`,
`ReprobeTransports`, `PBT_APMSUSPEND`, service stop) and in
`DynamicEcPortTransport::Shutdown` with this helper. The SEH crash handler
(`EmergencyCrashRestoreBiosHandler`) keeps using raw writes because it cannot allocate,
but must call the same two `WriteFanLevel(fan, 0x80)` calls it already does.

Acceptance: grep shows no remaining bare `WriteFanLevel(…, 0x80)` outside
`RestoreBiosControl`, the SEH handler and the engine's BIOS-mode command.

### 5.3 CPU validity gate (W0.3)

In `SmartCurveEngine::StepCycle`, after the sensor loop computes `snapshot_.sensors`, add:

```cpp
const bool cpuValid = snapshot_.sensors[0].active;   // index 0 == "cpu"
snapshot_.cpuTempValid = cpuValid;
if (!cpuValid) {
    if (!cpuHoldArmed_) {
        cpuHoldArmed_ = true;
        snapshot_.statusLine = "CPU temperature unavailable — holding BIOS control";
        AppendLog(timestampStr, "No valid CPU temperature; forcing BIOS 0x80 and holding.");
        WriteFanCommand("NoCpuTemp", 0, 0x80, timestampStr);
        if (fanCount_ >= 2) WriteFanCommand("NoCpuTemp", 1, 0x80, timestampStr);
    }
    return false;   // never drive fans on unknown temperatures
}
cpuHoldArmed_ = false;
```

Add `bool cpuHoldArmed_ = false;` and `bool cpuTempValid = true;` (snapshot) fields.
`WriteFanCommand` must also refuse writes when `snapshot_.activeTransport` is a real tier and
`cpuTempValid` is false, so a future caller cannot bypass the gate.

Acceptance: fake transport that returns `rawSensors[0] = 0` for 3 cycles asserts exactly one
`0x80` write per fan and no other value.

### 5.4 Watchdog (W0.4)

**Process model** (approved default: separate process, because a thread cannot rescue a hung
process):

- Parent (GUI or service) creates two named objects before initialising the transport:
  - `Global\TPFanCtrl3Heartbeat_<pid>` — auto-reset event, set once per successful cycle.
  - `Global\TPFanCtrl3Stop_<pid>` — manual-reset event, set on clean shutdown after
    `RestoreBiosControl`.
- Parent spawns `TPFanCtrl3.exe --watchdog --pid <pid> --fan-count <n> --profile <modelId>`
  with `CREATE_NO_WINDOW`.
- Watchdog loop: wait 5 000 ms on heartbeat; if signalled, continue; if `Stop` signalled,
  exit 0 without writing; on timeout or parent-process exit (`OpenProcess` +
  `WaitForSingleObject(handle, 0)`), restore `0x80` for `fanCount` fans using its own
  `DynamicEcPortTransport`, append a line to `TPFanControl.log`
  (`watchdog: heartbeat lost after 5000 ms — restored BIOS control`), exit 0.
- Watchdog must not start if the transport tier is not `DirectEc`/`PawnIO` (nothing to
  rescue).
- Watchdog must not write if it cannot acquire `Global\Access_EC` within 2 s; log and exit 1.
- Parent kills the watchdog on clean shutdown (set `Stop`, wait 2 s, `TerminateProcess`).

**Testable core**: `src/core/WatchdogPolicy.hpp`

```cpp
struct WatchdogDecisionInput {
    long long nowMs = 0;
    long long lastHeartbeatMs = 0;
    bool cleanExit = false;
    bool parentAlive = true;
    int timeoutMs = 5000;
};
enum class WatchdogAction { KeepWaiting, RestoreAndExit, ExitCleanly };
[[nodiscard]] constexpr WatchdogAction DecideWatchdogAction(const WatchdogDecisionInput&);
```

Unit tests: waiting at 4 999 ms, restore at 5 000 ms, clean exit wins over timeout, dead
parent restores immediately.

**Manual hardware gate** (tester): start app, switch to Manual level 7, freeze the process
with `pssuspend` or a debugger, confirm within ~6 s the fan returns to BIOS behaviour and the
log shows the watchdog line, then `Ctrl+C`/kill.

### 5.5 Fault-injection tests (W0.5)

New suites in `tests/CoreTests.cpp`, using a `FaultyTransport` fake with modes:
`Timeout`, `AllOnes` (`0xFF` everywhere), `Stall` (valid temps, RPM 0), `NoCpu` (rawSensors[0]=0),
`Deny` (every write fails).

Assertions:
1. `Timeout` → after `maxReadErrors` cycles exactly one `0x80` per fan, never another byte.
2. `AllOnes` → `rpmValid` handling and `DecodeTachometerRpm` glitch rejection; no crash.
3. `Stall` → `fanHardwareFailure` true; no writes beyond allowlist.
4. `NoCpu` → single `0x80` per fan, then hold.
5. `Deny` → `WriteFanCommand` returns false, snapshot records the failure, retries bounded.

---

## 6. W1 — Honest model database

### 6.1 Schema (W1.1)

Append to `ThinkPadModelProfile` in `src/core/Types.hpp` **after `notes`**:

```cpp
bool verified = false;          // true only with hardware evidence
std::string evidence;           // path/section or report URL, empty when unverified
EcLayout ecLayout = EcLayout::Classic;   // W3; declared in EcMemoryMap.hpp → see note
```

Because `EcLayout` is declared in `EcMemoryMap.hpp` which includes `Types.hpp`, declare
`EcLayout` **in `Types.hpp`** (next to `EcPortType`) instead, and have `EcMemoryMap.hpp` use
it. Keep `Types.hpp` dependency-free otherwise.

Add to `TelemetrySnapshot`:

```cpp
bool modelVerified = false;
std::string modelEvidence;
std::string ecLayoutLabel = "Classic (0x2F/0x84)";
bool cpuTempValid = true;
bool watchdogAlive = false;
std::string controlOwner = "GUI";      // "GUI" | "SERVICE" | "READ-ONLY"
std::string pawnioVersion;             // from PawnIOLib if available, else "not installed"
```

Add to `AppConfig`:

```cpp
bool allowUnverifiedWrites = false;   // INI: AllowUnverifiedWrites
bool startWithWindows = false;        // INI: StartWithWindows
bool checkForUpdates = true;          // INI: CheckForUpdates
```

### 6.2 Data (W1.2)

Only this profile gets `verified = true`:

```cpp
"t14-t14s-gen1-4-intel", …, "Mainstream enterprise 14-inch Intel chassis; single high-CFM blower fan.",
true,
"docs/T14_GEN1_HARDWARE_VALIDATION.md — 20S0S1MC00: 6637 rpm at 0x2F=0x40, L7 ~4257 rpm, BIOS 0x80 restore verified"
```

All other 16 profiles: `verified = false`, `evidence = ""`, and their `notes` must gain a
short hint where the evidence contradicts the classic map:

- `x1c-gen12-14-ultra`, `t14-t14s-gen5-7-ultra`, `p14s-p16s-gen1-6`, `p16-gen1-3-workstation`,
  `p1-gen7-9-ultra`: `"Unverified: 2024+ EC layouts vary; see kernel bug 221228. Read-only until a report proves the map."`
- `e14-e15-e16-gen1-8`: `"Unverified: E14 Gen 7 reports non-standard EC firmware (kernel bug 220796)."`
- `l13-l14-l15-l16-gen1-7`: `"Unverified: TPACPI_FAN_NS models use 0x93/0x95, not 0x2F/0x84."`
- `t14s-gen6-snapdragon`: `"Unverified: ARM64 uses WMI/ACPI only; no direct EC path validated."`

Do not delete or merge profiles. Do not change curves or RPM ceilings.

### 6.3 Gating (W1.3)

- `SmartCurveEngine` gains `void SetModelVerification(bool verified, const std::string& evidence);`
  and stores both into the snapshot.
- `WriteFanCommand` refuses (returns false, logs once per state change) when
  `!modelVerified_ && !config_.allowUnverifiedWrites`, message:
  `"READ-ONLY: model '…' is unverified. Enable AllowUnverifiedWrites to take control."`
- BIOS `0x80` restores are **always** allowed, even read-only — restoring factory control is
  never harmful; only non-`0x80` writes are gated.
- First run on an unverified model (no ini present, or `AllowUnverifiedWrites` absent) shows a
  blocking confirmation naming the risk, with "Keep read-only" as the default button.
- The wizard (W5) repeats this consent with the probe result in front of the user.

### 6.4 README matrix (W1.4)

Replace the "Supported 2020–2026 ThinkPad Matrix" table with columns:
`Series | Models | Silicon | EC layout | Verified? | Evidence`.
Rows: 17, exactly matching `ModelDatabase::AllModels()`. Only the T14 row may say
**Verified** and link `docs/T14_GEN1_HARDWARE_VALIDATION.md`. Every other row says
**Expected — read-only until reported** or **Unknown**, per §6.2. Add one sentence above the
table: *"We only claim what we have measured. Unverified models run read-only."*

---

## 7. W2 — EC probe, report, layout detection

### 7.1 Core module (W2.1)

`src/core/EcDiagnostics.hpp`:

```cpp
enum class EcLayout { Classic, NonStandard, Unknown };   // declared in Types.hpp

struct EcProbeSample {
    uint8_t fanCtrlReg = 0;      // classic 0x2F
    uint8_t fanSwitchReg = 0;    // classic 0x31
    uint8_t tachLo = 0, tachHi = 0;   // classic 0x84/0x85
    uint8_t reg93 = 0, reg95 = 0;     // NS candidates
    std::array<int, 12> temps{};
    uint16_t ctrlPort = 0, dataPort = 0;
    bool readable = false;
};

struct EcReportInput {
    std::string appVersion, modelId, modelName, smbios, sku, cpu, biosVersion, ecVersion;
    std::string windowsBuild, pawnioVersion, transportLabel;
    EcProbeSample sample;
    bool includeFullScan = false;
    std::array<uint8_t, 256> fullScan{};
};

[[nodiscard]] EcLayout DetectLayout(const EcProbeSample& s);
[[nodiscard]] std::string LayoutLabel(EcLayout l);
[[nodiscard]] std::string BuildReportText(const EcReportInput& in);
[[nodiscard]] std::string BuildIssueUrl(const std::string& reportText);
[[nodiscard]] std::string RedactSerial(const std::string& serial);
```

Detection rules (document them in the header):
- **Classic**: `fanCtrlReg` ∈ allowlist **and** `0x84/0x85` decode to `0 < rpm < 0x3FFF`
  **and** CPU temp in `[15,110]`.
- **NonStandard**: `reg93 == 0x04` **or** `reg95` in `[40,255]` while classic checks fail.
- **Unknown**: everything readable but neither rule matches, or `readable == false`.

`BuildReportText` format (plain text, UTF-8, CRLF):

```
TPFanCtrl3 EC report — <appVersion>
Generated: <UTC ISO-8601>
Model: <modelName> [<modelId>]
SMBIOS: <smbios>
SKU: <redacted>
CPU: <cpu>
BIOS: <biosVersion>   EC: <ecVersion>
Windows: <build>   PawnIO: <version or "not installed">
Transport: <label>   Ports: ctrl=0x.... data=0x....

Layout verdict: <Classic|NonStandard|Unknown> — <one-line reason>
Fan control reg: 0x.. (0x2F classic)
Fan switch reg:  0x..
Tachometer:      0x.. / 0x.. -> <rpm> rpm
NS candidates:   0x93=0x.. 0x95=0x..
Temps 0x78-0x7F: 55 49 0 0 0 0 51 0
Temps 0xC0-0xC3: 0 0 0 0
[S1..S12 named values]
Full 0x00-0xFF scan: <included|omitted>
```

Redaction: keep the first 4 characters of SKU/serial, replace the rest with `*`; never emit
user name, machine name, or file paths.

`BuildIssueUrl`: percent-encode everything except `A–Z a–z 0–9 - _ . ~`; target
`https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/issues/new?title=…&body=…`; title
`EC report: <modelName> (<layout>)`. Keep the body under 6 000 characters — if longer, attach
the file instead and put "report attached" in the body.

### 7.2 Transport support (W2.2)

Add to `DynamicEcPortTransport` (public, documented as read-only diagnostics):

```cpp
bool DumpEcRange(uint8_t start, uint8_t count, std::array<uint8_t,256>& out, bool& allZero);
```

- Takes the EC mutex once per read via `PrepareEcTransactionUnlocked` + `ReadByteFromECUnlocked`.
- Aborts after 8 consecutive failures; sets `allZero` when every byte read 0x00 (the X9/E14
  signature of a non-standard EC).
- Never writes.

### 7.3 UI action (W2.3)

- Tray menu: `Report my ThinkPad…` (new ID `IDM_TRAY_REPORT`, add to `res/resource.h` and
  `TrayIconHost`).
- Console button in the system panel: `EC Report`, next to `Re-probe EC`.
- Flow: confirm dialog ("This reads registers only; nothing is written") → probe → write
  `TPFanCtrl3-ECREPORT-<yyyyMMdd-HHmm>.txt` next to the exe → offer `OK` (open folder) /
  `Open GitHub issue` / `Cancel`.
- Guarded full scan: second dialog with an explicit warning ("Reads all 256 EC registers;
  may disturb firmware on some models; read-only") and a `I understand` checkbox, default No.

### 7.4 Tests (W2.4)

- `DetectLayout`: 6 cases (classic T14 sample, NS sample, all-zero sample, unreadable,
  classic-with-0-rpm, NS-with-valid-temps).
- `RedactSerial("PF1ABCDE")` → `PF1A****`.
- `BuildReportText` contains no `PF1ABCDE`, contains the model id and layout verdict.
- `BuildIssueUrl` round-trips: no raw spaces/newlines in the result, length bounded.

---

## 8. W3 — Non-standard layout plumbing (evidence-gated)

Goal: make the layout a first-class property without enabling unproven writes.

- `Types.hpp`: `enum class EcLayout { Classic, NonStandard, Unknown };`
- `EcMemoryMap` gains:
  ```cpp
  EcLayout layout = EcLayout::Classic;
  uint8_t nsCtrlStatusReg = 0x93;   // TPACPI_FAN_NS
  uint8_t nsSpeedReg = 0x95;
  ```
  `GetMemoryMapForProfile` copies `profile.ecLayout` and, for `NonStandard`, sets
  `fanCtrlReg = 0x00` (unused), `fanSpeedLowReg = 0x95`, `fanSpeedHighReg = 0x00`.
- Transport read path: when `layout == NonStandard`, read `0x93`/`0x95` and report
  `fan1Rpm = 0` with `rpmValid = false`, and expose the raw `0x95` value in `lastError_`
  text only. **No NS writes are implemented in v3.1.**
- All shipped profiles keep `EcLayout::Classic`. A profile may only be switched to
  `NonStandard` together with `verified = true` and a report URL in `evidence`.
- Tests: every shipped profile maps to `Classic`; `GetMemoryMapForProfile` for a synthetic
  NS profile exposes `nsSpeedReg == 0x95` and `fanSpeedLowReg == 0x95`; transport write
  attempt on NS returns false with `"NS layout is read-only in this build"`.

Why so conservative: no NS hardware is available to the tester, and the layout differs
across the family (`tpnsfand` warns values validated on one machine may be wrong on another).
Shipping a guess would violate S1/S7.

---

## 9. W4 — Distribution chain

### 9.1 CI (W4.1) — `.github/workflows/build.yml`

Triggers: `push` (main + tags `3.*`), `pull_request`, `workflow_dispatch`.

Jobs:

1. `build-x64` — `runs-on: windows-latest` (Windows Server 2025 / VS 2026 / v145 / CMake 4.3.2)
   ```
   cmake --preset x64-release
   cmake --build --preset x64-release --clean-first
   ctest --test-dir build/x64 -C Release --output-on-failure
   dumpbin /dependents build/x64/Release/TPFanCtrl3.exe   # gate on forbidden DLLs
   ```
   Fail the job if output matches `VCRUNTIME140|MSVCP140|ucrtbase|d3dcompiler_47`.
2. `build-arm64` — `runs-on: windows-11-arm`, same with `arm64-release`; run tests only if
   the runner can execute them (it is ARM64, so it can).
3. `package` — `needs: [build-x64, build-arm64]`, `if: startsWith(github.ref,'refs/tags/3.')`,
   builds the Inno installer for both architectures, runs
   `packaging/Build-ReleaseCandidate.ps1 -SkipTests`, uploads `dist/*` artifacts.
4. `sign` — `needs: package`, `if: vars.SIGNING_ENABLED == 'true'`, uses the chosen provider
   (see §9.3) and re-uploads signed artifacts.
5. `release` — `needs: [package, sign]` (or `[package]` when signing is off), creates the
   GitHub release from `release-notes.md` with the installer, zip, portable exe and
   `SHA256SUMS.txt`.

Rules: no secrets in the repo; signing credentials only via GitHub secrets/environments;
workflow must not push tags.

### 9.2 Inno Setup (W4.2) — `packaging/TPFanCtrl3.iss`

Required properties:

```
AppId={{8B0F5E52-4C2A-4F0B-9E38-2C5A9D7B1E44}
AppName=TPFanCtrl3
AppVersion=3.1.0
AppPublisher=TAHIR SIDDIQUE
DefaultDirName={autopf}\TPFanCtrl3
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputBaseFilename=TPFanCtrl3-{#AppVersion}-setup
Compression=lzma2/max
WizardStyle=modern
UninstallDisplayName=TPFanCtrl3 (ThinkPad fan control)
```

Components/tasks: `service` (optional, runs `TPFanCtrl3.exe -i -q`), `desktopicon`.
Files: `TPFanCtrl3.exe`, `LICENSE.txt`, `INSTALL.txt`, `Uninstall-TPFanCtrl3.ps1`; the ini is
shipped only with `Flags: onlyifdoesntexist uninsneveruninstall` so upgrades preserve user
settings.
`[Run]`: optional launch after install. `[UninstallRun]`: stop the scheduled task, run
`TPFanCtrl3.exe -u -q`, remove `TPFanCtrl3` task via `schtasks /Delete /TN TPFanCtrl3 /F`.
`[Code]`: if `TPFanCtrl3.exe` is running, offer to close it (never kill silently) so the EC is
restored first.
Silent switches (used by winget): `/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-`.

Acceptance (tester, on the real T14): install → verify ARP entry, Start Menu, task absent
until enabled → upgrade over 3.0.0-rc1 with `TPFanControl.ini` preserved → uninstall leaves
no service, task, files, or registry entry.

### 9.3 Signing (W4.3)

Primary route: **Certum Open Source Code Signing** (€49/yr, cloud via SimplySign).
Secondary route: **SignPath Foundation** (free; requires public CI builds + the policy in
`docs/CODE_SIGNING_POLICY.md` ahead of the application).

CI integration:
- Certum/SimplySign: `signtool sign /sha1 <thumbprint> /fd sha256 /tr http://timestamp.digicert.com /td sha256 <file>`
  inside an environment where the SimplySign card is available. For CI, prefer SignPath or a
  local manual signing step; do **not** store the certificate or PIN in the repo.
- SignPath: `signpath/github-action-submit-signing-request` with the organization/project/
  policy slugs supplied as secrets/vars.

Gate: `Get-AuthenticodeSignature` reports `Valid`, `signtool verify /pa /v` passes, and the
installer is signed *and* the exe inside it is signed.

Honest expectation to document in the release notes: SmartScreen may still warn until
reputation accrues (2–3 releases); EV certificates do not bypass it any more.

### 9.4 winget (W4.4)

See `docs/WINGET_SUBMISSION.md`. Deliverable in-repo: `packaging/winget/` containing the
three manifest templates (version, defaultLocale, installer) with placeholders for the hash,
plus a `README.md` describing `wingetcreate new` → `winget validate` → PR. Do **not** open the
PR from this work (mission forbids PRs).

---

## 10. W5 — First run, auto-start, ownership, updates

### 10.1 Wizard (W5.1) — `src/win/SetupWizard.*`

Trigger: no `TPFanControl.ini` next to the exe, or `--setup`, or tray "Run setup again".
Plain Win32 window (no Direct2D dependency), 380×320 minimum, DPI-scaled, five steps:

1. **Model** — detected profile name, id, verified badge, layout verdict from a read-only
   probe. Unverified → warning text and the consent checkbox.
2. **Driver** — PawnIO status: `%ProgramFiles%\PawnIO\PawnIOLib.dll` +
   `LpcThinkpadEC.bin`/`LpcACPIEC.bin`. If missing: button
   `Install PawnIO (winget)` → `ShellExecuteExW(L"runas", L"cmd.exe", L"/c winget install --id namazso.PawnIO -e --accept-package-agreements --accept-source-agreements", …)`,
   wait for exit, re-probe. Never bundle or download the driver ourselves (GPL-2.0); say so
   in the UI text.
3. **Profile** — Whisper / Balanced / Performance radio, defaults from the detected model.
4. **Fan test** — optional: 3 s at level 3, then `RestoreBiosControl`, with a live RPM
   readout; abort instantly on any read failure. Disabled (with explanation) on unverified
   models without consent.
5. **Finish** — "Start with Windows" checkbox, "Open console" checkbox, `Finish`.

Wizard state is not persisted beyond the ini; closing early must leave BIOS `0x80` in place
(it never writes except the optional fan test, which restores).

Acceptance: fresh folder + no ini → wizard appears, cancel at every step leaves the EC at
`0x80`, finish produces a valid ini and a running app.

### 10.2 Auto-start (W5.2) — `src/win/AutoStart.*`

Use `schtasks.exe` (no COM, no new libs):

```
schtasks /Create /F /TN TPFanCtrl3 /SC ONLOGON /RL HIGHEST /TR "\"<exe path>\""
schtasks /Query  /TN TPFanCtrl3
schtasks /Delete /F /TN TPFanCtrl3
```

`IsAutoStartEnabled()` → `Query` exit code 0. `SetAutoStart(bool)` → create/delete, then
verify by re-query; failures must surface as a message box with the raw exit code, never a
silent no-op. Wire the checkbox in the wizard and in the console system panel.

Note in the docs: the task runs at **logon** with highest privileges (no UAC prompt); the
Session-0 service remains the option for pre-login control.

### 10.3 EC ownership (W5.3) — `src/win/EcOwnership.*`

- Named mutex `Global\TPFanControlEcOwner`, created before transport init.
- If acquired: `owner = "GUI"` or `"SERVICE"`, writes allowed (subject to W1 gating).
- If not acquired: `owner = "READ-ONLY"`, `engine->SetWritePermission(false)`, status strip
  explains "fan control owned by the Windows service", and a `Take control` button stops the
  service and retries the mutex.
- Service start attempts the mutex first; if the GUI owns it, the service logs
  `"EC owned by desktop instance; running read-only"` and does not write.
- Release the mutex in `SafeShutdown` and on service stop, after `RestoreBiosControl`.

Acceptance: start GUI, start service → exactly one writes; status strip reports the owner;
stopping the owner lets the other take over without a restart.

### 10.4 Update check (W5.4)

Files: `src/core/HttpClient.*` (WinHTTP, `winhttp.lib`), `src/core/UpdateCheck.*`.

- `FetchLatestRelease()` → GET `https://api.github.com/repos/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/releases/latest`
  with `User-Agent: TPFanCtrl3/<version>`; timeout 8 s; no cookies, no identifiers.
- Parse `tag_name`, `body`, and assets: prefer `TPFanCtrl3-<v>-setup.exe`, fall back to the
  zip. Parse `SHA256SUMS.txt` asset if present.
- `CompareSemver("3.1.0","3.0.0")` → +1; prerelease suffixes sort below the release.
- UI: tray `Check for updates…` and one check at startup when `CheckForUpdates=1`; on newer
  version show notes excerpt + `Download` (browser) or `Open release page`. Never
  auto-install.
- If a checksum is available: download to `%TEMP%`, hash with CNG (`bcrypt`), compare;
  mismatch → refuse and show "checksum mismatch". If a signature exists, verify with
  `WinVerifyTrust` (`wintrust.lib`); unsigned → warn and require explicit consent.
- `docs/PRIVACY.md` documents exactly what the request contains.

Tests: semver table, JSON fixture parsing (store a trimmed real response in
`tests/fixtures/release.json`, read at runtime with a relative path guard), checksum parse,
hash mismatch refusal.

---

## 11. W6 — Status strip

In `ModernConsoleWindow` system panel (before the existing `PRIV:` row at ~line 1559),
render one mono line, colour-coded:

```
MODEL: Verified · LAYOUT: Classic 0x2F/0x84 · PAWNIO: 2.2.0 · WATCHDOG: ALIVE · OWNER: GUI
```

- Verified → mint; Unverified → yellow; Unknown layout / watchdog dead → crimson.
- `Read-only (unverified)` replaces `OWNER` text when writes are gated.
- Add a `Report` button beside `Re-probe EC`, and an `Auto-start: ON/OFF` button in the
  runtime options row (§W5.2).
- All values come from the snapshot fields added in §6.1 — no new globals.

Acceptance: with PawnIO installed the row reads `Verified … WATCHDOG: ALIVE`; kill the
watchdog → row turns crimson within one cycle; switch to an unverified profile id in the ini
→ row shows `Unverified` and `Read-only`.

---

## 12. Version bump and packaging

- `src/core/Types.hpp`: `kAppVersion = "3.1.0"`.
- `CMakeLists.txt`: `project(TPFanCtrl3 VERSION 3.1.0 …)`.
- `res/TPFanCtrl3.rc`: `FILEVERSION 3,1,0,0`, `PRODUCTVERSION 3,1,0,0`,
  `FileVersion`/`ProductVersion` strings `3.1.0.0`.
- `packaging/Build-ReleaseCandidate.ps1`: default `-Version "3.1.0"`; copy the installer,
  zip, portable exe and `SHA256SUMS.txt` to `dist/`; keep the `/MT` dumpbin gate.
- `release-notes.md`: rewrite for 3.1.0, including the verified/unverified policy, signing
  status, PawnIO requirement, and the watchdog explanation.

---

## 12A. Flagship Upgrades W7–W11 (Strict S1–S8 Compliant)

- **W7 — Modern Standby (`S0ix`) & Thermal Service Conflict Scanner**:
  - Subscribe to both `PowerRegisterSuspendResumeNotification` (`PBT_APMSUSPEND` / `PBT_APMRESUMEAUTOMATIC`) and `GUID_CONSOLE_DISPLAY_STATE` (`RegisterPowerSettingNotification`). Restore `0x80` on suspend/display-off when enabled (`ModernStandbyGuard=1`), suspend non-BIOS polling while dormant, and cleanly re-initialize on resume.
  - Probe `LITSSVC` (Lenovo Intelligent Thermal Solution Service) and Vantage power services once on startup/re-probe; expose non-fatal `conflictWarning` in snapshot + console banner without killing services.
- **W8 — Anti-Yoyo Smoothing, Live Auto-Calibration & Drift Alerts**:
  - `ThermalFeatures.*`: EMA filter (`TempSmoothingAlpha`) + rising ramp-up dwell (`RampUpDwellSec`) feeding Smart evaluation while **unsmoothed `maxTemp`** strictly governs `CriticalTempC`, `ManModeExit`, and `NoCpuTemp` bypasses.
  - `FanCalibrator`: sweeps discrete stops `{0, 1..7, 64}` safely (3 s settle), gating behind verified/consented model & watchdog; aborts immediately to `0x80` on read error or critical temp; stores `CalibratedRpm1`/`CalibratedRpm2`.
  - `FanDriftMonitor`: compares settled RPM against calibrated baseline at active fan stop; warns when deficit exceeds `DriftWarnPct` (default 15%).
- **W9 — Per-App Auto Profiles, Named-Pipe CLI IPC & Quiet Timer**:
  - `ProcessRuleEngine`: `AppRule=exe|Whisper|Balanced|Performance|Bios|Smart|Manual` evaluated every poll cycle against active process names (`CreateToolhelp32Snapshot`); restores prior preset on process exit.
  - ACL-restricted Named Pipe `\\.\pipe\TPFanCtrl3Control` supporting CLI forwarding (`--status`, `--set-mode`, `--set-level`, `--set-profile`, `--quiet-timer <mins>`) with strict `IsWritableFanLevel` and model write-permission validation.
  - Quiet Timer (`QuietTimerMins`) temporarily caps max non-critical fan output to Whisper/max-stop L3 until timer expiry or critical temp override.
- **W10 — Native Direct2D Interactive Curve Studio & Zoomable History**:
  - Drag/click curve breakpoints in `ModernConsoleWindow` (snapped via `IniConfig::SanitizeCurve`), toggle raw vs smoothed cursor, launch live `Auto-Calibrate`, inspect settled RPM baseline table and `FanDrift` badge, and switch sparkline/history range between `5M` and `30M` (360-sample ring buffer).
- **W11 — Customizable Hotkeys & 3-Mode Tray Icons**:
  - Configurable global hotkey strings (`HotkeyBios`, `HotkeySmart`, `HotkeyManual`, `HotkeyHud`, `HotkeyQuiet`) via `ParseHotkeySpec` + Win32 `RegisterHotKey`.
  - `TrayIconMode`: `0` = Numeric Temp, `1` = Live RPM Gauge bar+label, `2` = Dual Temp + Fan Level badge.

---

## 13. Verification matrix (tester runs this)

| # | Check | Command / action | Expected |
|---|---|---|---|
| 1 | CMake configure + build | `cmake --preset x64-release && cmake --build --preset x64-release --clean-first` | 0 errors, 0 warnings |
| 2 | MSBuild rebuild | `MSBuild.exe TPFanCtrl3.sln -t:Rebuild -p:Configuration=Release -p:Platform=x64 -m` | 0/0 |
| 3 | Tests | `ctest --test-dir build/x64 -C Release --output-on-failure` | 100 %, new suites present |
| 4 | Static CRT | `dumpbin /dependents build/x64/Release/TPFanCtrl3.exe` | no VC runtime, no d3dcompiler_47 |
| 5 | Allowlist | unit tests | rejected values never reach a transport |
| 6 | CPU gate | `NoCpu` fake transport test | exactly one `0x80` per fan |
| 7 | Watchdog logic | `WatchdogPolicy` tests | boundary cases pass |
| 8 | Watchdog live | freeze the app at Manual 7 | fan returns to BIOS ≤6 s, log line present |
| 9 | Model gating | set unverified profile id in ini | app runs, no non-`0x80` writes, warning shown |
| 10 | Probe report | `EC Report` on the T14 | layout `Classic`, values match validation doc, no serial |
| 11 | Status strip | run with PawnIO | `Verified … WATCHDOG: ALIVE` |
| 12 | Auto-start | toggle on → logoff/logon | app starts, no UAC prompt; task present |
| 13 | Ownership | GUI + service | one writer, owner shown, takeover works |
| 14 | Updater | force a fake newer tag fixture | prompt shown, mismatch refused |
| 15 | Installer | install → upgrade → uninstall | ini preserved, no leftovers |
| 16 | Silent install | `TPFanCtrl3-3.1.0-setup.exe /VERYSILENT` | exit 0, no UI |
| 17 | Signature | `Get-AuthenticodeSignature` | `Valid` on exe and installer (or documented as blocked) |
| 18 | BIOS restore | exit via tray, kill, watchdog, service stop | `0x2F=0x80` in every case |

Command reference for this machine (Git Bash):

```bash
export PATH="/c/Program Files/CMake/bin:$PATH"
cmake --preset x64-release && cmake --build --preset x64-release --clean-first
"/c/Program Files (x86)/Microsoft Visual Studio/18/BuildTools/MSBuild/Current/Bin/MSBuild.exe" \
  TPFanCtrl3.sln -t:Rebuild -p:Configuration=Release -p:Platform=x64 -m
ctest --test-dir build/x64 -C Release --output-on-failure
MSYS2_ARG_CONV_EXCL='*' "/c/Program Files (x86)/Microsoft Visual Studio/18/BuildTools/VC/Tools/MSVC/14.52.37025/bin/Hostx64/x64/dumpbin.exe" \
  /dependents build/x64/Release/TPFanCtrl3.exe
```

Hardware helpers already exist: `C:\Temp\tpfan_hw.ps1`, `C:\Temp\tpfan_maxrpm.ps1`,
`C:\Temp\tpfan_service.ps1`, `C:\Temp\tpfan_ecstate.ps1`. Test folder `C:\Temp\TPFanTest`.

---

## 14. Definition of done

1. All W0–W6 code present, both build systems in sync, `/W4` clean, tests green.
2. No invariant S1–S8 regressed; each has a test or a documented manual gate.
3. Installer builds locally and passes install/upgrade/uninstall on the T14.
4. CI workflow is syntactically valid (`act` not required; review by eye + first push is not
   allowed in this mission — the tester will validate on a branch later).
5. `README.md` matrix matches the 17 profiles exactly.
6. `docs/PRIVACY.md`, `docs/CODE_SIGNING_POLICY.md`, `docs/WINGET_SUBMISSION.md` present and
   consistent with the code.
7. Handback report follows §15 and states what was **not** verified.

## 15. Required handback format (builder → tester)

```
## Build
cmake: <result>            msbuild: <result>       warnings: <n>
## Tests
ctest: <x/y>               new suites: <list>
## Files changed
<path> — <one line>
## Invariants
S1..S8: <test name or manual gate>
## Not verified
<explicit list, with reason>
## Open questions
<only if blocking>
```

Never claim a hardware result you did not observe. "Compiled" is not "works".
