## What changed

<!-- One or two sentences. Link the issue it fixes, if there is one. -->

## Why

<!-- The behaviour before this PR, and what is wrong with it. -->

## Verification

<!-- Tick what you actually ran. For hardware paths, name the model you tested on. -->

- [ ] `cmake --build --preset x64-release` (zero warnings)
- [ ] `ctest --test-dir build/x64 -C Release --output-on-failure`
- [ ] `bun run lint` / `bun run build` (if the web console changed)
- [ ] Hardware test on: <!-- model, BIOS, result -->

## Safety checklist

- [ ] Fan writes stay inside the allowlist (`0..7`, `64`, `128`) and go through `IEcTransport`.
- [ ] The watchdog and BIOS-restore paths still behave if this process dies.
- [ ] Unverified models are still read-only unless `AllowUnverifiedWrites=1`.
- [ ] `CMakeLists.txt` and `TPFanCtrl3.vcxproj` are in sync (if files were added or removed).
- [ ] `legacy/` is untouched.

## Changelog

- [ ] Added an entry under **Unreleased** in `CHANGELOG.md`.
