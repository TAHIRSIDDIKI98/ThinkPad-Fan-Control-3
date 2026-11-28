import type { EcMemoryMap, ThinkPadModelProfile } from './types';

export const DISCRETE_FAN_STOPS = [0, 1, 2, 3, 4, 5, 6, 7, 64, 128] as const;

export function decodeTachometerRpm(
  lowByte: number,
  highByte: number,
  lastValidRpm: number,
  glitchThreshold = 0x3fff
): number {
  const rpm = ((highByte & 0xff) << 8) | (lowByte & 0xff);
  if (rpm === 0xffff || rpm > glitchThreshold) {
    return Math.max(0, lastValidRpm);
  }
  return rpm;
}

export function snapToDiscreteFanStop(rawLevel: number): number {
  if (rawLevel >= 96) return 128;
  if (rawLevel >= 32) return 64;
  return Math.max(0, Math.min(7, Math.round(rawLevel)));
}

export function sliderIndexFromLevel(level: number): number {
  const snapped = snapToDiscreteFanStop(level);
  const idx = DISCRETE_FAN_STOPS.indexOf(snapped as (typeof DISCRETE_FAN_STOPS)[number]);
  return idx >= 0 ? idx : 0;
}

export function stepDiscreteFanStop(currentLevel: number, delta: number): number {
  const idx = sliderIndexFromLevel(currentLevel);
  const nextIdx = Math.max(0, Math.min(DISCRETE_FAN_STOPS.length - 1, idx + delta));
  return DISCRETE_FAN_STOPS[nextIdx];
}

export function formatFanStopLabel(level: number): string {
  if (level === 128) return 'BIOS';
  if (level === 64) return 'MAX64';
  return `L${Math.max(0, Math.min(7, level))}`;
}

export function getMemoryMapForProfile(profile: ThinkPadModelProfile): EcMemoryMap {
  let cmdPort = 0x1604;
  let dataPort = 0x1600;
  let fallbackCmdPort = 0x66;
  let fallbackDataPort = 0x62;
  let mapLabel = 'ThinkPad EC Type1 (0x1604/0x1600)';

  if (profile.ecPortType === 'Type2_66') {
    cmdPort = 0x66;
    dataPort = 0x62;
    fallbackCmdPort = 0x1604;
    fallbackDataPort = 0x1600;
    mapLabel = 'ThinkPad EC Type2 (0x66/0x62)';
  } else if (profile.ecPortType === 'WmiAcpiOnly') {
    cmdPort = 0;
    dataPort = 0;
    fallbackCmdPort = 0;
    fallbackDataPort = 0;
    mapLabel = 'Native WMI/ACPI Thermal Zones (ARM64/Locked)';
  }

  switch (profile.series) {
    case 'X1':
      mapLabel += ' · X1 Ultra-Thin Dual/Unified';
      break;
    case 'P':
      mapLabel += profile.independentDualFanControl
        ? ' · P-Series Dual-Fan Workstation (0x31 Split)'
        : ' · P-Series Workstation';
      break;
    case 'T':
      mapLabel += ' · T-Series Enterprise';
      break;
    case 'Z':
      mapLabel += ' · Z-Series Ryzen/Dual-Fan';
      break;
    case 'L':
      mapLabel += ' · L-Series Enterprise';
      break;
    case 'E':
      mapLabel += ' · E-Series SMB';
      break;
  }

  return {
    portType: profile.ecPortType,
    cmdPort,
    dataPort,
    fallbackCmdPort,
    fallbackDataPort,
    fanSwitchReg: 0x31,
    fanCtrlReg: 0x2f,
    fanSpeedLowReg: 0x84,
    fanSpeedHighReg: 0x85,
    tempBank0Start: 0x78,
    tempBank0Count: 8,
    tempBank1Start: 0xc0,
    tempBank1Count: 4,
    btEdrOffset: 58,
    btLegacyOffset: 59,
    rpmGlitchThreshold: 0x3fff,
    supportsDualFanSwitch: profile.fanCount >= 2,
    mapLabel,
  };
}
