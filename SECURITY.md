# Security Policy

## Supported versions

| Version | Supported |
| :--- | :--- |
| 3.1.x | ✅ current release |
| ≤ 3.0.0-rc1 | ❌ pre-release, no fixes |

## Reporting a vulnerability

**Do not open a public issue.** Use GitHub's private advisory flow:

**https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/security/advisories/new**

Include the version, the ThinkPad model, reproduction steps, and what an attacker gains. If the
report involves EC writes, say whether the machine was physically damaged or reached an unsafe
temperature — that changes the priority.

Expected response: acknowledgement within 72 hours, triage within 7 days, and a coordinated
disclosure date once a fix is available.

## In scope

- Any path that writes an EC fan value outside the allowlist (`0..7`, `64`, `128`).
- A way to make the watchdog fail to restore BIOS control (`0x80`) after a crash, hang, sleep or
  logoff.
- Bypassing the CPU sensor validity gate or the unverified-model read-only gate.
- Privilege escalation through the named-pipe IPC (`--status`, `--set-mode`, `--set-level`,
  `--set-profile`, `--quiet-timer`) or the Session-0 service.
- Tampering with the release check: accepting a release without a valid SHA-256, or installing
  anything without explicit user action.
- Leaking user data through logs, EC reports, crash output or the update request.

## Out of scope

- SmartScreen warnings on unsigned binaries — see [docs/CODE_SIGNING_POLICY.md](docs/CODE_SIGNING_POLICY.md).
- Physical access attacks that already require administrator rights on the machine.
- Vulnerabilities in PawnIO or in Windows. Report those upstream
  ([PawnIO](https://github.com/namazso/PawnIO), [MSRC](https://msrc.microsoft.com/)).
- Third-party tools that fight over the EC (FanControl, NoteBook FanControl, Lenovo Vantage). The
  app detects and warns about these; it does not defend against them.

## Safe testing

Hardware tests are expected to be reversible: use manual levels `L0..L7`, never leave a machine
unattended at `64`, and confirm `0x2F=0x80` before closing the lid. If you are testing on a
laptop you cannot afford to lose, use the browser simulator or `VirtualEcTransport` instead.
