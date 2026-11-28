import { formatFanStopLabel } from './ecMemoryMap';
import { switchThermalProfile } from './modelDatabase';
import {
  FanMode,
  type AppConfig,
  type SmartLevelPoint,
  type TelemetrySnapshot,
  type ThinkPadModelProfile,
  type TrayColor,
} from './types';
import { VirtualEcTransport } from './virtualEcTransport';

const SENSOR_ADDRESSES = [0x78, 0x79, 0x7a, 0x7b, 0x7c, 0x7d, 0x7e, 0x7f, 0xc0, 0xc1, 0xc2, 0xc3];

function isIgnoredSensor(ignoreCsv: string, sensorName: string): boolean {
  if (!sensorName || !ignoreCsv) return false;
  const paddedList = `|${ignoreCsv.toLowerCase().replace(/,/g, '|')}|`;
  const needle = `|${sensorName.toLowerCase()}|`;
  return paddedList.includes(needle);
}

function formatHexByte(v: number): string {
  return `0x${(v & 0xff).toString(16).padStart(2, '0')}`;
}

export const TELEMETRY_LOG_HISTORY_LIMIT = 100;

/**
 * Fixed-capacity circular buffer providing O(1) insertion and slot reuse
 * without Array.prototype.shift() shifts or unbounded heap growth.
 */
export class TelemetryLogRingBuffer {
  readonly capacity: number;
  private readonly slots: (string | undefined)[];
  private writeIndex = 0;
  private count = 0;

  constructor(capacity = TELEMETRY_LOG_HISTORY_LIMIT) {
    if (!Number.isInteger(capacity) || capacity <= 0) {
      throw new RangeError(`TelemetryLogRingBuffer capacity must be a positive integer (got ${capacity})`);
    }
    this.capacity = capacity;
    this.slots = new Array<string | undefined>(capacity);
  }

  get size(): number {
    return this.count;
  }

  push(entry: string): void {
    this.slots[this.writeIndex] = entry;
    this.writeIndex = (this.writeIndex + 1) % this.capacity;
    if (this.count < this.capacity) {
      this.count++;
    }
  }

  clear(): void {
    this.slots.fill(undefined);
    this.writeIndex = 0;
    this.count = 0;
  }

  toArray(): string[] {
    if (this.count === 0) return [];
    const out = new Array<string>(this.count);
    const start = this.count < this.capacity ? 0 : this.writeIndex;
    for (let i = 0; i < this.count; i++) {
      out[i] = this.slots[(start + i) % this.capacity] as string;
    }
    return out;
  }
}

export class SmartCurveEngine {
  private config: AppConfig;
  private transport: VirtualEcTransport;
  private snapshot: TelemetrySnapshot;
  private fanCount = 2;
  private prevSensorTemps = new Array<number>(12).fill(0);
  private fanStallCycles = 0;
  private wasEmergencyActive = false;
  private hasPowerState = false;
  private readonly logBuffer = new TelemetryLogRingBuffer(TELEMETRY_LOG_HISTORY_LIMIT);
  private logsDirty = false;

  constructor(config: AppConfig, transport: VirtualEcTransport, fanCount = 2) {
    this.config = config;
    this.transport = transport;
    this.fanCount = Math.max(1, Math.min(2, fanCount));

    const initialMode =
      config.activeMode === 3 ? FanMode.Manual : config.activeMode === 2 ? FanMode.Smart : FanMode.Bios;
    const man1 = Math.max(0, Math.min(255, config.manFanSpeed));
    const man2 = config.manualFansLinked ? man1 : Math.max(0, Math.min(255, config.manFanSpeed2));

    this.snapshot = {
      currentMode: initialMode,
      previousMode: initialMode,
      smartProfileIndex: 0,
      fan1Ctrl: 0x80,
      fan2Ctrl: 0x80,
      fan1Rpm: 0,
      fan2Rpm: 0,
      fan1PeakRpm: 0,
      fan2PeakRpm: 0,
      sensors: Array.from({ length: 12 }, (_, i) => ({
        index: i,
        ecAddr: SENSOR_ADDRESSES[i],
        name: config.sensorNames[i] ?? `s${i + 1}`,
        rawTempC: 0,
        biasedTempC: 0,
        peakTempC: 0,
        trendDir: 0,
        appliedOffset: 0,
        active: false,
        ignored: false,
      })),
      maxTempC: 0,
      fan1TargetTempC: 0,
      fan2TargetTempC: 0,
      iMaxTemp: 0,
      lastSmartLevel1: -1,
      lastSmartLevel2: -1,
      trayColor: 'Blue',
      activeTransport: transport.getTier(),
      transportLabel: transport.getName(),
      statusLine: '',
      lastActionLine: '',
      titleSummary: '',
      readErrorCount: 0,
      isLidClosed: false,
      modeBeforeLidClose: FanMode.Smart,
      onAcPower: true,
      overheatAlert: false,
      emergencyActive: false,
      fanHardwareFailure: false,
      criticalThermalEvent: false,
      glitchActive: false,
      glitchIntensity: 0,
      emergencyReason: '',
      emergencyLog: [],
      sandboxActive: true,
      simCpuLoadPct: 28,
      simGpuLoadPct: 12,
      simAmbientC: 24,
      lastSavedIniTime: '',
      bluetoothEnabled: true,
      manualSpeedInput: man1,
      manualSpeedFan1: man1,
      manualSpeedFan2: man2,
      manualFansLinked: config.manualFansLinked,
      tempHistory: [],
      fan1RpmHistory: [],
      fan2RpmHistory: [],
      logs: [],
      csvRows: [],
    };
  }

  getConfig(): AppConfig {
    return this.config;
  }

  getSnapshot(): TelemetrySnapshot {
    if (this.logsDirty) {
      this.snapshot.logs = this.logBuffer.toArray();
      this.logsDirty = false;
    }
    return {
      ...this.snapshot,
      sensors: this.snapshot.sensors.map((s) => ({ ...s })),
      tempHistory: [...this.snapshot.tempHistory],
      fan1RpmHistory: [...this.snapshot.fan1RpmHistory],
      fan2RpmHistory: [...this.snapshot.fan2RpmHistory],
      logs: [...this.snapshot.logs],
      csvRows: [...this.snapshot.csvRows],
      emergencyLog: [...this.snapshot.emergencyLog],
    };
  }

  updateConfig(config: AppConfig): void {
    this.config = config;
    this.snapshot.lastSmartLevel1 = -1;
    this.snapshot.lastSmartLevel2 = -1;
    this.snapshot.manualSpeedFan1 = Math.max(0, Math.min(255, config.manFanSpeed));
    this.snapshot.manualSpeedFan2 = config.manualFansLinked
      ? this.snapshot.manualSpeedFan1
      : Math.max(0, Math.min(255, config.manFanSpeed2));
    this.snapshot.manualSpeedInput = this.snapshot.manualSpeedFan1;
    this.snapshot.manualFansLinked = config.manualFansLinked;
    for (let i = 0; i < 12; i++) {
      this.snapshot.sensors[i].name = config.sensorNames[i];
    }
  }

  setMode(mode: FanMode): void {
    this.snapshot.currentMode = mode;
    this.snapshot.lastSmartLevel1 = -1;
    this.snapshot.lastSmartLevel2 = -1;
  }

  setSmartProfile(index: number): void {
    const clamped = index === 1 ? 1 : 0;
    if (this.snapshot.smartProfileIndex !== clamped) {
      this.snapshot.smartProfileIndex = clamped;
      this.snapshot.lastSmartLevel1 = -1;
      this.snapshot.lastSmartLevel2 = -1;
      this.appendLog(
        '',
        `Activation of Fan Control Profile '${clamped === 0 ? this.config.menuLabelSm1 : this.config.menuLabelSm2}'`
      );
    }
    this.snapshot.currentMode = FanMode.Smart;
  }

  setFanManualLevel(fanIndex: number, level: number): void {
    const clamped = Math.max(0, Math.min(255, level));
    if (this.snapshot.manualFansLinked || fanIndex === 0) {
      this.snapshot.manualSpeedFan1 = clamped;
      this.snapshot.manualSpeedInput = clamped;
      this.config.manFanSpeed = clamped;
      if (this.snapshot.manualFansLinked) {
        this.snapshot.manualSpeedFan2 = clamped;
        this.config.manFanSpeed2 = clamped;
      }
    } else {
      this.snapshot.manualSpeedFan2 = clamped;
      this.config.manFanSpeed2 = clamped;
    }
  }

  setManualFansLinked(linked: boolean): void {
    this.snapshot.manualFansLinked = linked;
    this.config.manualFansLinked = linked;
    if (linked) {
      this.snapshot.manualSpeedFan2 = this.snapshot.manualSpeedFan1;
      this.config.manFanSpeed2 = this.snapshot.manualSpeedFan1;
    }
  }

  toggleIgnoreSensor(sensorName: string): string {
    const target = sensorName.trim().toLowerCase();
    if (!target) return this.config.ignoreSensors;
    const tokens: string[] = [];
    let removed = false;
    for (const raw of this.config.ignoreSensors.split(',')) {
      const clean = raw.replace(/\s+/g, '').toLowerCase();
      if (!clean) continue;
      if (clean === target) {
        removed = true;
        continue;
      }
      tokens.push(clean);
    }
    if (!removed) tokens.push(target);
    this.config.ignoreSensors = tokens.join(',');
    this.appendLog(
      '',
      `Sensor '${target}' ${removed ? 'restored to thermal max' : 'ignored in IgnoreSensors'}`
    );
    return this.config.ignoreSensors;
  }

  adjustSensorOffset(sensorIndex: number, delta: number): void {
    if (sensorIndex < 0 || sensorIndex >= 12) return;
    const off = this.config.sensorOffsets[sensorIndex];
    off.offs = Math.max(-15, Math.min(15, off.offs + delta));
    this.snapshot.sensors[sensorIndex].appliedOffset = off.offs;
    this.appendLog('', `Sensor ${this.config.sensorNames[sensorIndex]} offset -> ${off.offs} C`);
  }

  resetPeaks(): void {
    this.snapshot.fan1PeakRpm = this.snapshot.fan1Rpm;
    this.snapshot.fan2PeakRpm = this.snapshot.fan2Rpm;
    for (const s of this.snapshot.sensors) {
      s.peakTempC = s.active ? s.biasedTempC : 0;
    }
    this.appendLog('', 'Session thermal & RPM peak-hold counters reset.');
  }

  setFanCount(fanCount: number): void {
    this.fanCount = Math.max(1, Math.min(2, fanCount));
  }

  setPowerSource(onAcPower: boolean, model: ThinkPadModelProfile): AppConfig | null {
    this.fanCount = Math.max(1, Math.min(2, model.fanCount));
    const changed = !this.hasPowerState || this.snapshot.onAcPower !== onAcPower;
    this.hasPowerState = true;
    this.snapshot.onAcPower = onAcPower;
    if (!changed || !this.config.autoPowerSwitch) return null;

    const targetProf = onAcPower ? this.config.acThermalProfile : this.config.batteryThermalProfile;
    if (this.config.thermalProfile === targetProf) return null;

    this.config = switchThermalProfile(this.config, model, targetProf);
    this.snapshot.lastSmartLevel1 = -1;
    this.snapshot.lastSmartLevel2 = -1;
    this.appendLog(
      '',
      `Power source -> ${onAcPower ? 'AC Mains' : 'Battery'} · Switched profile to ${targetProf}`
    );
    return this.config;
  }

  setSandboxWorkloadState(cpuPct: number, gpuPct: number, ambientC: number): void {
    this.snapshot.simCpuLoadPct = Math.max(0, Math.min(100, cpuPct));
    this.snapshot.simGpuLoadPct = Math.max(0, Math.min(100, gpuPct));
    this.snapshot.simAmbientC = Math.max(15, Math.min(40, ambientC));
    this.transport.setWorkload(
      this.snapshot.simCpuLoadPct,
      this.snapshot.simGpuLoadPct,
      this.snapshot.simAmbientC
    );
  }

  onLidStateChanged(closed: boolean): void {
    if (closed && !this.snapshot.isLidClosed) {
      this.snapshot.isLidClosed = true;
      this.snapshot.modeBeforeLidClose = this.snapshot.currentMode;
      this.snapshot.currentMode = FanMode.Bios;
      this.appendLog('', 'Lid closed detected -> switching to BIOS Mode (0x80).');
      this.writeFanCommand('Lid close', 0, 0x80, '');
      if (this.fanCount >= 2 && (this.config.dualFanIndependent || !this.snapshot.manualFansLinked)) {
        this.writeFanCommand('Lid close', 1, 0x80, '');
      }
    } else if (!closed && this.snapshot.isLidClosed) {
      this.snapshot.isLidClosed = false;
      this.snapshot.currentMode = this.snapshot.modeBeforeLidClose;
      this.snapshot.lastSmartLevel1 = -1;
      this.snapshot.lastSmartLevel2 = -1;
      this.appendLog('', 'Lid opened detected -> restoring previous fan mode.');
    }
  }

  toggleBluetooth(): void {
    this.snapshot.bluetoothEnabled = this.transport.toggleBluetooth();
    this.appendLog('', `Bluetooth EC toggle -> ${this.snapshot.bluetoothEnabled ? 'ON' : 'OFF'}`);
  }

  static toInternalCelsius(value: number, isFahrenheit: boolean): number {
    return isFahrenheit ? Math.trunc(((value - 32) * 5) / 9) : value;
  }

  static fromInternalCelsius(celsius: number, isFahrenheit: boolean): number {
    return isFahrenheit ? Math.trunc((celsius * 9) / 5 + 32) : celsius;
  }

  static evaluateCurveStep(
    targetTempC: number,
    currentFanCtrl: number,
    lastLevelRef: { idx: number },
    curve: SmartLevelPoint[],
    lev64Norm: boolean,
    forceResetToZero = false
  ): number {
    if (curve.length === 0) return -1;

    let fanctrl = currentFanCtrl;
    let newfanctrl = -1;
    let levelIndex = -1;

    if ((fanctrl > 7 && (fanctrl !== 64 || !lev64Norm)) || forceResetToZero) {
      newfanctrl = 0;
      levelIndex = 0;
      fanctrl = 0;
    }

    for (let i = 0; i < curve.length; i++) {
      if (targetTempC >= curve[i].tempC && curve[i].fanLevel >= fanctrl) {
        newfanctrl = curve[i].fanLevel;
        levelIndex = i;
      }
    }

    if (newfanctrl === -1) {
      for (let i = 0; i < curve.length; i++) {
        if (targetTempC <= curve[i].tempC && curve[i].fanLevel < fanctrl) {
          newfanctrl = curve[i].fanLevel;
          levelIndex = i;
          break;
        }
      }
    }

    if (newfanctrl !== -1 && newfanctrl !== currentFanCtrl && levelIndex >= 0) {
      const newLevel = curve[levelIndex];
      if (lastLevelRef.idx < 0 || lastLevelRef.idx >= curve.length) {
        lastLevelRef.idx = levelIndex;
        return newfanctrl;
      }

      if (targetTempC < curve[lastLevelRef.idx].tempC) {
        if (targetTempC > newLevel.tempC - newLevel.hystDown) {
          return -1;
        }
      } else {
        if (targetTempC < newLevel.tempC + newLevel.hystUp) {
          return -1;
        }
      }

      lastLevelRef.idx = levelIndex;
      return newfanctrl;
    }

    return -1;
  }

  stepCycle(timestampStr: string): boolean {
    const raw = this.transport.readTelemetry();
    if (!raw.valid) {
      this.snapshot.readErrorCount++;
      const emergencyErrThresh = Math.min(3, Math.max(1, this.config.maxReadErrors));
      this.appendLog(timestampStr, `EC read error #${this.snapshot.readErrorCount}/${this.config.maxReadErrors}`);
      if (this.snapshot.readErrorCount >= emergencyErrThresh) {
        this.snapshot.fanHardwareFailure = true;
        this.snapshot.emergencyActive = true;
        this.snapshot.emergencyReason = `EC TELEMETRY READ FAILURE (#${this.snapshot.readErrorCount}/${this.config.maxReadErrors})`;
        this.appendEmergencyLog(
          timestampStr,
          `EC-BUS FAULT: Telemetry read failed (#${this.snapshot.readErrorCount}) — standby fail-safe armed`
        );
        this.wasEmergencyActive = true;
      }
      if (this.snapshot.readErrorCount >= this.config.maxReadErrors) {
        this.appendLog(timestampStr, 'MaxReadErrors reached -> reverting to BIOS mode (0x80).');
        this.appendEmergencyLog(timestampStr, 'EMERGENCY: MaxReadErrors exceeded -> forcing BIOS 0x80 recovery');
        this.snapshot.currentMode = FanMode.Bios;
        this.writeFanCommand('ErrorFailSafe', 0, 0x80, timestampStr);
        if (this.fanCount >= 2 && (this.config.dualFanIndependent || !this.snapshot.manualFansLinked)) {
          this.writeFanCommand('ErrorFailSafe', 1, 0x80, timestampStr);
        }
        this.snapshot.readErrorCount = 0;
      }
      return false;
    }

    this.snapshot.readErrorCount = 0;
    this.snapshot.fan1Ctrl = raw.fan1Ctrl;
    this.snapshot.fan2Ctrl = raw.fan2Ctrl;
    this.snapshot.fan1Rpm = raw.fan1Rpm;
    this.snapshot.fan2Rpm = raw.fan2Rpm;
    this.snapshot.fan1PeakRpm = Math.max(this.snapshot.fan1PeakRpm, raw.fan1Rpm);
    this.snapshot.fan2PeakRpm = Math.max(this.snapshot.fan2PeakRpm, raw.fan2Rpm);

    let maxTemp = 0;
    let imaxTemp = 0;
    let cpuTemp = 0;
    let gpuTemp = 0;

    for (let i = 0; i < 12; i++) {
      const s = this.snapshot.sensors[i];
      s.ecAddr = SENSOR_ADDRESSES[i];
      s.name = this.config.sensorNames[i];
      s.rawTempC = this.config.noExtSensor && i >= 8 ? 0 : raw.rawSensors[i];
      s.active = s.rawTempC > 0 && s.rawTempC < 128;
      s.ignored = isIgnoredSensor(this.config.ignoreSensors, s.name);

      if (s.active) {
        const off = this.config.sensorOffsets[i];
        let effectiveOffset = off.offs;
        if (off.hystMin !== -1 && off.hystMax !== -1 && s.rawTempC >= off.hystMin && s.rawTempC <= off.hystMax) {
          effectiveOffset = 0;
        }
        s.appliedOffset = effectiveOffset;
        s.biasedTempC = this.config.showBiasedTemps ? s.rawTempC - effectiveOffset : s.rawTempC;
        if (this.prevSensorTemps[i] > 0) {
          s.trendDir =
            s.biasedTempC > this.prevSensorTemps[i]
              ? 1
              : s.biasedTempC < this.prevSensorTemps[i]
                ? -1
                : 0;
        } else {
          s.trendDir = 0;
        }
        this.prevSensorTemps[i] = s.biasedTempC;
        s.peakTempC = Math.max(s.peakTempC, s.biasedTempC);
      } else {
        s.appliedOffset = this.config.sensorOffsets[i].offs;
        s.biasedTempC = 0;
        s.trendDir = 0;
      }

      if (s.active && !s.ignored && s.biasedTempC < 128) {
        if (s.biasedTempC > maxTemp) {
          maxTemp = s.biasedTempC;
          imaxTemp = i;
        }
        if (s.name.toLowerCase() === 'cpu') cpuTemp = s.biasedTempC;
        if (s.name.toLowerCase() === 'gpu') gpuTemp = s.biasedTempC;
      }
    }

    this.snapshot.maxTempC = maxTemp;
    this.snapshot.iMaxTemp = imaxTemp;
    this.snapshot.fan1TargetTempC = this.config.fan1SensorSource === 'cpu' && cpuTemp > 0 ? cpuTemp : maxTemp;
    this.snapshot.fan2TargetTempC = this.config.fan2SensorSource === 'gpu' && gpuTemp > 0 ? gpuTemp : maxTemp;

    const highWarnInternalC = SmartCurveEngine.toInternalCelsius(this.config.iconLevels[1], this.config.fahrenheit);
    const criticalThreshC = SmartCurveEngine.toInternalCelsius(this.config.criticalTempC, this.config.fahrenheit);

    this.snapshot.overheatAlert = maxTemp > 0 && maxTemp >= criticalThreshC;
    this.snapshot.criticalThermalEvent = this.snapshot.overheatAlert;

    if (maxTemp > 0 && maxTemp >= highWarnInternalC) {
      this.snapshot.glitchActive = true;
      const denom = Math.max(5, criticalThreshC + 8 - highWarnInternalC);
      const norm = Math.max(0, Math.min(1, (maxTemp - highWarnInternalC) / denom));
      this.snapshot.glitchIntensity = 0.28 + 0.72 * norm;
    } else {
      this.snapshot.glitchActive = false;
      this.snapshot.glitchIntensity = 0;
    }

    const f1ShouldSpin =
      (raw.fan1Ctrl > 0 && raw.fan1Ctrl !== 0x80) || (raw.fan1Ctrl === 0x80 && maxTemp >= highWarnInternalC);
    const f2ShouldSpin =
      this.fanCount >= 2 &&
      (!this.snapshot.manualFansLinked || this.config.dualFanIndependent) &&
      ((raw.fan2Ctrl > 0 && raw.fan2Ctrl !== 0x80) || (raw.fan2Ctrl === 0x80 && maxTemp >= highWarnInternalC));

    const f1Stalled = raw.rpmValid && f1ShouldSpin && raw.fan1Rpm === 0;
    const f2Stalled = raw.rpmValid && f2ShouldSpin && raw.fan2Rpm === 0;
    this.fanStallCycles = f1Stalled || f2Stalled ? this.fanStallCycles + 1 : 0;

    this.snapshot.fanHardwareFailure = this.fanStallCycles >= 2;
    this.snapshot.emergencyActive = this.snapshot.criticalThermalEvent || this.snapshot.fanHardwareFailure;

    if (this.snapshot.emergencyActive) {
      const dispCrit = SmartCurveEngine.fromInternalCelsius(criticalThreshC, this.config.fahrenheit);
      const dispNow = SmartCurveEngine.fromInternalCelsius(maxTemp, this.config.fahrenheit);
      const uTag = this.config.fahrenheit ? 'F' : 'C';
      if (this.snapshot.criticalThermalEvent && this.snapshot.fanHardwareFailure) {
        this.snapshot.emergencyReason = `CRITICAL THERMAL + FAN STALL (${dispNow}${uTag} / F1:${raw.fan1Rpm} RPM)`;
      } else if (this.snapshot.fanHardwareFailure) {
        this.snapshot.emergencyReason = `FAN HARDWARE FAILURE · STALLED AT 0 RPM (CMD ${formatHexByte(f1Stalled ? raw.fan1Ctrl : raw.fan2Ctrl)})`;
      } else {
        this.snapshot.emergencyReason = `CRITICAL THERMAL EVENT · ${dispNow}${uTag} >= ${dispCrit}${uTag} LIMIT`;
      }
      const elog = `${this.snapshot.fanHardwareFailure ? 'FAULT ' : 'CRIT  '}MAX=${dispNow}${uTag} [${this.snapshot.sensors[imaxTemp].name}] F1=${formatHexByte(raw.fan1Ctrl)}(${raw.fan1Rpm}rpm) F2=${formatHexByte(raw.fan2Ctrl)}(${raw.fan2Rpm}rpm)`;
      this.appendEmergencyLog(timestampStr, elog);
      this.wasEmergencyActive = true;
    } else {
      if (this.wasEmergencyActive) {
        this.appendEmergencyLog(timestampStr, 'RECOVERY: Thermal & fan telemetry back inside nominal envelope.');
        this.wasEmergencyActive = false;
      }
      this.snapshot.emergencyReason = '';
    }

    const pushHistory = (buf: number[], val: number) => {
      buf.push(val);
      if (buf.length > 60) buf.shift();
    };
    pushHistory(this.snapshot.tempHistory, maxTemp);
    pushHistory(this.snapshot.fan1RpmHistory, this.snapshot.fan1Rpm);
    pushHistory(this.snapshot.fan2RpmHistory, this.snapshot.fan2Rpm);

    let trayColor: TrayColor = 'Blue';
    if (this.snapshot.currentMode === FanMode.Bios) {
      trayColor = 'Gray';
    } else {
      const y = SmartCurveEngine.toInternalCelsius(this.config.iconLevels[0], this.config.fahrenheit);
      const o = SmartCurveEngine.toInternalCelsius(this.config.iconLevels[1], this.config.fahrenheit);
      const r = SmartCurveEngine.toInternalCelsius(this.config.iconLevels[2], this.config.fahrenheit);
      if (maxTemp >= r) trayColor = 'Red';
      else if (maxTemp >= o) trayColor = 'Orange';
      else if (maxTemp >= y) trayColor = 'Yellow';
    }
    this.snapshot.trayColor = trayColor;

    const tempList = this.snapshot.sensors
      .map((s) => (s.active ? SmartCurveEngine.fromInternalCelsius(s.biasedTempC, this.config.fahrenheit) : 0))
      .join('; ') + ';';
    const displayMax = SmartCurveEngine.fromInternalCelsius(maxTemp, this.config.fahrenheit);
    const unitStr = this.config.fahrenheit ? '° F' : '° C';
    this.snapshot.statusLine = `Fan1: ${formatHexByte(this.snapshot.fan1Ctrl)}  Fan2: ${formatHexByte(this.snapshot.fan2Ctrl)}  |  Switch: ${displayMax}${unitStr} (${tempList})`;

    if (this.config.log2Csv) {
      const csv = `${timestampStr};${tempList}${this.snapshot.fan1Rpm}/${this.snapshot.fan2Rpm};${this.snapshot.fan1Ctrl}/${this.snapshot.fan2Ctrl};${displayMax};`;
      this.snapshot.csvRows.push(csv);
      if (this.snapshot.csvRows.length > 500) this.snapshot.csvRows.shift();
    }

    let ok = true;
    const modeChanged = this.snapshot.previousMode !== this.snapshot.currentMode;
    let switchedFromManualToSmart = false;

    if (this.snapshot.currentMode === FanMode.Manual) {
      if (modeChanged) this.appendLog(timestampStr, 'Change Mode -> Manual');
      const manExitC = SmartCurveEngine.toInternalCelsius(this.config.manModeExit, this.config.fahrenheit);
      if (maxTemp > manExitC) {
        this.appendLog(
          timestampStr,
          `ManModeExit (${this.config.manModeExit}${unitStr}) exceeded -> switching to Smart Mode immediately.`
        );
        this.snapshot.currentMode = FanMode.Smart;
        this.snapshot.lastSmartLevel1 = -1;
        this.snapshot.lastSmartLevel2 = -1;
        switchedFromManualToSmart = true;
      } else {
        if (this.snapshot.fan1Ctrl !== this.snapshot.manualSpeedFan1) {
          ok = this.writeFanCommand('Manual', 0, this.snapshot.manualSpeedFan1, timestampStr);
        }
        const targetFan2 = this.snapshot.manualFansLinked
          ? this.snapshot.manualSpeedFan1
          : this.snapshot.manualSpeedFan2;
        if (
          this.fanCount >= 2 &&
          (!this.snapshot.manualFansLinked || this.config.dualFanIndependent) &&
          this.snapshot.fan2Ctrl !== targetFan2
        ) {
          ok = this.writeFanCommand('Manual-Fan2', 1, targetFan2, timestampStr) && ok;
        }
      }
    }

    if (this.snapshot.currentMode === FanMode.Bios) {
      if (modeChanged) this.appendLog(timestampStr, 'Change Mode -> BIOS (0x80)');
      if (this.snapshot.fan1Ctrl !== 0x80) {
        ok = this.writeFanCommand('BIOS', 0, 0x80, timestampStr);
      }
      if (
        this.fanCount >= 2 &&
        (this.config.dualFanIndependent || !this.snapshot.manualFansLinked) &&
        this.snapshot.fan2Ctrl !== 0x80
      ) {
        ok = this.writeFanCommand('BIOS', 1, 0x80, timestampStr) && ok;
      }
    } else if (this.snapshot.currentMode === FanMode.Smart) {
      const smartJustEntered = modeChanged || switchedFromManualToSmart;
      if (smartJustEntered) {
        this.appendLog(
          timestampStr,
          `Change Mode -> Smart (${this.snapshot.smartProfileIndex === 0 ? this.config.menuLabelSm1 : this.config.menuLabelSm2})`
        );
      }

      const convertCurve = (src: SmartLevelPoint[]) =>
        src.map((pt) =>
          this.config.fahrenheit
            ? {
                ...pt,
                tempC: SmartCurveEngine.toInternalCelsius(pt.tempC, true),
                hystUp: Math.trunc((pt.hystUp * 5) / 9),
                hystDown: Math.trunc((pt.hystDown * 5) / 9),
              }
            : pt
        );

      const curve1 = convertCurve(
        this.snapshot.smartProfileIndex === 0 ? this.config.smartLevels1 : this.config.smartLevels2
      );
      const ref1 = { idx: this.snapshot.lastSmartLevel1 };
      const cmd1 = SmartCurveEngine.evaluateCurveStep(
        this.snapshot.fan1TargetTempC,
        this.snapshot.fan1Ctrl,
        ref1,
        curve1,
        this.config.lev64Norm,
        smartJustEntered
      );
      this.snapshot.lastSmartLevel1 = ref1.idx;
      if (cmd1 >= 0) {
        ok = this.writeFanCommand('Smart', 0, cmd1, timestampStr);
      }

      if (this.fanCount >= 2 && this.config.dualFanIndependent) {
        const curve2 = convertCurve(
          this.snapshot.smartProfileIndex === 0 ? this.config.fan2SmartLevels1 : this.config.fan2SmartLevels2
        );
        const ref2 = { idx: this.snapshot.lastSmartLevel2 };
        const cmd2 = SmartCurveEngine.evaluateCurveStep(
          this.snapshot.fan2TargetTempC,
          this.snapshot.fan2Ctrl,
          ref2,
          curve2,
          this.config.lev64Norm,
          smartJustEntered
        );
        this.snapshot.lastSmartLevel2 = ref2.idx;
        if (cmd2 >= 0) {
          ok = this.writeFanCommand('Smart-Fan2', 1, cmd2, timestampStr) && ok;
        }
      }
    }

    this.snapshot.previousMode = this.snapshot.currentMode;
    this.snapshot.titleSummary = `${displayMax}${unitStr}${
      this.snapshot.fan1Ctrl === 0x80 ? ' Default Fan' : ` Fan ${formatFanStopLabel(this.snapshot.fan1Ctrl)}`
    }`;
    return ok;
  }

  private writeFanCommand(source: string, fanIndex: number, level: number, timestampStr: string): boolean {
    let ok = false;
    const fanSuffix =
      this.config.dualFanIndependent || !this.snapshot.manualFansLinked ? String(fanIndex + 1) : '';
    let msg = `${source}: Set fan${fanSuffix} control to ${formatHexByte(level)}, Result: `;

    if (this.config.activeMode > 0) {
      ok = this.transport.writeFanLevel(fanIndex, level);
      if (ok) {
        if (fanIndex === 0) {
          this.snapshot.fan1Ctrl = level & 0xff;
          if (this.snapshot.manualFansLinked && !this.config.dualFanIndependent) {
            this.snapshot.fan2Ctrl = level & 0xff;
          }
        } else {
          this.snapshot.fan2Ctrl = level & 0xff;
        }
        msg += 'OK';
      } else {
        msg += 'FAILED!!';
      }
    } else {
      msg += 'IGNORED (passive mode)';
      ok = true;
    }

    this.snapshot.lastActionLine = `${msg}${timestampStr ? ` (${timestampStr})` : ''}`;
    this.appendLog(timestampStr, this.snapshot.statusLine);
    this.appendLog(timestampStr, msg);
    return ok;
  }

  appendLog(timestampStr: string, text: string): void {
    if (!text) return;
    const line = timestampStr ? `[${timestampStr}] ${text}` : text;
    this.logBuffer.push(line);
    this.logsDirty = true;
  }

  private appendEmergencyLog(timestampStr: string, text: string): void {
    if (!text) return;
    const line = timestampStr ? `[${timestampStr}] ${text}` : text;
    this.snapshot.emergencyLog.push(line);
    if (this.snapshot.emergencyLog.length > 40) this.snapshot.emergencyLog.shift();
    this.appendLog(timestampStr, `[EMERGENCY] ${text}`);
  }
}
