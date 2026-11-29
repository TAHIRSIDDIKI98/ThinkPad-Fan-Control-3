# Contributing to TPFanCtrl3

Thanks for helping. This project touches real Embedded Controller registers, so the bar for
changes is deliberately high — but there is a lot you can do without touching the C++ at all.

## The most useful thing you can do: report your ThinkPad

Fan control is only unlocked on models that have been measured on real hardware. If you own a
ThinkPad from the [supported list](README.md#supported-thinkpads) that is not marked verified:

1. Run TPFanCtrl3, open the tray menu and choose **Create EC Report**.
2. Read the generated `TPFanCtrl3-ECREPORT-*.txt`. It contains a partial SKU only — no username,
   hostname, MAC address or file paths. Delete any line you do not want to publish.
3. Open an [EC report issue](https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/issues/new?template=ec_report.yml)
   and paste the report.

Confirmed layouts are added to `ModelDatabase` with an evidence link and shipped in the next
release. That is how `T14 Gen 1` became verified.

## Reporting bugs

Use the issue templates. A useful report includes:

- TPFanCtrl3 version (from the title bar or `TPFanCtrl3.exe --status`),
- ThinkPad model and machine type (`Get-CimInstance Win32_ComputerSystem`),
- BIOS/EC version, Windows build, PawnIO version,
- the relevant lines from `TPFanControl.log`,
- what you expected versus what the fan actually did.

Never attach a full EC dump from an unverified model without saying so — it may contain a serial.

## Development setup

Requirements: Windows 10/11, Visual Studio 2022 (17.10+) or 2026 with the C++26 toolchain,
Windows SDK, CMake 3.25+.

```powershell
cmake --preset x64-release
cmake --build --preset x64-release
ctest --test-dir build/x64 -C Release --output-on-failure
```

For the browser simulator:

```bash
bun install
bun run dev     # http://localhost:3000
bun run lint    # tsc --noEmit
```

## Code rules

- **C++26**, `/std:c++latest`, `/Zc:__cplusplus`, `/W4` and **zero warnings**. Do not suppress a
  warning; fix the cause.
- **Static `/MT` CRT** and no new runtime DLL dependencies. CI enforces this via `dumpbin`.
- Keep `CMakeLists.txt` and `TPFanCtrl3.vcxproj` in sync when you add or remove a source file.
- Fan writes must stay inside the allowlist (`0..7`, `64`, `128`) and must go through
  `IEcTransport::WriteFanLevel`. A change that writes a raw register value will be rejected.
- Every new safety path needs a test or a documented manual verification. "It compiled" is not
  evidence.
- Do not modify `legacy/`; it is reference material from TPFanCtrl2.
- Do not add analytics, telemetry, auto-update that installs silently, or network calls outside the
  documented release check.

## Pull requests

1. One topic per PR; keep unrelated reformatting out.
2. Describe the behaviour change and how you verified it (build, test, or hardware evidence).
3. Update `CHANGELOG.md` under **Unreleased** for user-visible changes.
4. If the change affects hardware writes, say which model you tested on. Untested hardware paths
   will be merged only behind the read-only gate.

## Adding a verified model

1. Add or update the entry in `src/core/ModelDatabase.cpp` (`verified = true`, evidence link, EC
   layout, fan count, preset curves).
2. Add the machine to the verified table in `README.md` and the evidence to
   `docs/T14_GEN1_HARDWARE_VALIDATION.md`-style notes.
3. Add a `CoreTests.cpp` case that the SMBIOS matcher selects the profile.

## Licence

By contributing you agree your work is released under the [Unlicense](LICENSE).
