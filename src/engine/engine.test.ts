import assert from 'node:assert/strict';
import test from 'node:test';
import {
  convertTemperatureUnit,
  createDefaultConfig,
  parseIniConfig,
  serializeIniConfig,
  validateIniConfig,
} from './iniConfig';
import {
  applyModelPreset,
  filterModels,
  findModelById,
  getDefaultModel,
  switchThermalProfile,
  THINKPAD_MODELS,
} from './modelDatabase';
import {
  SmartCurveEngine,
  TELEMETRY_LOG_HISTORY_LIMIT,
  TelemetryLogRingBuffer,
} from './smartCurveEngine';
import { FanMode } from './types';
import { VirtualEcTransport } from './virtualEcTransport';

test('modelDatabase exposes all 17 ThinkPad profiles and filters cleanly', () => {
  assert.equal(THINKPAD_MODELS.length, 17);
  assert.equal(filterModels(null, null, '').length, 17);
  const t14 = findModelById('t14-t14s-gen1-4-intel');
  if (!t14) {
    assert.fail('Expected t14-t14s-gen1-4-intel profile');
  }
  assert.equal(t14.fanCount, 1);
  assert.equal(filterModels(null, 'SnapdragonX', '').length, 1);
});

test('switchThermalProfile preserves user customizations and converts Fahrenheit', () => {
  const p1 = getDefaultModel();
  const base = applyModelPreset(createDefaultConfig(), p1, 'Balanced');
  base.ignoreSensors = 'no5,bat';
  base.fan1SensorSource = 'max';
  base.dualFanIndependent = false;
  base.fahrenheit = true;

  const next = switchThermalProfile(base, p1, 'Performance');
  assert.equal(next.thermalProfile, 'Performance');
  assert.equal(next.ignoreSensors, 'no5,bat');
  assert.equal(next.fan1SensorSource, 'max');
  assert.equal(next.dualFanIndependent, false);
  assert.ok(next.smartLevels1[0].tempC > 95);
});

test('INI parse/serialize/validate round-trip preserves valid configuration', () => {
  const model = getDefaultModel();
  const cfg = applyModelPreset(createDefaultConfig(), model, 'Balanced');
  const ini = serializeIniConfig(cfg, model);
  const parsed = parseIniConfig(ini);
  const report = validateIniConfig(parsed, model);
  assert.equal(report.valid, true);
  assert.equal(report.errorCount, 0);
  assert.equal(parsed.modelProfileId, model.id);

  const fahr = convertTemperatureUnit(cfg, true);
  assert.equal(fahr.fahrenheit, true);
  assert.ok(fahr.criticalTempC >= 200);
});

test('SmartCurveEngine enforces ManModeExit, fan stall failsafe, and lid 0x80 handoff', () => {
  const model = getDefaultModel();
  const cfg = applyModelPreset(createDefaultConfig(), model, 'Balanced');
  cfg.cycleSeconds = 1;
  const transport = new VirtualEcTransport(model);
  const engine = new SmartCurveEngine(cfg, transport, model.fanCount);

  engine.setMode(FanMode.Manual);
  engine.setFanManualLevel(0, 4);
  engine.stepCycle('12:00:00');
  assert.equal(engine.getSnapshot().fan1Ctrl, 4);

  // Lid close forces BIOS 0x80 immediately
  engine.onLidStateChanged(true);
  assert.equal(engine.getSnapshot().currentMode, FanMode.Bios);
  assert.equal(engine.getSnapshot().fan1Ctrl, 0x80);
  engine.onLidStateChanged(false);

  // Fan stall triggers emergency after 2 consecutive zero-RPM cycles
  engine.setMode(FanMode.Manual);
  engine.setFanManualLevel(0, 5);
  transport.injectFanFault(true);
  engine.stepCycle('12:00:01');
  engine.stepCycle('12:00:02');
  engine.stepCycle('12:00:03');
  assert.equal(engine.getSnapshot().fanHardwareFailure, true);
  assert.equal(engine.getSnapshot().emergencyActive, true);
});

test('TelemetryLogRingBuffer and SmartCurveEngine cap log history cleanly at 100 entries', () => {
  assert.equal(TELEMETRY_LOG_HISTORY_LIMIT, 100);
  const ring = new TelemetryLogRingBuffer(4);
  for (let i = 1; i <= 6; i++) ring.push(`e${i}`);
  assert.equal(ring.size, 4);
  assert.deepEqual(ring.toArray(), ['e3', 'e4', 'e5', 'e6']);
  ring.clear();
  assert.equal(ring.size, 0);
  assert.deepEqual(ring.toArray(), []);

  const model = getDefaultModel();
  const cfg = applyModelPreset(createDefaultConfig(), model, 'Balanced');
  const engine = new SmartCurveEngine(cfg, new VirtualEcTransport(model), model.fanCount);

  for (let i = 1; i <= 250; i++) {
    engine.appendLog('12:00:00', `entry-${i}`);
  }
  const snap = engine.getSnapshot();
  assert.equal(snap.logs.length, 100);
  assert.equal(snap.logs[0], '[12:00:00] entry-151');
  assert.equal(snap.logs[99], '[12:00:00] entry-250');

  // Cached snapshot read stays immutable and accurate across subsequent reads and writes
  snap.logs.push('external-mutation');
  assert.equal(engine.getSnapshot().logs.length, 100);
  engine.appendLog('12:00:01', 'entry-251');
  const nextSnap = engine.getSnapshot();
  assert.equal(nextSnap.logs.length, 100);
  assert.equal(nextSnap.logs[0], '[12:00:00] entry-152');
  assert.equal(nextSnap.logs[99], '[12:00:01] entry-251');
});
