# TPFanCtrl3 Code Signing Policy

This document describes how TPFanCtrl3 release binaries are built, reviewed and signed. It is
published so that users, and signing providers such as the SignPath Foundation, can verify
that a signed binary corresponds to this public source tree.

Project: <https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3>
Maintainer and approver: TAHIR SIDDIQUE (GitHub `TAHIRSIDDIKI98`).

## What is signed

Only the release artifacts built from this repository:

- `TPFanCtrl3.exe` (x64 and ARM64)
- `TPFanCtrl3-<version>-setup.exe` (Inno Setup installer)

Nothing else is signed, and no binary is signed that was not produced by the build described
below.

## How releases are built

1. A release tag (`3.x.y`) is created on `main`.
2. GitHub Actions (`.github/workflows/build.yml`) builds on GitHub-hosted runners:
   - `windows-latest` — Windows Server 2025, Visual Studio 2026, MSVC toolset v145,
     CMake 4.3.2 — for x64;
   - `windows-11-arm` — native ARM64.
3. The workflow configures with the repository's `CMakePresets.json`, builds with the static
   CRT (`/MT`) and C++26 (`/std:c++latest`), then runs the unit test suite (`ctest`).
4. A build fails, and nothing is signed, if:
   - any test fails;
   - the binary imports a VC runtime DLL (`VCRUNTIME140`, `MSVCP140`, `ucrtbase`) instead of
     using the static CRT;
   - the binary imports `d3dcompiler_47.dll` (it is loaded dynamically at runtime).
5. The installer is built from `packaging/TPFanCtrl3.iss` on the x64 artifact.
6. Checksums (`SHA256SUMS.txt`) are generated from the unsigned artifacts.

## How signing is approved

- Builds are reproducible from the tagged commit; the workflow file that produces them is in
  this repository and reviewed like any other code change.
- Signing requests are submitted by the maintainer only, after the test suite and the
  packaging checks above have passed.
- Each signing request is approved manually by the maintainer (single-maintainer project).
  Multi-factor authentication is enabled on both the GitHub account and the signing service.
- No signing key, PIN or certificate file is ever stored in the repository or in CI logs.
  Certum/SimplySign keys stay in the provider's HSM/cloud token; SignPath keys stay in their
  HSM.

## Verifying a download

```powershell
Get-AuthenticodeSignature .\TPFanCtrl3.exe | Format-List Status, SignerCertificate
Get-FileHash .\TPFanCtrl3.exe -Algorithm SHA256
```

Compare the hash with `SHA256SUMS.txt` from the same release. The publisher shown by Windows
will be the certificate subject used by the signing service (for SignPath-signed builds the
certificate is issued to the SignPath Foundation on the project's behalf).

## What signing does not promise

- A signature means "this binary came from this repository's build"; it does not mean the
  software is free of bugs. Fan control writes to firmware-adjacent registers — read
  `README.md` and the verified-model policy before use.
- SmartScreen reputation accrues over time. A newly signed binary can still show a warning;
  see Microsoft's SmartScreen documentation. EV certificates do not bypass this.

## Reporting a problem with a signed binary

Open an issue at <https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/issues> with the version, the
SHA-256 of the file, and where it was downloaded from. If a signed binary does not match the
published hash, treat it as untrusted and do not run it.
