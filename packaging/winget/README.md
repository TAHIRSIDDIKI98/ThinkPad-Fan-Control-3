# TPFanCtrl3 Winget Manifest Templates

Target package identifier: `TAHIRSIDDIKI98.TPFanCtrl3`

Before submitting a pull request to `microsoft/winget-pkgs`:

1. Publish GitHub Release `3.1.0` with final signed (or explicitly unsigned) installers:
   - `TPFanCtrl3-3.1.0-setup.exe` (x64)
   - `TPFanCtrl3-3.1.0-setup-arm64.exe` (ARM64)
2. Replace `<SHA256 of the signed x64 installer>` and `<SHA256 of the signed arm64 installer>` in `TAHIRSIDDIKI98.TPFanCtrl3.installer.yaml` with the lowercase/uppercase SHA-256 hex hashes from `SHA256SUMS.txt`.
3. Validate locally on Windows:

```powershell
winget validate .\packaging\winget
winget install --manifest .\packaging\winget
```

See `docs/WINGET_SUBMISSION.md` for full maintainer runbook and `wingetcreate` instructions.
