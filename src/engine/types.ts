export const APP_VERSION = '3.0.0';

export type ThinkPadSeries = 'X1' | 'T' | 'P' | 'Z' | 'L' | 'E';

export type CpuArchitecture =
  | 'IntelCore'
  | 'IntelCoreUltra'
  | 'AmdRyzen'
  | 'AmdRyzenAI'
  | 'SnapdragonX';

export type EcPortType = 'Type1_1604' | 'Type2_66' | 'WmiAcpiOnly';

export type ThermalProfileKind = 'Whisper' | 'Balanced' | 'Performance';

export enum FanMode {
  Bios = 1,
  Smart = 2,
  Manual = 3,
}

export enum TransportTier {
  Auto = 0,
  NativeWmiAcpi = 1,
  DirectEc = 2,
  VirtualDryRun = 3,
}

export type UiStyle = 'ModernDark' | 'ClassicDialog' | 'MiniHud';

export type TrayColor = 'Gray' | 'Blue' | 'Yellow' | 'Orange' | 'Red';

export interface SmartLevelPoint {
  tempC: number;
  fanLevel: number; // 0..7, 64 (MAX), 128 (0x80 BIOS)
  hystUp: number;
  hystDown: number;
}

export interface SensorOffset {
  offs: number;
  hystMin: number;
  hystMax: number;
}

export interface SensorReading {
  index: number; // 0..11
  ecAddr: number; // 0x78..0x7F, 0xC0..0xC3
  name: string;
  rawTempC: number;
  biasedTempC: number;
  peakTempC: number;
  trendDir: -1 | 0 | 1;
  appliedOffset: number;
  active: boolean;
  ignored: boolean;
}

export interface ThinkPadModelProfile {
  id: string;
  series: ThinkPadSeries;
  modelName: string;
  yearStart: number;
  yearEnd: number;
  generations: string;
  smbiosTokens: string[];
  cpuArch: CpuArchitecture;
  ecPortType: EcPortType;
  fanCount: number;
  independentDualFanControl: boolean;
  hasVaporChamber: boolean;
  maxSafeRpm1: number;
  maxSafeRpm2: number;
  defaultSensorNames: string[];
  defaultIgnoreSensors: string;
  whisperDba: number;
  balancedDba: number;
  perfDba: number;
  whisperCurve: SmartLevelPoint[];
  balancedCurve: SmartLevelPoint[];
  perfCurve: SmartLevelPoint[];
  fan2PerfCurve: SmartLevelPoint[];
  notes: string;
}

export interface EcMemoryMap {
  portType: EcPortType;
  cmdPort: number;
  dataPort: number;
  fallbackCmdPort: number;
  fallbackDataPort: number;
  fanSwitchReg: number;
  fanCtrlReg: number;
  fanSpeedLowReg: number;
  fanSpeedHighReg: number;
  tempBank0Start: number;
  tempBank0Count: number;
  tempBank1Start: number;
  tempBank1Count: number;
  btEdrOffset: number;
  btLegacyOffset: number;
  rpmGlitchThreshold: number;
  supportsDualFanSwitch: boolean;
  mapLabel: string;
}

export interface AppConfig {
  activeMode: number; // 0=passive, 1=bios, 2=smart, 3=manual
  manFanSpeed: number;
  manFanSpeed2: number;
  manualFansLinked: boolean;
  manModeExit: number;
  criticalTempC: number;
  stayOnTop: boolean;
  slimDialog: boolean;
  bluetoothEdr: boolean;
  processPriority: number;
  noBallons: boolean;
  cycleSeconds: number;
  noExtSensor: boolean;
  startMinimized: boolean;
  iconCycleSeconds: number;
  reIcCycleSeconds: number;
  showTempIcon: boolean;
  iconLevels: [number, number, number];
  fanBeep: [number, number];
  maxReadErrors: number;
  log2File: boolean;
  log2Csv: boolean;
  ignoreSensors: string;
  sensorNames: string[];
  sensorOffsets: SensorOffset[];
  showBiasedTemps: boolean;
  showAll: boolean;
  menuLabelSm1: string;
  menuLabelSm2: string;
  smartLevels1: SmartLevelPoint[];
  smartLevels2: SmartLevelPoint[];
  iconColorFan: boolean;
  lev64Norm: boolean;
  hotkeys: boolean;
  fahrenheit: boolean;
  useTwr: boolean;

  // TPFanCtrl3 extensions
  modelProfileId: string;
  dualFanIndependent: boolean;
  thermalProfile: ThermalProfileKind;
  transportPreference: TransportTier;
  uiStyle: UiStyle;
  autoPowerSwitch: boolean;
  acThermalProfile: ThermalProfileKind;
  batteryThermalProfile: ThermalProfileKind;
  fan1SensorSource: 'max' | 'cpu';
  fan2SensorSource: 'max' | 'gpu';
  fan2SmartLevels1: SmartLevelPoint[];
  fan2SmartLevels2: SmartLevelPoint[];
}

export type ValidationSeverity = 'Error' | 'Warning' | 'Info';

export interface ValidationIssue {
  severity: ValidationSeverity;
  code: string;
  field: string;
  message: string;
  suggestion: string;
}

export interface ValidationReport {
  valid: boolean;
  errorCount: number;
  warningCount: number;
  issues: ValidationIssue[];
}

export interface EcRawState {
  fan1Ctrl: number;
  fan2Ctrl: number;
  fan1Rpm: number;
  fan2Rpm: number;
  rpmValid: boolean;
  rawSensors: number[];
  valid: boolean;
}

export interface TelemetrySnapshot {
  currentMode: FanMode;
  previousMode: FanMode;
  smartProfileIndex: number; // 0 = SM1, 1 = SM2
  fan1Ctrl: number;
  fan2Ctrl: number;
  fan1Rpm: number;
  fan2Rpm: number;
  fan1PeakRpm: number;
  fan2PeakRpm: number;
  sensors: SensorReading[];
  maxTempC: number;
  fan1TargetTempC: number;
  fan2TargetTempC: number;
  iMaxTemp: number;
  lastSmartLevel1: number;
  lastSmartLevel2: number;
  trayColor: TrayColor;
  activeTransport: TransportTier;
  transportLabel: string;
  statusLine: string;
  lastActionLine: string;
  titleSummary: string;
  readErrorCount: number;
  isLidClosed: boolean;
  modeBeforeLidClose: FanMode;
  onAcPower: boolean;
  overheatAlert: boolean;
  emergencyActive: boolean;
  fanHardwareFailure: boolean;
  criticalThermalEvent: boolean;
  glitchActive: boolean;
  glitchIntensity: number;
  emergencyReason: string;
  emergencyLog: string[];
  sandboxActive: boolean;
  simCpuLoadPct: number;
  simGpuLoadPct: number;
  simAmbientC: number;
  lastSavedIniTime: string;
  bluetoothEnabled: boolean;
  manualSpeedInput: number;
  manualSpeedFan1: number;
  manualSpeedFan2: number;
  manualFansLinked: boolean;
  tempHistory: number[];
  fan1RpmHistory: number[];
  fan2RpmHistory: number[];
  logs: string[];
  csvRows: string[];
}

export function archToString(a: CpuArchitecture): string {
  switch (a) {
    case 'IntelCore':
      return 'Intel Core';
    case 'IntelCoreUltra':
      return 'Intel Core Ultra';
    case 'AmdRyzen':
      return 'AMD Ryzen';
    case 'AmdRyzenAI':
      return 'AMD Ryzen AI';
    case 'SnapdragonX':
      return 'Snapdragon X (ARM64)';
  }
}

export function ecPortToString(p: EcPortType): string {
  switch (p) {
    case 'Type1_1604':
      return 'EC Type1 (0x1604/0x1600)';
    case 'Type2_66':
      return 'EC Type2 (0x66/0x62)';
    case 'WmiAcpiOnly':
      return 'Native WMI/ACPI Only';
  }
}
