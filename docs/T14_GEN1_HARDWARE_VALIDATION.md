# ThinkPad T14 Gen 1 — Real Hardware Validation & Safety Protocol

This checklist validates `TPFanCtrl3.exe` on a real **Windows 11 ThinkPad T14 Gen 1** without ever putting the laptop at thermal risk.

---

## 1. Know Your ThinkPad T14 Gen 1 Hardware

Run this PowerShell snippet first and record the output:

```powershell
Get-CimInstance Win32_ComputerSystemProduct | Select-Object Name, Version, SKUNumber
Get-CimInstance Win32_Processor | Select-Object Name
Get-CimInstance -Namespace root/wmi -ClassName MSAcpi_ThermalZoneTemperature -ErrorAction SilentlyContinue |
    Select-Object InstanceName, @{N='TempC';E={[math]::Round(($_.CurrentTemperature - 2732) / 10, 1)}}
```

Expected ThinkPad T14 Gen 1 variants:
| Variant | Model Prefix (`Name`/`SKU`) | Expected Auto-Detected Profile | Fans | EC Ports |
|---|---|---|---|---|
| **T14 Gen 1 (Intel 10th Gen)** | `20S0`, `20S1`, `20S2`, `20S3` | `t14-t14s-gen1-4-intel` | 1 blower (`maxSafeRpm1 = 6666`, measured 6593 RPM at `0x40`) | Type 1 (`0x1604/0x1600`) or Type 2 (`0x66/0x62`) |
| **T14 Gen 1 (AMD Ryzen 4000 PRO)** | `20UD`, `20UE` | `t14-t14s-gen1-6-amd` | 1 blower (`maxSafeRpm1 = 4800`) | Type 1 (`0x1604/0x1600`) or Type 2 (`0x66/0x62`) |

> **Critical Single-Fan Check**: Because T14 Gen 1 has **1 physical fan**, Fan 2 tachometer MUST display `SINGLE-FAN MODE`, `Fan 2 Manual Duty` slider MUST be disabled (`N/A`), and `fan2Rpm == 0` MUST NEVER trigger a false Fan Hardware Failure emergency.

---

## 2. Safety Rules During Real Hardware Testing

1. **Always start with BIOS mode or Dry-Run Sandbox first**, never jump straight to Manual Level `0` under CPU load.
2. **Never test Manual `0` for more than 15 seconds** under load, and confirm `ManModeExit` (default `78°C`) automatically kicks the fan back into Smart Mode if temperature rises.
3. **Always verify BIOS `0x80` handoff**: after closing `TPFanCtrl3.exe`, verify the ThinkPad BIOS resumes normal automatic fan control.

---

## 3. Test Stage A — Safe Launch & Debug Log Inspection (`-d`)

Copy `build\x64\Release\TPFanCtrl3.exe` to a clean temporary test directory (e.g. `C:\Temp\TPFanTest\`) and run:

```powershell
cd C:\Temp\TPFanTest
.\TPFanCtrl3.exe -d
```

Check `C:\Temp\TPFanTest\TPFanControl.log`:
- [ ] Logs `Detected SMBIOS='ThinkPad T14 Gen 1' ... -> Profile='t14-t14s-gen1-4-intel'` (or `t14-t14s-gen1-6-amd`).
- [ ] Logs which transport initialized:
  - If PawnIO is installed: `Initialized PawnIO runtime bind using module ...`
  - If HVCI is enabled and no PawnIO: `Using Tier 1 Native Windows WMI/ACPI transport.`
  - Never crashes or hangs if WMI returns 0 zones (note: `MSAcpi_ThermalZoneTemperature` often requires running PowerShell/TPFanCtrl3 **As Administrator** on Windows 11).

---

## 4. Test Stage B — Dry-Run Sandbox (Zero Hardware Risk)

In the Modern Console HUD -> **Tab 4 (`EC Diagnostics`)**:
1. Click `Sandbox: ON`.
   - Confirm physical EC received BIOS `0x80` (if Direct EC was active).
2. Click `Stress (100%)`.
   - [ ] CPU & GPU bars smoothly climb in the Sensor Heatmap Matrix with upward `▲` trend arrows and peak-hold ticks.
   - [ ] Fan 1 radial arc tachometer smoothly animates at 60fps and shifts to redline crimson above 85% RPM.
   - [ ] At `>= 75°C` (`iconLevels[1]`), **HLSL Glitch Shader** fires subtle periodic bursts (scanline band shift + RGB chromatic split + tiny digital slivers) without freezing, stretching, or turning black.
   - [ ] At `>= 78°C`, **Emergency Protocol Overlay** appears with flickering neon-red chamfered frame and auto-scrolling log text.
   - [ ] Try clicking behind the overlay -> confirm background buttons/sliders do NOT fire.
   - [ ] Press `Esc` or click `ACKNOWLEDGE` -> confirm overlay stays dismissed while temp remains high, and `! EMERGENCY` button appears in the top bar.
   - [ ] Click `! EMERGENCY` -> confirm overlay reopens.
   - [ ] Click `RESTORE BIOS (0x80)` -> confirm mode switches to `BIOS` and overlay dismisses.
3. Click `Idle (15%)` and wait for cool-down -> confirm glitch and emergency clear automatically.
4. Click `Fan Stall` -> confirm Emergency Protocol triggers `FAN / EC FAULT` (`STALLED AT 0 RPM`). Click `Fan Stall` again -> confirm recovery.
5. Click `EC Error` -> confirm Emergency Protocol triggers `EC TELEMETRY READ FAILURE`.
6. Click `Sandbox: OFF` -> confirm transport returns cleanly to real hardware.

---

## 5. Test Stage C — Real T14 Gen 1 Telemetry & Fan Control

### Tier 1: Native Windows WMI/ACPI (No Driver Required, HVCI/Core Isolation ON)
Run `TPFanCtrl3.exe -d` **As Administrator** (required by Windows 11 for `MSAcpi_ThermalZoneTemperature`):
- [ ] Verify real CPU/ACPI thermal zone temperatures appear in Sensor 1 (compare against Task Manager / HWiNFO / `Get-CimInstance` above).
- [ ] Toggle AC power cable (unplug -> wait 3s -> plug back in):
  - Confirm top bar switches `AC Auto` <-> `BAT Auto`.
  - Confirm thermal profile auto-switches `Balanced` <-> `Whisper`.
  - Confirm any custom sensor offset (e.g., `+2°` on `cpu`) and ignored sensors are preserved across the switch.

### Tier 2: Direct EC via PawnIO (Optional — Required for Direct 0x2F Fan Speed & 0x84/0x85 Real RPM)
If PawnIO (`https://pawnio.eu`) is installed on your T14 Gen 1:
1. Ensure `PawnIOLib.dll` and a compiled EC module (`LpcThinkpadEC.bin` or `LpcACPIEC.bin` or `LpcIO.bin`) are in `%ProgramFiles%\PawnIO\` or beside `TPFanCtrl3.exe`.
2. Run `TPFanCtrl3.exe -d` **As Administrator**.
3. Check `TPFanControl.log`:
   - [ ] Confirm `DynamicEcPortTransport` connects via PawnIO.
   - [ ] If primary port `0x1604/0x1600` times out on your T14 Gen 1 BIOS revision, confirm automatic failover to `0x66/0x62` occurs and logs `switching port pair to 0x0066/0x0062`.
   - [ ] Confirm `EC Diagnostics` tab displays real hex bytes for `0x78..0x7F` / `0xC0..0xC3` and real Fan 1 RPM from `0x84..0x85`.
   - [ ] **Check PawnIO Module Function Names**: If `TPFanControl.log` says `PawnIO module '...' rejected PIO status probe on EC port`, inspect the exact exported `ioctl_*` names of your installed PawnIO EC module (e.g., `ioctl_pio_read` / `ioctl_read_port` / `ioctl_ec_read`) and update `readCandidates` / `writeCandidates` in `src/hal/DynamicEcPortTransport.cpp` lines 142–143 accordingly!
4. Fan control smoke test (Manual mode):
   - [ ] Move Fan 1 slider to `L3` -> hear fan spin up, verify RPM climbs smoothly.
   - [ ] Move Fan 1 slider to `L7` -> hear full cooling speed, verify RPM near ~4200–4800 RPM.
   - [ ] Click `BIOS` -> verify EC `0x2F` returns to `0x80` and BIOS resumes quiet control.
   - [ ] Switch to `Smart 1` -> verify fan responds smoothly to real CPU load without rapid pulsing.
   - [ ] Close lid briefly -> verify `TPFanControl.log` records `Lid closed detected -> switching to BIOS Mode (0x80)` and restores Smart mode on lid open.
   - [ ] Exit via tray menu `End Program (Restore BIOS)` -> confirm EC `0x2F == 0x80` and zero orphaned processes in Task Manager.

---

## 6. Test Stage D — Session-0 Windows Service Verification

In an **Administrator PowerShell**:

```powershell
cd C:\Temp\TPFanTest
.\TPFanCtrl3.exe -i -q
Start-Service TPFanCtrl3
Get-Service TPFanCtrl3          # Must show Status = Running
Start-Sleep -Seconds 6
Stop-Service TPFanCtrl3
Get-Service TPFanCtrl3          # Must show Status = Stopped
.\TPFanCtrl3.exe -u -q
Get-Service TPFanCtrl3 -ErrorAction SilentlyContinue  # Must return nothing
```

Verify:
- [ ] No crash or hang in `Start-Service` / `Stop-Service`.
- [ ] Fan returns to BIOS `0x80` on service stop.
- [ ] Cleanly removed after `-u -q`.
