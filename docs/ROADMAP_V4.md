# Roadmap — 3.1.1 hotfix → 4.0 suite → 5.0 decision

**Owner:** the human maintainer. **Refined by:** PLANNER (Gemini 4 Neon). **Executed by:** EXECUTOR
(Gemini 3.5 Flash-Lite) one card at a time. **Documented by:** DOCS (Gemini Hydrogen).

This file is a seed, not a wish list. The planner may reorder work inside a milestone and split cards,
but changing a milestone's goal, its exit criteria or anything in the **Non-goals** section requires
an ADR and the maintainer's approval.

---

## Principles

1. Ship small, verify hard: a release is done when a command proves it, not when the code compiles.
2. A hotfix contains fixes only. Features wait for the next major.
3. Nothing is claimed that was not measured on real hardware.
4. Every irreversible action has a restore path.
5. The repository stays the single source of truth; this roadmap is updated, never forked into a doc.

---

## Milestone status

| Milestone | Version | Goal | Status |
|---|---|---|---|
| M0 | 3.1.1 | Hardening hotfix: 11 known defects, zero new features | **Next** |
| M1 | 4.0.0 | IPC v2 + hardware health provider | Planned |
| M2 | 4.0.x | Suite installer + SignPath signing | Planned |
| M3 | 4.1.0 | WinCraft Thermals page GA | Planned (cross-repo) |
| M4 | 5.0 | Single-shell decision | Deferred |

---

## M0 — 3.1.1 hardening hotfix

**Goal:** close every known defect in the shipped 3.1.0 build and make the release provably clean.
**Ship criterion:** static analysis clean or waived in writing, fuzzed parsers, soak test passed,
full T14 hardware matrix re-run, release assets hash-verified after download.

### Defect register

| Card | Defect | Files | Acceptance |
|---|---|---|---|
| M0-001 | Control pipe accepts remote (SMB) clients | `src/win/WinSystemGuards.cpp` | `PIPE_REJECT_REMOTE_CLIENTS` present in the open mode |
| M0-002 | Pipe DACL is inheritable and carries a pointless `CO` ACE | `src/win/WinSystemGuards.cpp` | SDDL uses `P` (protected) and grants only `BA`/`SY` |
| M0-003 | `TerminateThread` in `ControlPipeServer::Stop()` | `src/win/WinSystemGuards.cpp` | No `TerminateThread`; shutdown joins within 2 s |
| M0-004 | Watchdog defaults to the `p1-gen7-9-ultra` profile | `src/win/main.cpp` | Missing `--profile` fails closed instead of guessing |
| M0-005 | Updater download has no size or redirect cap | `src/core/UpdateCheck.cpp` | Hard cap on bytes and redirects; SHA-256 checked before reveal |
| M0-006 | `--set-level N` can emit a transient `0x40` | `src/core/SmartCurveEngine.cpp`, `src/win/main.cpp`, `tests/CoreTests.cpp` | Test asserts the first write equals the requested level |
| M0-007 | IPC forward runs before `-i`/`-u` handling | `src/win/main.cpp` | Install/uninstall take precedence; behaviour documented |
| M0-008 | `--set-level 128` leaves Manual mode with BIOS control | `src/win/main.cpp` | Value rejected, or mapped to an explicit BIOS switch |
| M0-009 | `IsAutoStartEnabled()` blocks the UI up to 15 s | `src/win/AutoStart.cpp`, `src/win/main.cpp` | Query runs off the message thread; result cached |
| M0-010 | CLI/IPC parsing is untestable in `main.cpp` | `src/core/CliCommands.cpp` + `.hpp` (new), `src/win/main.cpp`, `tests/CoreTests.cpp` | Parser is pure and covered by tests for every accepted/rejected form |
| M0-011 | Uninstall leaves config, logs, CSV and EC reports; no legacy `Run` key cleanup | `packaging/TPFanCtrl3.iss`, `packaging/Uninstall-TPFanCtrl3.ps1` | Purge option removes app data; legacy key removed; service failure surfaced |
| M0-012 | Browser demo: `0.0.0.0` bind, no reduced-motion, no error boundary, no favicon/og:image, no download CTA | `package.json`, `index.html`, `src/App.tsx`, `src/components/TopBar.tsx` | Dev server binds `127.0.0.1`; reduced motion respected; CTA reaches the release page |

M0-001 and M0-002 are one defect split into two cards. M0-010 and M0-012 will be split further by the
planner because they touch more than three files.

### Gates

| Gate | Command | Owner |
|---|---|---|
| Build x64, zero warnings | `cmake --build --preset x64-release --config Release` | AI |
| Core tests | `ctest --test-dir build/x64 -C Release --output-on-failure` | AI |
| Static analysis | MSVC `/analyze` + clang-tidy, findings fixed or waived | AI |
| Sanitizers | ASan + UBSan run of the core tests (clang-cl) | AI |
| Parser fuzzing | 10 minutes each on `IniConfig` and `CliCommands`, no crash or hang | AI |
| Dependency gate | dumpbin: no forbidden DLLs | AI |
| ARM64 build | `cmake --build --preset arm64-release --config Release` | AI |
| Soak | 24 h run: RSS, handles, watchdog re-arm, no stuck fan | HUMAN |
| Hardware matrix | levels 0–7, 64, 128, smart 1/2, suspend, lid, kill test, second instance, upgrade from 3.1.0 | HUMAN |
| Release integrity | download assets, `SHA256SUMS.txt` matches, updater URL resolves | HUMAN |

### Out of scope for M0

Signing, WinCraft integration, health provider, new UI, new settings, anything that changes
`TPFanControl.ini` semantics.

---

## M1 — 4.0.0 IPC v2 and health provider

**Goal:** make TPFanCtrl3 the health engine another app can rely on, without giving up the native
console.

**In scope**

- Versioned JSON protocol over the existing pipe: `{"v":2,"cmd":"status"}` → typed response with an
  explicit error code. Human-readable `--status` stays for compatibility.
- Session token: the server issues a token on first connect; commands carrying a stale token are
  refused. The token lives only in memory.
- `--version` and `--status --json`.
- Health provider: battery design/current capacity and cycle count; NVMe/SATA SMART via
  `IOCTL_STORAGE_QUERY_PROPERTY`; thermal summary from the engine; driver inventory; Windows
  build/EOL; security posture (HVCI, Secure Boot, BitLocker, Defender).
- Pure logic in `src/core/health/`, probes behind interfaces, mocked in tests.
- A native **Health** tab in the console plus redacted HTML/JSON report export.
- `docs/IPC.md` as the public contract for WinCraft.

**Exit criteria:** protocol documented and covered by an integration test; every probe has a mock and
a failure path; report opens offline and contains no hostname, username, serial or MAC; T14 run shows
real battery and SSD values.

**Out of scope:** cleanup, startup management, tweak catalogues, anything destructive.

---

## M2 — 4.0.x suite installer and signing

**Goal:** make the suite installable, trusted and updatable.

- Inno installer offers TPFanCtrl3 alone or with WinCraft; WinCraft is downloaded from its official
  release at install time and hash-checked — never bundled.
- SignPath Foundation application (OSI licence, public repo, signing policy already published);
  wire the signing step into the release workflow once approved.
- winget manifest with real digests; Scoop/Chocolatey only after winget is accepted.
- Release notes generated from `CHANGELOG.md`.

**Exit criteria:** SmartScreen shows a verified publisher; silent install and uninstall leave no
service, task or leftover data; `winget install` succeeds on a clean VM.

---

## M3 — 4.1 WinCraft Thermals GA (cross-repo)

**Goal:** one suite, two entry points.

- WinCraft adds a Thermals page that consumes IPC v2 (start/stop the controller, switch mode and
  preset, show live RPM and temperature).
- WinCraft's existing change-history model governs every fan change it makes; undo restores BIOS
  control.
- TPFanCtrl3 detects WinCraft and offers a deep link to tuning; WinCraft offers a deep link back.
- Cross-repo contract written once, in `docs/IPC.md`, and versioned.

**Exit criteria:** both apps installed from the suite; mode change from WinCraft appears in the TPFanCtrl3
log; killing WinCraft does not leave a pinned fan; uninstalling either leaves the other working.

---

## M4 — 5.0 single-shell decision (deferred)

Decide on evidence, not preference, whether to merge the two apps into one Tauri shell.

| Criterion | Threshold that favours merging |
|---|---|
| Installer size | Users reject the two-installer flow in support threads |
| Maintenance cost | More than 20 % of maintainer time spent on cross-app plumbing |
| Confusion | Recurring "which app do I install" questions |
| Stability | The bridge produces more bugs than the engine |

If the threshold is not met, stay with two binaries. This decision requires an ADR.

---

## Non-goals (require an ADR to revisit)

- Registry "cleaning", RAM "optimisers", FPS or latency claims.
- Reimplementing WinCraft's 163 tuning controls in C++.
- Bundling or copying GPL software (BleachBit, smartmontools, PawnIO binaries).
- Telemetry, accounts, cloud sync, crash upload without explicit user action.
- Supporting a ThinkPad model without a physical EC report.
- A plugin system before the IPC contract has shipped and been consumed once.

---

## Cross-cutting rules

- **Versioning:** SemVer. `PATCH` = fixes and docs, `MINOR` = backward-compatible features, `MAJOR` =
  behaviour or protocol break. `TPFanControl.ini` compatibility is part of the public API.
- **Compatibility promise:** an existing ini keeps working across every 3.x and 4.x release.
- **Deprecation:** a CLI flag or ini key is announced one minor release before removal and logged at
  startup when used.
- **Documentation debt:** a merged card that changes behaviour without updating the matching page is
  incomplete.

## Risks

| Risk | Likelihood | Impact | Mitigation |
|---|---|---|---|
| Executor touches an invariant | Low | Critical | Cards list forbidden files; safety cards need human approval |
| Prompt drift after model updates | Medium | Medium | Contract is versioned; weekly drift check |
| Health provider reads wrong SMART data | Medium | High | Mocked probes, per-drive validation, read-only |
| Suite installer breaks an existing 3.1 install | Medium | High | Test upgrade path on a clean VM before release |
| Scope creep into "PC cleaner" territory | High | High | Non-goals section is binding |
