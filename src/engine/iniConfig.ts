import {
  APP_VERSION,
  archToString,
  ecPortToString,
  TransportTier,
  type AppConfig,
  type SmartLevelPoint,
  type ThinkPadModelProfile,
  type ValidationReport,
} from './types';

export const DEFAULT_INI_TEXT = `// TPFanControl.ini — TPFanCtrl3 (2020-2026 ThinkPad Edition)
Hotkeys=1
Active=2
ManFanSpeed=0
ManModeExit=78
StayOnTop=1
SlimDialog=0
BluetoothEDR=0
ProcessPriority=2
NoBallons=1
Cycle=5
NoExtSensor=0
StartMinimized=0
IconCycle=1
ShowTempIcon=1
IconLevels=65 75 80
FanBeep=0 0
MaxReadErrors=10
Log2File=0
Log2csv=0
IgnoreSensors=no5
SensorName5=no5
ShowBiasedTemps=1
ShowAll=0
MenuLabelSM1=Balanced/
Level=48 0 0 0
Level=56 1 0 3
Level=64 3 0 3
Level=74 5 0 3
Level=82 7 0 3
Level=91 128 0 0
MenuLabelSM2=Performance/
Level2=42 0 0 0
Level2=50 2 0 2
Level2=60 4 0 3
Level2=70 6 0 3
Level2=78 7 0 2
Level2=86 64 0 3
Level2=94 128 0 0
IconColorFan=1
Lev64Norm=1
// TPFanCtrl3 Extensions (ignored by legacy TPFanCtrl2)
ModelProfile=p1-gen7-9-ultra
ThermalProfile=Balanced
DualFanIndependent=1
ManFanSpeed2=0
ManualFansLinked=0
Fan1SensorSource=cpu
Fan2SensorSource=gpu
Fan2Level=44 0 0 0
Fan2Level=54 2 0 3
Fan2Level=64 4 0 3
Fan2Level=74 6 0 3
Fan2Level=82 7 0 2
Fan2Level=90 128 0 0
TransportMode=Auto
UiTheme=ModernDark
AutoPowerSwitch=1
AcThermalProfile=Balanced
BatteryThermalProfile=Whisper
CriticalTempC=95
UseTWR=0
`;

function parseIntList(s: string): number[] {
  return s
    .trim()
    .split(/\s+/)
    .map((tok) => Number.parseInt(tok, 10))
    .filter((n) => !Number.isNaN(n));
}

function parseLevelLine(val: string): SmartLevelPoint {
  const nums = parseIntList(val);
  return {
    tempC: nums[0] ?? 50,
    fanLevel: nums[1] ?? 0,
    hystUp: nums[2] ?? 0,
    hystDown: nums[3] ?? 0,
  };
}

function isValidFanLevel(lvl: number): boolean {
  return (lvl >= 0 && lvl <= 7) || lvl === 64 || lvl === 128;
}

function createEmptyConfig(): AppConfig {
  return {
    activeMode: 2,
    manFanSpeed: 0,
    manFanSpeed2: 0,
    manualFansLinked: true,
    manModeExit: 78,
    criticalTempC: 95,
    stayOnTop: true,
    slimDialog: false,
    bluetoothEdr: false,
    processPriority: 2,
    noBallons: true,
    cycleSeconds: 5,
    noExtSensor: false,
    startMinimized: false,
    iconCycleSeconds: 1,
    reIcCycleSeconds: 0,
    showTempIcon: true,
    iconLevels: [65, 75, 80],
    fanBeep: [0, 0],
    maxReadErrors: 10,
    log2File: false,
    log2Csv: false,
    ignoreSensors: 'no5',
    sensorNames: ['cpu', 'aps', 'crd', 'gpu', 'no5', 'x7d', 'bat', 'x7f', 'bus', 'pci', 'pwr', 'xc3'],
    sensorOffsets: Array.from({ length: 12 }, () => ({ offs: 0, hystMin: -1, hystMax: -1 })),
    showBiasedTemps: true,
    showAll: false,
    menuLabelSm1: 'Smart Mode 1',
    menuLabelSm2: 'Smart Mode 2',
    smartLevels1: [],
    smartLevels2: [],
    iconColorFan: true,
    lev64Norm: true,
    hotkeys: true,
    fahrenheit: false,
    useTwr: false,
    modelProfileId: 'p1-gen7-9-ultra',
    dualFanIndependent: false,
    thermalProfile: 'Balanced',
    transportPreference: TransportTier.Auto,
    uiStyle: 'ModernDark',
    autoPowerSwitch: true,
    acThermalProfile: 'Balanced',
    batteryThermalProfile: 'Whisper',
    fan1SensorSource: 'max',
    fan2SensorSource: 'gpu',
    fan2SmartLevels1: [],
    fan2SmartLevels2: [],
  };
}

export function createDefaultConfig(): AppConfig {
  return parseIniConfig(DEFAULT_INI_TEXT);
}

export function parseIniConfig(iniText: string): AppConfig {
  const cfg = createEmptyConfig();
  let explicitFahrenheit: boolean | null = null;
  let explicitCriticalTemp: number | null = null;

  for (const rawLine of iniText.split(/\r?\n/)) {
    const trimmed = rawLine.trim();
    if (!trimmed || trimmed.startsWith('/') || trimmed.startsWith('#') || trimmed.startsWith(';')) {
      continue;
    }
    const eqIdx = trimmed.indexOf('=');
    if (eqIdx === -1) continue;

    const keyLower = trimmed.slice(0, eqIdx).trim().toLowerCase();
    let val = trimmed.slice(eqIdx + 1);

    if (keyLower === 'menulabelsm1') {
      const slash = val.indexOf('/');
      const label = (slash !== -1 ? val.slice(0, slash) : val).trim();
      if (label) cfg.menuLabelSm1 = label;
      continue;
    }
    if (keyLower === 'menulabelsm2') {
      const slash = val.indexOf('/');
      const label = (slash !== -1 ? val.slice(0, slash) : val).trim();
      if (label) cfg.menuLabelSm2 = label;
      continue;
    }

    const commentIdx = val.indexOf('//');
    if (commentIdx !== -1) {
      val = val.slice(0, commentIdx);
    }
    val = val.trim();
    const valLower = val.toLowerCase();
    const safeInt = (fallback: number) => {
      const n = Number.parseInt(val, 10);
      return Number.isNaN(n) ? fallback : n;
    };

    if (keyLower === 'active') cfg.activeMode = safeInt(2);
    else if (keyLower === 'manfanspeed') cfg.manFanSpeed = Math.max(0, Math.min(255, safeInt(0)));
    else if (keyLower === 'manfanspeed2') cfg.manFanSpeed2 = Math.max(0, Math.min(255, safeInt(0)));
    else if (keyLower === 'manualfanslinked') cfg.manualFansLinked = safeInt(1) !== 0;
    else if (keyLower === 'manmodeexit') cfg.manModeExit = safeInt(78);
    else if (keyLower === 'criticaltempc') explicitCriticalTemp = safeInt(95);
    else if (keyLower === 'stayontop') cfg.stayOnTop = safeInt(1) !== 0;
    else if (keyLower === 'slimdialog') cfg.slimDialog = safeInt(0) !== 0;
    else if (keyLower === 'bluetoothedr') cfg.bluetoothEdr = safeInt(0) !== 0;
    else if (keyLower === 'processpriority') cfg.processPriority = Math.max(0, Math.min(5, safeInt(2)));
    else if (keyLower === 'noballons') cfg.noBallons = safeInt(1) !== 0;
    else if (keyLower === 'cycle') cfg.cycleSeconds = Math.max(1, Math.min(60, safeInt(5)));
    else if (keyLower === 'noextsensor') cfg.noExtSensor = safeInt(0) !== 0;
    else if (keyLower === 'startminimized') cfg.startMinimized = safeInt(0) !== 0;
    else if (keyLower === 'iconcycle') cfg.iconCycleSeconds = Math.max(1, Math.min(60, safeInt(1)));
    else if (keyLower === 'reiccycle') cfg.reIcCycleSeconds = Math.max(0, safeInt(0));
    else if (keyLower === 'showtempicon') cfg.showTempIcon = safeInt(1) !== 0;
    else if (keyLower === 'maxreaderrors') cfg.maxReadErrors = Math.max(1, safeInt(10));
    else if (keyLower === 'log2file') cfg.log2File = safeInt(0) !== 0;
    else if (keyLower === 'log2csv') cfg.log2Csv = safeInt(0) !== 0;
    else if (keyLower === 'showbiasedtemps') cfg.showBiasedTemps = safeInt(1) !== 0;
    else if (keyLower === 'showall') cfg.showAll = safeInt(0) !== 0;
    else if (keyLower === 'iconcolorfan') cfg.iconColorFan = safeInt(1) !== 0;
    else if (keyLower === 'lev64norm') cfg.lev64Norm = safeInt(1) !== 0;
    else if (keyLower === 'hotkeys') cfg.hotkeys = safeInt(1) !== 0;
    else if (keyLower === 'usetwr') cfg.useTwr = safeInt(0) !== 0;
    else if (keyLower === 'ignoresensors') cfg.ignoreSensors = valLower.replace(/\s+/g, '');
    else if (keyLower === 'iconlevels') {
      const nums = parseIntList(val);
      if (nums.length >= 3) cfg.iconLevels = [nums[0], nums[1], nums[2]];
    } else if (keyLower === 'fanbeep') {
      const nums = parseIntList(val);
      if (nums.length >= 2) cfg.fanBeep = [nums[0], nums[1]];
    } else if (keyLower === 'level') {
      if (parseIntList(val).length > 0) cfg.smartLevels1.push(parseLevelLine(val));
    } else if (keyLower === 'level2') {
      if (parseIntList(val).length > 0) cfg.smartLevels2.push(parseLevelLine(val));
    } else if (keyLower === 'fan2level') {
      if (parseIntList(val).length > 0) cfg.fan2SmartLevels1.push(parseLevelLine(val));
    } else if (keyLower === 'fan2level2') {
      if (parseIntList(val).length > 0) cfg.fan2SmartLevels2.push(parseLevelLine(val));
    } else if (keyLower.startsWith('sensorname')) {
      const idx = Number.parseInt(keyLower.slice(10), 10) - 1;
      if (!Number.isNaN(idx) && idx >= 0 && idx < 12 && val) {
        cfg.sensorNames[idx] = val.slice(0, 3);
      }
    } else if (keyLower.startsWith('sensoroffset')) {
      const idx = Number.parseInt(keyLower.slice(12), 10) - 1;
      const nums = parseIntList(val);
      if (!Number.isNaN(idx) && idx >= 0 && idx < 12 && nums.length > 0) {
        cfg.sensorOffsets[idx] = {
          offs: nums[0],
          hystMin: nums[1] ?? -1,
          hystMax: nums[2] ?? -1,
        };
      }
    } else if (keyLower === 'modelprofile' && val) {
      cfg.modelProfileId = val;
    } else if (keyLower === 'dualfanindependent') {
      cfg.dualFanIndependent = safeInt(0) !== 0;
    } else if (keyLower === 'fan1sensorsource' && (valLower === 'cpu' || valLower === 'max')) {
      cfg.fan1SensorSource = valLower;
    } else if (keyLower === 'fan2sensorsource' && (valLower === 'gpu' || valLower === 'max')) {
      cfg.fan2SensorSource = valLower;
    } else if (keyLower === 'thermalprofile') {
      cfg.thermalProfile =
        valLower === 'whisper' ? 'Whisper' : valLower === 'performance' ? 'Performance' : 'Balanced';
    } else if (keyLower === 'transportmode') {
      cfg.transportPreference =
        valLower === 'auto'
          ? TransportTier.Auto
          : valLower === 'directec'
            ? TransportTier.DirectEc
            : valLower === 'virtualdryrun'
              ? TransportTier.VirtualDryRun
              : TransportTier.NativeWmiAcpi;
    } else if (keyLower === 'uitheme') {
      cfg.uiStyle =
        valLower === 'classicdialog' ? 'ClassicDialog' : valLower === 'minihud' ? 'MiniHud' : 'ModernDark';
    } else if (keyLower === 'autopowerswitch') {
      cfg.autoPowerSwitch = safeInt(1) !== 0;
    } else if (keyLower === 'acthermalprofile') {
      cfg.acThermalProfile =
        valLower === 'whisper' ? 'Whisper' : valLower === 'performance' ? 'Performance' : 'Balanced';
    } else if (keyLower === 'batterythermalprofile') {
      cfg.batteryThermalProfile =
        valLower === 'balanced' ? 'Balanced' : valLower === 'performance' ? 'Performance' : 'Whisper';
    } else if (keyLower === 'fahrenheit') {
      explicitFahrenheit = safeInt(0) !== 0;
    }
  }

  if (cfg.smartLevels1.length === 0) {
    cfg.smartLevels1 = [
      { tempC: 50, fanLevel: 0, hystUp: 0, hystDown: 0 },
      { tempC: 60, fanLevel: 1, hystUp: 0, hystDown: 0 },
      { tempC: 70, fanLevel: 2, hystUp: 0, hystDown: 0 },
      { tempC: 80, fanLevel: 4, hystUp: 0, hystDown: 0 },
      { tempC: 90, fanLevel: 7, hystUp: 0, hystDown: 0 },
    ];
  }
  if (cfg.smartLevels2.length === 0) cfg.smartLevels2 = cfg.smartLevels1.map((p) => ({ ...p }));
  if (cfg.fan2SmartLevels1.length === 0) cfg.fan2SmartLevels1 = cfg.smartLevels1.map((p) => ({ ...p }));
  if (cfg.fan2SmartLevels2.length === 0) cfg.fan2SmartLevels2 = cfg.smartLevels2.map((p) => ({ ...p }));

  if (explicitFahrenheit !== null) {
    cfg.fahrenheit = explicitFahrenheit;
  } else if (cfg.smartLevels1[0].tempC >= 80) {
    cfg.fahrenheit = true;
  }

  if (explicitCriticalTemp !== null) {
    cfg.criticalTempC = explicitCriticalTemp;
  } else {
    cfg.criticalTempC = cfg.fahrenheit ? 203 : 95;
  }

  return cfg;
}

export function serializeIniConfig(cfg: AppConfig, model?: ThinkPadModelProfile): string {
  const lines: string[] = [];
  lines.push('// =====================================================================');
  lines.push(`// TPFanControl.ini — Exported by TPFanCtrl3 v${APP_VERSION}`);
  if (model) {
    lines.push(`// Target Hardware: ${model.modelName} (${archToString(model.cpuArch)})`);
    lines.push(
      `// Cooling Topology: ${model.fanCount} Fan(s)${model.hasVaporChamber ? ', Vapor Chamber' : ''}, ${ecPortToString(model.ecPortType)}`
    );
  }
  lines.push('// =====================================================================\n');

  lines.push(`Hotkeys=${cfg.hotkeys ? 1 : 0}`);
  lines.push(`Active=${cfg.activeMode}`);
  lines.push(`ManFanSpeed=${cfg.manFanSpeed}`);
  lines.push(`ManModeExit=${cfg.manModeExit}`);
  lines.push(`StayOnTop=${cfg.stayOnTop ? 1 : 0}`);
  lines.push(`SlimDialog=${cfg.slimDialog ? 1 : 0}`);
  lines.push(`BluetoothEDR=${cfg.bluetoothEdr ? 1 : 0}`);
  lines.push(`ProcessPriority=${cfg.processPriority}`);
  lines.push(`NoBallons=${cfg.noBallons ? 1 : 0}`);
  lines.push(`Cycle=${cfg.cycleSeconds}`);
  lines.push(`NoExtSensor=${cfg.noExtSensor ? 1 : 0}`);
  lines.push(`StartMinimized=${cfg.startMinimized ? 1 : 0}`);
  lines.push(`IconCycle=${cfg.iconCycleSeconds}`);
  if (cfg.reIcCycleSeconds > 0) lines.push(`ReIcCycle=${cfg.reIcCycleSeconds}`);
  lines.push(`ShowTempIcon=${cfg.showTempIcon ? 1 : 0}`);
  lines.push(`IconLevels=${cfg.iconLevels[0]} ${cfg.iconLevels[1]} ${cfg.iconLevels[2]}`);
  lines.push(`FanBeep=${cfg.fanBeep[0]} ${cfg.fanBeep[1]}`);
  lines.push(`MaxReadErrors=${cfg.maxReadErrors}`);
  lines.push(`Log2File=${cfg.log2File ? 1 : 0}`);
  lines.push(`Log2csv=${cfg.log2Csv ? 1 : 0}`);
  lines.push(`IgnoreSensors=${cfg.ignoreSensors}`);

  for (let i = 0; i < 12; i++) {
    lines.push(`SensorName${i + 1}=${cfg.sensorNames[i]}`);
  }
  for (let i = 0; i < 12; i++) {
    const off = cfg.sensorOffsets[i];
    if (off.offs !== 0 || off.hystMin !== -1 || off.hystMax !== -1) {
      lines.push(`SensorOffset${i + 1}=${off.offs} ${off.hystMin} ${off.hystMax}`);
    }
  }

  lines.push(`ShowBiasedTemps=${cfg.showBiasedTemps ? 1 : 0}`);
  lines.push(`ShowAll=${cfg.showAll ? 1 : 0}\n`);

  lines.push('// Smart Mode 1 (Fan 1 / Linked Primary Curve)');
  lines.push(`MenuLabelSM1=${cfg.menuLabelSm1}/`);
  for (const pt of cfg.smartLevels1) {
    lines.push(`Level=${pt.tempC} ${pt.fanLevel} ${pt.hystUp} ${pt.hystDown}`);
  }

  lines.push('\n// Smart Mode 2');
  lines.push(`MenuLabelSM2=${cfg.menuLabelSm2}/`);
  for (const pt of cfg.smartLevels2) {
    lines.push(`Level2=${pt.tempC} ${pt.fanLevel} ${pt.hystUp} ${pt.hystDown}`);
  }

  lines.push(`\nIconColorFan=${cfg.iconColorFan ? 1 : 0}`);
  lines.push(`Lev64Norm=${cfg.lev64Norm ? 1 : 0}\n`);

  lines.push('// TPFanCtrl3 Extended Keys (safely ignored by legacy TPFanCtrl2)');
  lines.push(`ModelProfile=${cfg.modelProfileId}`);
  lines.push(`ThermalProfile=${cfg.thermalProfile}`);
  lines.push(`DualFanIndependent=${cfg.dualFanIndependent ? 1 : 0}`);
  lines.push(`ManFanSpeed2=${cfg.manFanSpeed2}`);
  lines.push(`ManualFansLinked=${cfg.manualFansLinked ? 1 : 0}`);
  lines.push(`Fan1SensorSource=${cfg.fan1SensorSource}`);
  lines.push(`Fan2SensorSource=${cfg.fan2SensorSource}`);

  for (const pt of cfg.fan2SmartLevels1) {
    lines.push(`Fan2Level=${pt.tempC} ${pt.fanLevel} ${pt.hystUp} ${pt.hystDown}`);
  }
  for (const pt of cfg.fan2SmartLevels2) {
    lines.push(`Fan2Level2=${pt.tempC} ${pt.fanLevel} ${pt.hystUp} ${pt.hystDown}`);
  }

  const transportName =
    cfg.transportPreference === TransportTier.NativeWmiAcpi
      ? 'NativeWmiAcpi'
      : cfg.transportPreference === TransportTier.DirectEc
        ? 'DirectEc'
        : cfg.transportPreference === TransportTier.VirtualDryRun
          ? 'VirtualDryRun'
          : 'Auto';
  lines.push(`TransportMode=${transportName}`);
  lines.push(`UiTheme=${cfg.uiStyle}`);
  lines.push(`AutoPowerSwitch=${cfg.autoPowerSwitch ? 1 : 0}`);
  lines.push(`AcThermalProfile=${cfg.acThermalProfile}`);
  lines.push(`BatteryThermalProfile=${cfg.batteryThermalProfile}`);
  lines.push(`CriticalTempC=${cfg.criticalTempC}`);
  lines.push(`UseTWR=${cfg.useTwr ? 1 : 0}`);
  if (cfg.fahrenheit) lines.push('Fahrenheit=1');

  return lines.join('\n') + '\n';
}

function validateCurve(
  curve: SmartLevelPoint[],
  curveName: string,
  lev64Norm: boolean,
  fahrenheit: boolean,
  report: ValidationReport
) {
  if (curve.length === 0) {
    report.issues.push({
      severity: 'Error',
      code: 'CURVE_EMPTY',
      field: curveName,
      message: `${curveName} has no temperature breakpoints.`,
      suggestion: 'Add at least two Level= steps (e.g. off threshold and cooling ramp).',
    });
    report.errorCount++;
    return;
  }

  let prevTemp = -999;
  let hasZeroOff = false;
  let hasBiosFallback = false;

  curve.forEach((pt, i) => {
    if (pt.fanLevel === 0) hasZeroOff = true;
    if (pt.fanLevel === 128) hasBiosFallback = true;

    if (!isValidFanLevel(pt.fanLevel)) {
      report.issues.push({
        severity: 'Error',
        code: 'INVALID_FAN_LEVEL',
        field: curveName,
        message: `${curveName} step ${i + 1} uses unsupported fan level ${pt.fanLevel}.`,
        suggestion: 'Use standard EC levels 0-7, 64 (full/emergency), or 128 (0x80 BIOS control).',
      });
      report.errorCount++;
    }

    if (pt.tempC <= prevTemp) {
      report.issues.push({
        severity: 'Error',
        code: 'NON_MONOTONIC_TEMP',
        field: curveName,
        message: `${curveName} temperatures must strictly increase (step ${i + 1} is ${pt.tempC}).`,
        suggestion: 'Sort all Level= entries in ascending temperature order.',
      });
      report.errorCount++;
    }
    prevTemp = pt.tempC;

    if (pt.fanLevel === 64 && !lev64Norm) {
      report.issues.push({
        severity: 'Warning',
        code: 'LEV64_PULSING_RISK',
        field: 'Lev64Norm',
        message: `${curveName} uses Level 64 while Lev64Norm=0, which can cause rapid fan pulsing.`,
        suggestion: 'Set Lev64Norm=1 so Level 64 uses hysteresis down to the previous step.',
      });
      report.warningCount++;
    }

    if (pt.hystUp < 0 || pt.hystDown < 0) {
      report.issues.push({
        severity: 'Error',
        code: 'NEGATIVE_HYSTERESIS',
        field: curveName,
        message: `${curveName} step ${i + 1} has negative hysteresis.`,
        suggestion: 'Set hystUp and hystDown to non-negative integers (>= 0).',
      });
      report.errorCount++;
    }
  });

  if (!hasZeroOff) {
    report.issues.push({
      severity: 'Warning',
      code: 'NO_FAN_OFF_STEP',
      field: curveName,
      message: `${curveName} has no Level 0 (fan off) threshold; fan will never stop at idle.`,
      suggestion: `Consider starting with Level=${fahrenheit ? 118 : 48} 0 0 0.`,
    });
    report.warningCount++;
  }

  if (!hasBiosFallback) {
    report.issues.push({
      severity: 'Warning',
      code: 'NO_BIOS_FALLBACK_STEP',
      field: curveName,
      message: `${curveName} has no Level 128 (0x80 BIOS handoff) emergency threshold.`,
      suggestion: 'Add a high-temp step (e.g. 92C -> 128) so EC firmware resumes control under extreme load.',
    });
    report.warningCount++;
  }
}

export function validateIniConfig(config: AppConfig, model?: ThinkPadModelProfile): ValidationReport {
  const report: ValidationReport = {
    valid: true,
    errorCount: 0,
    warningCount: 0,
    issues: [],
  };

  if (config.cycleSeconds < 1 || config.cycleSeconds > 60) {
    report.issues.push({
      severity: 'Error',
      code: 'CYCLE_OUT_OF_RANGE',
      field: 'Cycle',
      message: `Polling Cycle=${config.cycleSeconds} must be between 1 and 60 seconds.`,
      suggestion: 'Set Cycle=2 to Cycle=5 for responsive thermal control.',
    });
    report.errorCount++;
  }

  if (config.activeMode < 0 || config.activeMode > 3) {
    report.issues.push({
      severity: 'Error',
      code: 'ACTIVE_MODE_INVALID',
      field: 'Active',
      message: `Active=${config.activeMode} is outside valid range 0..3.`,
      suggestion: 'Use Active=2 for Smart Mode startup or Active=1 for BIOS monitoring.',
    });
    report.errorCount++;
  }

  const manExitLimitMax = config.fahrenheit ? 210 : 98;
  const manExitLimitMin = config.fahrenheit ? 105 : 40;
  if (config.manModeExit < manExitLimitMin || config.manModeExit > manExitLimitMax) {
    report.issues.push({
      severity: 'Warning',
      code: 'MAN_EXIT_BOUNDS',
      field: 'ManModeExit',
      message: `ManModeExit=${config.manModeExit} is unusually low or dangerously high.`,
      suggestion: 'Recommended safety range is 75-90 C (167-194 F).',
    });
    report.warningCount++;
  }

  const critLimitMin = config.fahrenheit ? 167 : 75;
  const critLimitMax = config.fahrenheit ? 221 : 105;
  if (config.criticalTempC < critLimitMin || config.criticalTempC > critLimitMax) {
    report.issues.push({
      severity: 'Warning',
      code: 'CRITICAL_TEMP_BOUNDS',
      field: 'CriticalTempC',
      message: `CriticalTempC=${config.criticalTempC} is outside recommended safety range.`,
      suggestion: 'Recommended Emergency Protocol threshold is 92-100 C (default 95 C / 203 F).',
    });
    report.warningCount++;
  }

  const ignoredLower = config.ignoreSensors.toLowerCase();
  if (ignoredLower.includes('cpu') || ignoredLower.includes('gpu')) {
    report.issues.push({
      severity: 'Warning',
      code: 'CRITICAL_SENSOR_IGNORED',
      field: 'IgnoreSensors',
      message: 'Critical primary sensor (cpu or gpu) is listed in IgnoreSensors.',
      suggestion: 'Remove cpu and gpu from IgnoreSensors so thermal ramps respond accurately.',
    });
    report.warningCount++;
  }

  if (!(config.iconLevels[0] < config.iconLevels[1] && config.iconLevels[1] < config.iconLevels[2])) {
    report.issues.push({
      severity: 'Warning',
      code: 'ICON_LEVELS_ORDER',
      field: 'IconLevels',
      message: 'IconLevels should increase strictly (Yellow < Orange < Red).',
      suggestion: 'Example: IconLevels=65 75 80 (or 149 167 176 in Fahrenheit).',
    });
    report.warningCount++;
  }

  validateCurve(config.smartLevels1, 'Smart Mode 1 (Fan 1)', config.lev64Norm, config.fahrenheit, report);
  validateCurve(config.smartLevels2, 'Smart Mode 2', config.lev64Norm, config.fahrenheit, report);
  if (config.dualFanIndependent) {
    validateCurve(config.fan2SmartLevels1, 'Fan 2 Smart Curve', config.lev64Norm, config.fahrenheit, report);
  }

  if (model) {
    if (config.dualFanIndependent && !model.independentDualFanControl) {
      report.issues.push({
        severity: 'Warning',
        code: 'UNIFIED_EC_HARDWARE',
        field: 'DualFanIndependent',
        message: `${model.modelName} uses unified EC fan control; Fan 2 cannot spin at a separate duty cycle.`,
        suggestion: 'Keep DualFanIndependent=0 or select a P1 / P16 / X1 Extreme / Z16 workstation profile.',
      });
      report.warningCount++;
    }
    if (model.cpuArch === 'SnapdragonX' && config.transportPreference === TransportTier.DirectEc) {
      report.issues.push({
        severity: 'Warning',
        code: 'ARM64_NO_X86_EC_IO',
        field: 'TransportMode',
        message: 'Snapdragon X (ARM64) laptops do not expose x86 EC ports (0x62/0x66 or 0x1600/0x1604).',
        suggestion: 'Switch TransportMode=NativeWmiAcpi for HVCI-safe ARM64 operation.',
      });
      report.warningCount++;
    }
  }

  report.valid = report.errorCount === 0;
  if (report.issues.length === 0) {
    report.issues.push({
      severity: 'Info',
      code: 'CONFIG_VALID',
      field: 'All',
      message: `Configuration passed all safety and schema checks (${config.fahrenheit ? 'Fahrenheit' : 'Celsius'} mode).`,
      suggestion: 'Ready to deploy as TPFanControl.ini.',
    });
  }

  return report;
}

export function convertTemperatureUnit(config: AppConfig, toFahrenheit: boolean): AppConfig {
  if (config.fahrenheit === toFahrenheit) return config;

  const convTemp = (t: number) =>
    toFahrenheit ? Math.round((t * 9) / 5 + 32) : Math.round(((t - 32) * 5) / 9);
  const convDelta = (d: number) => {
    if (d <= 0) return 0;
    return toFahrenheit ? Math.max(1, Math.round((d * 9) / 5)) : Math.max(0, Math.round((d * 5) / 9));
  };
  const convCurve = (curve: SmartLevelPoint[]) =>
    curve.map((pt) => ({
      ...pt,
      tempC: convTemp(pt.tempC),
      hystUp: convDelta(pt.hystUp),
      hystDown: convDelta(pt.hystDown),
    }));

  return {
    ...config,
    manModeExit: convTemp(config.manModeExit),
    criticalTempC: convTemp(config.criticalTempC),
    iconLevels: [
      convTemp(config.iconLevels[0]),
      convTemp(config.iconLevels[1]),
      convTemp(config.iconLevels[2]),
    ],
    smartLevels1: convCurve(config.smartLevels1),
    smartLevels2: convCurve(config.smartLevels2),
    fan2SmartLevels1: convCurve(config.fan2SmartLevels1),
    fan2SmartLevels2: convCurve(config.fan2SmartLevels2),
    fahrenheit: toFahrenheit,
  };
}
