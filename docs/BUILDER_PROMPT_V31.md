# Builder Agent Handover Prompt — TPFanCtrl3 v3.1 "Verified"

Copy everything below the line into the builder agent. It assumes no memory of this
conversation; the spec it references contains the full context.

---

You are the implementer for **TPFanCtrl3 v3.1 "Verified"**, a C++26 Windows ThinkPad fan
controller. The tester (a separate agent) wrote the specification and will verify your work on
real hardware. Read these two files first, in this order:

1. `docs/RELEASE_PLAN_V31.md` — the contract: scope, safety invariants, per-work-package
   requirements, acceptance tests, verification matrix.
2. `docs/SESSION_LOG_V3_WINDOWS_MSVC_T14GEN1.md` — the history: what was already fixed, what
   is already proven on hardware, and which defects are closed.

If the spec and the code disagree, **report the conflict** — do not silently pick one.

## Absolute rules

1. **Do not commit, tag, push, open PRs, or edit `legacy/`.** Leave the working tree dirty.
2. **No third-party runtime libraries.** Build-time tools are fine; nothing new gets linked
   into the exe. Keep static CRT (`/MT`) and C++26 (`/std:c++latest`, `/Zc:__cplusplus`).
3. **`CMakeLists.txt` and `TPFanCtrl3.vcxproj` must list every source file identically.**
   Adding a `.cpp` without updating both is a build-breaking bug.
4. **Never suppress warnings.** `/W4` must stay at 0 warnings.
5. **Never fabricate sensor data.** Invalid reads stay invalid.
6. **Never bypass the safety invariants S1–S8** in `docs/RELEASE_PLAN_V31.md` §3 — they are
   the reason this release exists.
7. **Do not trust the approved-plan prose over the current source.** Example: the plan said
   readback exists only on the dual-fan branch; the source shows both branches verify. The
   real gaps are listed in the spec §1.2 — implement those.
8. **Do not add `.github/workflows/` files other than `build.yml`**, and do not add secrets.

## Environment (verified on the target machine)

- VS 2026 Build Tools: `C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools`,
  MSVC 14.52.37025, toolset **v145**, Windows SDK 10.0.26100.
- CMake 4.4.4 at `C:\Program Files\CMake\bin`.
- Shell is Git Bash on Windows; use POSIX syntax. Native switches like `/dependents` need
  `MSYS2_ARG_CONV_EXCL='*'`.
- Hardware: ThinkPad T14 Gen 1, `20S0S1MC00`, i7-10510U, profile `t14-t14s-gen1-4-intel`.
- PawnIO 2.2.0 with modules in `C:\Program Files\PawnIO` (`LpcThinkpadEC.bin`,
  `LpcACPIEC.bin`, `LpcIO.bin`, `LpcCrOSEC.bin`). The MSI ships those modules — never bundle
  or redistribute `PawnIO_setup.exe` (GPL-2.0): install via winget and reference it.
- Build/test commands are in the spec §13.
- Uncommitted baseline at hand-off: `res/app.manifest` now has `requireAdministrator`,
  `packaging/Build-ReleaseCandidate.ps1` and `packaging/Install-TPFanCtrl3.ps1` have updated
  PawnIO instructions, `release-notes.md` reflects that. Keep those changes; build on them.

## Task order (do not reorder — each step gates the next)

| # | Task | Spec section | Done when |
|---|---|---|---|
| 1 | Allowlist `IsWritableFanLevel` + transport rejection | §5.1 | unit test proves rejected values never write |
| 2 | `RestoreBiosControl` helper, replace ad-hoc `0x80` writes | §5.2 | grep shows only the helper/SEH/engine call sites |
| 3 | CPU-validity gate in `StepCycle` | §5.3 | `NoCpu` fake test: one `0x80` per fan, then hold |
| 4 | `WatchdogPolicy` pure logic + tests | §5.4 | boundary tests pass (4 999 / 5 000 ms, clean exit, dead parent) |
| 5 | Watchdog process (`--watchdog`) + parent heartbeat wiring | §5.4 | GUI run spawns it; clean exit makes it exit without writing |
| 6 | Fault-injection suite (Timeout/AllOnes/Stall/NoCpu/Deny) | §5.5 | 5 new suites green |
| 7 | `verified`/`evidence`/`ecLayout` schema, appended fields, 17 profiles updated | §6.1–6.2 | aggregate init still compiles; only T14 verified |
| 8 | Write gating + first-run consent + README matrix | §6.3–6.4 | unverified profile cannot write; README matches 17 rows |
| 9 | `EcDiagnostics` layout detection, report builder, issue URL | §7.1 | 6 detection cases + redaction + URL tests pass |
| 10 | `DumpEcRange` transport API + tray/console report actions | §7.2–7.3 | report file written, contains no serial |
| 11 | `EcLayout` plumbing, NS read-only path | §8 | all shipped profiles Classic; NS writes refused |
| 12 | `.github/workflows/build.yml` (x64 + ARM64) | §9.1 | YAML valid; jobs mirror the local commands |
| 13 | `packaging/TPFanCtrl3.iss` + packaging script update | §9.2, §12 | installer builds and installs silently |
| 14 | Signing docs/pipeline hooks | §9.3 | CI has a sign step gated on a var; no keys in repo |
| 15 | winget manifest templates + submission notes | §9.4 | `packaging/winget/` has 3 manifests + README |
| 16 | Setup wizard (model → driver → profile → fan test → finish) | §10.1 | fresh folder opens wizard; cancel leaves `0x80` |
| 17 | Auto-start via `schtasks` + console toggle | §10.2 | toggle creates/removes the task, verified by query |
| 18 | EC ownership mutex + read-only watcher mode | §10.3 | GUI + service = exactly one writer |
| 19 | Update check (WinHTTP, semver, checksum, WinVerifyTrust) | §10.4 | fixture tests pass; never auto-installs |
| 20 | Status strip + Report/Auto-start buttons | §11 | strip shows Verified/layout/PawnIO/watchdog/owner |
| 21 | Version bump to 3.1.0 (4 places) | §12 | exe reports 3.1.0.0 |
| 22 | Release notes + SEO README rewrite | §12, §6.4 | notes + SEO README state verified policy, PawnIO, startup, features |
| 23 | Flagship W7–W11 (S0ix + Conflicts + Smoothing/Calibration/Drift + AppRules/IPC/Quiet + D2D Curve Studio/5M-30M History + Hotkeys/3-Mode Tray) | §12A | pure logic unit-tested; all hardware writes strictly S1–S8 gated |

## Engineering notes that will save you time

- `ThinkPadModelProfile` is brace-initialised at 17 sites. **Append** new fields after
  `notes`; never insert in the middle.
- `EcLayout` must live in `Types.hpp` (declared next to `EcPortType`), because
  `EcMemoryMap.hpp` includes `Types.hpp`, not the other way round.
- `SmartCurveEngine` computes sensors before it issues fan commands inside `StepCycle`
  (`src/core/SmartCurveEngine.cpp:470`); the CPU gate belongs there, and `WriteFanCommand`
  (`:785`) should also refuse writes when `cpuTempValid == false` so future callers cannot
  bypass it.
- `DynamicEcPortTransport::WriteFanLevel` (`:826`) already verifies by readback in both
  branches. Extend, don't rewrite. On five verification failures, call
  `RestoreBiosControl` and log an emergency line instead of only returning `false`.
- The SEH crash handler cannot allocate; keep it to fixed-size buffers and raw
  `WriteFanLevel(fan, 0x80)` calls.
- Watchdog must never start for WMI-only or virtual transports — there is nothing to rescue.
- Service mode runs in Session 0 and cannot show UI: every new user-facing message needs a
  headless path that only logs.
- `IniConfig` keys are lowercased on parse; add `allowunverifiedwrites`, `startwithwindows`,
  `checkforupdates` with sane defaults so old ini files keep working.
- Keep `TPFanControl.ini` backward compatible: never rename or remove an existing key.

## Verification you must run before handing back

```bash
export PATH="/c/Program Files/CMake/bin:$PATH"
cmake --preset x64-release
cmake --build --preset x64-release --clean-first
ctest --test-dir build/x64 -C Release --output-on-failure
"/c/Program Files (x86)/Microsoft Visual Studio/18/BuildTools/MSBuild/Current/Bin/MSBuild.exe" \
  TPFanCtrl3.sln -t:Rebuild -p:Configuration=Release -p:Platform=x64 -m
MSYS2_ARG_CONV_EXCL='*' "/c/Program Files (x86)/Microsoft Visual Studio/18/BuildTools/VC/Tools/MSVC/14.52.37025/bin/Hostx64/x64/dumpbin.exe" \
  /dependents build/x64/Release/TPFanCtrl3.exe
powershell.exe -NoProfile -ExecutionPolicy Bypass -File packaging/Build-ReleaseCandidate.ps1 -Version "3.1.0" -Arch x64
```

Do not report success on a build you did not run, and do not report a hardware behaviour you
did not observe. If a step is blocked (certificate not purchased, winget PR forbidden, no
ARM64 hardware), write it in "Not verified" with the reason.

## Handback format (mandatory)

```
## Build
cmake: <0 errors / n warnings>   msbuild: <result>
## Tests
ctest: <n/n passed>              new suites: <list>
## Files changed
<path> — <one line each>
## Invariants S1-S8
S1: <test or gate> … S8: <test or gate>
## Hardware observed (if any)
<what you ran, on which machine, and the values you actually read>
## Not verified
<explicit list + reason>
## Open questions
<only if blocking>
```

Stop after the handback. The tester will re-run the matrix, exercise the watchdog on real
hardware, and finalise the release.
