name: Bug report
description: Something behaves incorrectly (wrong fan level, crash, UI bug)
title: "[bug] "
labels: ["bug"]
body:
  - type: markdown
    attributes:
      value: |
        For a ThinkPad that is not in the verified table, use the **EC report** template instead —
        it collects the register data needed to tell a bug from an unconfirmed layout.

  - type: input
    id: version
    attributes:
      label: TPFanCtrl3 version
      description: Title bar, or the output of `TPFanCtrl3.exe --status`
      placeholder: 3.1.0
    validations:
      required: true

  - type: input
    id: hardware
    attributes:
      label: ThinkPad model, machine type, BIOS and Windows build
      placeholder: T14 Gen 1 (20S0S1MC00), N2XET46W 1.36, Windows 11 24H2 26100
    validations:
      required: true

  - type: textarea
    id: what
    attributes:
      label: What happened, and what did you expect?
      placeholder: |
        Mode: Smart 1 / Manual L3 / BIOS
        Commanded: 0x03
        Readback: 0x2F=0x03, tachometer 0 rpm after 3 cycles
    validations:
      required: true

  - type: textarea
    id: steps
    attributes:
      label: Steps to reproduce
      placeholder: |
        1. Launch as administrator
        2. Switch to Manual, set level 3
        3. ...
    validations:
      required: true

  - type: textarea
    id: logs
    attributes:
      label: Relevant TPFanControl.log lines
      description: Paste the lines around the failure, not the whole file.
      render: text

  - type: checkboxes
    id: checks
    attributes:
      label: Checks
      options:
        - label: I am on the latest release and it is not a duplicate of an existing issue.
          required: true
        - label: PawnIO is installed (or I have noted that the app is in read-only/WMI mode).
          required: true
