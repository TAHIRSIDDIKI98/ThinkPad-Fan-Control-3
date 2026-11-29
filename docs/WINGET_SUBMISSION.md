# Publishing TPFanCtrl3 to winget

Target identifier: **`TAHIRSIDDIKI98.TPFanCtrl3`**
Installer type: **Inno Setup** (built by `packaging/TPFanCtrl3.iss`)
Scope: machine-wide (`Program Files`), requires elevation during install.

This is a specification for the builder agent and a runbook for the maintainer. Creating the
PR is the maintainer's action, not the builder's.

## 1. Requirements that shape the manifests

From `microsoft/winget-pkgs` policies:

- Installers must be MSI, APPX/MSIX, or an `.exe` installer (Inno is a recognised type).
  **PowerShell/batch script installers are rejected.**
- Installation must succeed **without user interaction** in the default silent mode.
- Every manifest needs `InstallerSha256`.
- One package version per pull request; multi-file manifest (version + defaultLocale +
  installer).
- The package must install and uninstall cleanly for both administrators and standard users
  (elevation prompt during install is acceptable).

Our Inno installer satisfies this with:
`/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-`.

## 2. Files to create (templates)

`packaging/winget/TAHIRSIDDIKI98.TPFanCtrl3.yaml`:

```yaml
PackageIdentifier: TAHIRSIDDIKI98.TPFanCtrl3
PackageVersion: 3.1.0
DefaultLocale: en-US
ManifestType: version
ManifestVersion: 1.10.0
```

`packaging/winget/TAHIRSIDDIKI98.TPFanCtrl3.locale.en-US.yaml`:

```yaml
PackageIdentifier: TAHIRSIDDIKI98.TPFanCtrl3
PackageVersion: 3.1.0
PackageLocale: en-US
Publisher: TAHIR SIDDIQUE
PublisherUrl: https://github.com/TAHIRSIDDIKI98
PublisherSupportUrl: https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/issues
PackageName: TPFanCtrl3
PackageUrl: https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3
License: Unlicense
LicenseUrl: https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/blob/main/LICENSE
ShortDescription: Fan control and thermal console for 2020-2026 ThinkPads.
Description: >-
  Native C++26 fan controller for Lenovo ThinkPads with per-model EC profiles, smart and
  manual curves, dual-fan support, tray and service modes. Direct EC access requires the
  separately installed PawnIO driver; unverified models run read-only.
Moniker: tpfanctrl3
Tags:
  - fan-control
  - thinkpad
  - lenovo
  - thermal
  - hardware
ReleaseNotesUrl: https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/releases/tag/3.1.0
ManifestType: defaultLocale
ManifestVersion: 1.10.0
```

`packaging/winget/TAHIRSIDDIKI98.TPFanCtrl3.installer.yaml`:

```yaml
PackageIdentifier: TAHIRSIDDIKI98.TPFanCtrl3
PackageVersion: 3.1.0
InstallerLocale: en-US
InstallerType: inno
Scope: machine
InstallModes:
  - interactive
  - silent
  - silentWithProgress
UpgradeBehavior: install
Installers:
  - Architecture: x64
    InstallerUrl: https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/releases/download/3.1.0/TPFanCtrl3-3.1.0-setup.exe
    InstallerSha256: <SHA256 of the signed x64 installer>
    InstallerSwitches:
      Silent: /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-
      SilentWithProgress: /SILENT /SUPPRESSMSGBOXES /NORESTART /SP-
  - Architecture: arm64
    InstallerUrl: https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/releases/download/3.1.0/TPFanCtrl3-3.1.0-setup-arm64.exe
    InstallerSha256: <SHA256 of the signed arm64 installer>
    InstallerSwitches:
      Silent: /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-
      SilentWithProgress: /SILENT /SUPPRESSMSGBOXES /NORESTART /SP-
ManifestType: installer
ManifestVersion: 1.10.0
```

Notes:

- Pin `ManifestVersion` to whatever `winget validate` accepts at submission time; 1.10.0 is
  the current schema family.
- Keep `Scope: machine` because the installer writes to `Program Files` and registers a
  service optionally.
- `UpgradeBehavior: install` preserves the user's `TPFanControl.ini` via the Inno
  `onlyifdoesntexist` flag.
- Uninstall is handled by Inno's ARP entry; no `UninstallerSwitches` needed.

## 3. Procedure (maintainer)

```powershell
winget install wingetcreate
wingetcreate new https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/releases/download/3.1.0/TPFanCtrl3-3.1.0-setup.exe `
                          https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/releases/download/3.1.0/TPFanCtrl3-3.1.0-setup-arm64.exe
winget validate .\manifests\t\TAHIRSIDDIKI98\TPFanCtrl3\3.1.0
winget install --manifest .\manifests\t\TAHIRSIDDIKI98\TPFanCtrl3\3.1.0
```

Then submit the PR (`wingetcreate submit` or by hand). Preconditions:

1. The GitHub release `3.1.0` exists and its assets are final (signed or explicitly unsigned).
2. The installers are the exact bytes whose hashes are in the manifest.
3. `winget install` works on a clean VM, then `winget uninstall` leaves no service or task.

## 4. Update routine for future releases

For every release after 3.1.0:

```powershell
wingetcreate update TAHIRSIDDIKI98.TPFanCtrl3 --version <new> `
  --urls <x64 setup url> <arm64 setup url> --submit
```

`wingetcreate` recomputes the SHA-256 values and opens the PR.

## 5. What can block acceptance

- An unsigned installer is accepted by the repository, but SmartScreen warnings make the
  first-run experience worse; sign before submitting if possible.
- A driver dependency cannot be expressible as a winget dependency for a GPL third-party
  driver in this repository; the app must remain usable without PawnIO (read-only/WMI) for
  the package to install cleanly. That is already the design.
- If a future build requires a reboot, `InstallerSwitches` must say so, or validation may
  fail on silent install.
