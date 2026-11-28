import { TransportTier, type EcRawState, type ThinkPadModelProfile } from './types';

export class VirtualEcTransport {
  private profile: ThinkPadModelProfile;
  private fan1Ctrl = 0x80;
  private fan2Ctrl = 0x80;
  private cpuLoadPct = 28;
  private gpuLoadPct = 12;
  private ambientC = 24;
  private cpuTempC = 46.0;
  private gpuTempC = 41.0;
  private failNextRead = false;
  private fan1Stalled = false;
  private btEnabled = true;

  constructor(profile: ThinkPadModelProfile) {
    this.profile = profile;
  }

  getTier(): TransportTier {
    return TransportTier.VirtualDryRun;
  }

  getName(): string {
    return 'Virtual EC Simulator';
  }

  setModelProfile(profile: ThinkPadModelProfile): void {
    this.profile = profile;
  }

  setWorkload(cpuLoadPct: number, gpuLoadPct: number, ambientC: number): void {
    this.cpuLoadPct = Math.max(0, Math.min(100, cpuLoadPct));
    this.gpuLoadPct = Math.max(0, Math.min(100, gpuLoadPct));
    this.ambientC = Math.max(15, Math.min(40, ambientC));
  }

  injectReadError(failNextRead = true): void {
    this.failNextRead = failNextRead;
  }

  injectFanFault(stallFan1: boolean): void {
    this.fan1Stalled = stallFan1;
  }

  isFanStalled(): boolean {
    return this.fan1Stalled;
  }

  static levelToRpm(level: number, maxRpm: number, tempC: number): number {
    if (maxRpm <= 0) return 0;
    if (level === 0x80) {
      if (tempC < 52) return 0;
      const ratio = Math.max(0.2, Math.min(0.95, (tempC - 48.0) / 42.0));
      return Math.round(maxRpm * ratio);
    }
    if (level === 0) return 0;
    if (level === 64) return maxRpm;
    const ratios = [0.0, 0.34, 0.44, 0.54, 0.64, 0.74, 0.84, 0.94];
    const idx = Math.max(0, Math.min(7, level));
    return Math.round(maxRpm * ratios[idx]);
  }

  readTelemetry(): EcRawState {
    if (this.failNextRead) {
      this.failNextRead = false;
      return {
        fan1Ctrl: this.fan1Ctrl,
        fan2Ctrl: this.fan2Ctrl,
        fan1Rpm: 0,
        fan2Rpm: 0,
        rpmValid: true,
        rawSensors: new Array(12).fill(0),
        valid: false,
      };
    }

    const fan1Rpm = this.fan1Stalled
      ? 0
      : VirtualEcTransport.levelToRpm(this.fan1Ctrl, this.profile.maxSafeRpm1, Math.trunc(this.cpuTempC));
    const fan2Rpm =
      this.profile.fanCount >= 2
        ? VirtualEcTransport.levelToRpm(this.fan2Ctrl, this.profile.maxSafeRpm2, Math.trunc(this.gpuTempC))
        : 0;

    const cooling1 = this.profile.maxSafeRpm1 > 0 ? (fan1Rpm / this.profile.maxSafeRpm1) * 28.0 : 0.0;
    const cooling2 =
      this.profile.fanCount >= 2 && this.profile.maxSafeRpm2 > 0
        ? (fan2Rpm / this.profile.maxSafeRpm2) * 24.0
        : cooling1 * 0.5;

    const targetCpu = this.ambientC + 16.0 + this.cpuLoadPct * 0.58 - cooling1;
    const targetGpu = this.ambientC + 14.0 + this.gpuLoadPct * 0.5 - cooling2;

    this.cpuTempC += (targetCpu - this.cpuTempC) * 0.35;
    this.gpuTempC += (targetGpu - this.gpuTempC) * 0.35;

    const cpuInt = Math.max(20, Math.min(105, Math.round(this.cpuTempC)));
    const gpuInt = Math.max(20, Math.min(102, Math.round(this.gpuTempC)));

    return {
      fan1Ctrl: this.fan1Ctrl,
      fan2Ctrl: this.profile.fanCount >= 2 ? this.fan2Ctrl : this.fan1Ctrl,
      fan1Rpm,
      fan2Rpm,
      rpmValid: true,
      rawSensors: [
        cpuInt,
        Math.max(28, cpuInt - 14),
        Math.max(30, Math.trunc((cpuInt + gpuInt) / 2) - 10),
        gpuInt,
        1, // classic phantom no5 sensor on 0x7C
        0,
        Math.max(26, this.ambientC + 8),
        0,
        Math.max(30, cpuInt - 18),
        Math.max(32, cpuInt - 16),
        Math.max(34, Math.trunc((cpuInt + gpuInt) / 2) - 8),
        0,
      ],
      valid: true,
    };
  }

  writeFanLevel(fanIndex: number, level: number): boolean {
    const clamped = Math.max(0, Math.min(255, level));
    if (fanIndex === 0 || !this.profile.independentDualFanControl) {
      this.fan1Ctrl = clamped;
      if (!this.profile.independentDualFanControl) {
        this.fan2Ctrl = clamped;
      }
    } else {
      this.fan2Ctrl = clamped;
    }
    return true;
  }

  toggleBluetooth(): boolean {
    this.btEnabled = !this.btEnabled;
    return this.btEnabled;
  }

  shutdown(): void {
    this.fan1Ctrl = 0x80;
    this.fan2Ctrl = 0x80;
  }
}
