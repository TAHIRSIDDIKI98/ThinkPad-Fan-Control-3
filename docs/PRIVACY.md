# TPFanCtrl3 Privacy Statement

TPFanCtrl3 runs entirely on your computer. It has no account system, no analytics, no crash
reporting service, and no advertising. This page describes the only two things that ever leave
your machine, both of which you control.

## 1. Update check (optional, on by default)

When enabled (`CheckForUpdates=1` in `TPFanControl.ini`), the application may make one HTTPS
request to:

```
https://api.github.com/repos/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/releases/latest
```

What that request contains:

- the URL above;
- a `User-Agent` header of the form `TPFanCtrl3/<version>`;
- standard HTTPS/TLS negotiation data (IP address, TLS fingerprint) handled by Windows
  WinHTTP, exactly as any browser request would.

What it does **not** contain: no user name, no machine name, no hardware serial, no
`TPFanControl.ini` contents, no sensor readings, no logs, no identifiers or cookies. The
response is only used to compare version numbers and to show release notes.

Turning it off: set `CheckForUpdates=0` in `TPFanControl.ini`, or uncheck the option in the
application. With it off, the app makes no network requests at all. You can also simply block
the app in your firewall; nothing else depends on the network.

## 2. EC report (manual, never automatic)

The "Report my ThinkPad" action reads EC registers and writes a text file **on your disk**.
Nothing is uploaded. The file is only sent if *you* choose to open a GitHub issue and attach
it — GitHub's own privacy policy then applies to that issue.

The report includes: model name and id, SMBIOS product string, partially redacted SKU/serial
(first four characters kept), CPU name, BIOS/EC version strings, Windows build, PawnIO
version, EC port pair, register values, temperatures and fan RPM.

The report never includes: your Windows user name, machine name, file paths, IP address,
installed software, or any file contents other than the report itself. Review the file before
attaching it; you can delete any line you prefer not to publish.

## 3. Data stored locally

Everything the app knows lives in the folder next to `TPFanCtrl3.exe` (or in
`C:\Program Files\TPFanCtrl3` after an install):

- `TPFanControl.ini` — your settings;
- `TPFanControl.log` — event log;
- `TPFanControl_csv.txt` — telemetry CSV, only when logging is enabled;
- `TPFanCtrl3-ECREPORT-*.txt` — only when you create a report.

Delete those files at any time; nothing is mirrored elsewhere. Uninstalling removes the
program; the ini and logs are kept unless you remove them or run the uninstaller with
`-PurgeConfig`.

## 4. Third-party components

- **PawnIO** (optional, GPL-2.0) is a separately installed kernel driver that provides
  hardware access. It is not bundled and not downloaded by TPFanCtrl3; you install it
  yourself (for example `winget install namazso.PawnIO`). Its behaviour is governed by its own
  project.
- **GitHub** hosts releases and issues. Downloading a release or opening an issue is subject
  to GitHub's privacy policy.

## 5. Contact

Questions or corrections: open an issue at
<https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/issues>.
