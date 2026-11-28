import { useCallback, useEffect, useRef, useState } from 'react';
import { BottomTray, type FrameBudgetSnapshot } from './components/BottomTray';
import { CatalogTab } from './components/CatalogTab';
import { ClassicDialogView } from './components/ClassicDialogView';
import { CurveEditorTab } from './components/CurveEditorTab';
import { EcDiagnosticsTab } from './components/EcDiagnosticsTab';
import { EmergencyOverlay } from './components/EmergencyOverlay';
import { IniValidatorTab } from './components/IniValidatorTab';
import { LeftTelemetryDeck } from './components/LeftTelemetryDeck';
import { MiniHudOverlay } from './components/MiniHudOverlay';
import { TopBar } from './components/TopBar';
import {
  convertTemperatureUnit,
  createDefaultConfig,
  serializeIniConfig,
} from './engine/iniConfig';
import {
  applyModelPreset,
  findModelById,
  getDefaultModel,
  switchThermalProfile,
  THINKPAD_MODELS,
} from './engine/modelDatabase';
import { SmartCurveEngine } from './engine/smartCurveEngine';
import {
  FanMode,
  type AppConfig,
  type SmartLevelPoint,
  type TelemetrySnapshot,
  type ThermalProfileKind,
  type ThinkPadModelProfile,
  type UiStyle,
} from './engine/types';
import { VirtualEcTransport } from './engine/virtualEcTransport';

type ConsoleTab = 'curves' | 'catalog' | 'ini' | 'ec';

function formatTimestampNow(): string {
  const d = new Date();
  const mm = String(d.getMonth() + 1).padStart(2, '0');
  const dd = String(d.getDate()).padStart(2, '0');
  const yyyy = d.getFullYear();
  const hh = String(d.getHours()).padStart(2, '0');
  const min = String(d.getMinutes()).padStart(2, '0');
  const ss = String(d.getSeconds()).padStart(2, '0');
  return `${mm}/${dd}/${yyyy} ${hh}:${min}:${ss}`;
}

export default function App() {
  const initModel = getDefaultModel();
  const initConfig = applyModelPreset(createDefaultConfig(), initModel, 'Balanced');

  const transportRef = useRef<VirtualEcTransport>(new VirtualEcTransport(initModel));
  const engineRef = useRef<SmartCurveEngine>(
    new SmartCurveEngine(initConfig, transportRef.current, initModel.fanCount)
  );

  const [config, setConfig] = useState<AppConfig>(initConfig);
  const [model, setModel] = useState<ThinkPadModelProfile>(initModel);
  const [snapshot, setSnapshot] = useState<TelemetrySnapshot>(() => {
    engineRef.current.stepCycle(formatTimestampNow());
    return engineRef.current.getSnapshot();
  });

  const [activeTab, setActiveTab] = useState<ConsoleTab>('curves');
  const [uiStyle, setUiStyle] = useState<UiStyle>('ModernDark');
  const [sandboxRunning, setSandboxRunning] = useState(true);
  const [emergencyModalDismissed, setEmergencyModalDismissed] = useState(false);
  const [fanStalled, setFanStalled] = useState(false);
  const [frameBudget, setFrameBudget] = useState<FrameBudgetSnapshot>({
    fps: 60.0,
    lastFrameMs: 1.4,
    droppedFrames: 0,
  });

  const prevEmergencyRef = useRef(false);

  const syncSnapshot = useCallback(() => {
    const snap = engineRef.current.getSnapshot();
    if (snap.emergencyActive && !prevEmergencyRef.current) {
      setEmergencyModalDismissed(false);
    }
    prevEmergencyRef.current = snap.emergencyActive;
    setSnapshot(snap);
  }, []);

  // Periodic EC control loop synchronized to Cycle seconds (runs fast 1s cadence in Sandbox for responsive simulation)
  useEffect(() => {
    if (!sandboxRunning) return;
    const intervalMs = Math.max(700, Math.min(2000, config.cycleSeconds * 350));
    const timer = window.setInterval(() => {
      engineRef.current.stepCycle(formatTimestampNow());
      syncSnapshot();
    }, intervalMs);
    return () => window.clearInterval(timer);
  }, [sandboxRunning, config.cycleSeconds, syncSnapshot]);

  // Browser 60fps FrameBudget monitor using requestAnimationFrame deltas
  useEffect(() => {
    let raf = 0;
    let lastTs = performance.now();
    let accumFrames = 0;
    let accumTime = 0;
    let drops = 0;

    const tick = (now: number) => {
      const dt = now - lastTs;
      lastTs = now;
      if (dt > 0 && dt < 250) {
        accumFrames++;
        accumTime += dt;
        if (dt > 22.5) drops++;
        if (accumTime >= 500) {
          const fps = Math.min(60.0, (accumFrames * 1000) / accumTime);
          setFrameBudget({
            fps,
            lastFrameMs: accumTime / accumFrames,
            droppedFrames: drops,
          });
          accumFrames = 0;
          accumTime = 0;
        }
      }
      raf = requestAnimationFrame(tick);
    };
    raf = requestAnimationFrame(tick);
    return () => cancelAnimationFrame(raf);
  }, []);

  const commitConfig = useCallback(
    (nextCfg: AppConfig, targetModel?: ThinkPadModelProfile) => {
      const activeModel = targetModel ?? findModelById(nextCfg.modelProfileId) ?? model;
      transportRef.current.setModelProfile(activeModel);
      engineRef.current.setFanCount(activeModel.fanCount);
      engineRef.current.updateConfig(nextCfg);
      engineRef.current.stepCycle(formatTimestampNow());
      setModel(activeModel);
      setConfig(nextCfg);
      syncSnapshot();
    },
    [model, syncSnapshot]
  );

  const handleSetMode = (mode: FanMode) => {
    engineRef.current.setMode(mode);
    engineRef.current.stepCycle(formatTimestampNow());
    syncSnapshot();
  };

  const handleSetSmartProfile = (index: number) => {
    engineRef.current.setSmartProfile(index);
    engineRef.current.stepCycle(formatTimestampNow());
    syncSnapshot();
  };

  const handleSetManualLevel = (fanIndex: number, level: number) => {
    engineRef.current.setMode(FanMode.Manual);
    engineRef.current.setFanManualLevel(fanIndex, level);
    setConfig({ ...engineRef.current.getConfig() });
    engineRef.current.stepCycle(formatTimestampNow());
    syncSnapshot();
  };

  const handleToggleManualLinked = () => {
    engineRef.current.setManualFansLinked(!snapshot.manualFansLinked);
    setConfig({ ...engineRef.current.getConfig() });
    syncSnapshot();
  };

  const handleClearPeaks = () => {
    engineRef.current.resetPeaks();
    syncSnapshot();
  };

  const handleToggleShowAll = () => {
    const next = { ...config, showAll: !config.showAll };
    commitConfig(next);
  };

  const handleAdjustOffset = (sensorIndex: number, delta: number) => {
    engineRef.current.adjustSensorOffset(sensorIndex, delta);
    engineRef.current.stepCycle(formatTimestampNow());
    setConfig({ ...engineRef.current.getConfig() });
    syncSnapshot();
  };

  const handleToggleIgnoreSensor = (sensorName: string) => {
    engineRef.current.toggleIgnoreSensor(sensorName);
    engineRef.current.stepCycle(formatTimestampNow());
    setConfig({ ...engineRef.current.getConfig() });
    syncSnapshot();
  };

  const handleTogglePowerSource = () => {
    const updated = engineRef.current.setPowerSource(!snapshot.onAcPower, model);
    if (updated) {
      setConfig(updated);
    }
    engineRef.current.stepCycle(formatTimestampNow());
    syncSnapshot();
  };

  const handleToggleAutoPower = () => {
    const next = { ...config, autoPowerSwitch: !config.autoPowerSwitch };
    commitConfig(next);
  };

  const handleToggleUnit = () => {
    const converted = convertTemperatureUnit(config, !config.fahrenheit);
    commitConfig(converted);
  };

  const handleApplyThermalProfile = (profile: ThermalProfileKind) => {
    const next = switchThermalProfile(config, model, profile);
    commitConfig(next, model);
  };

  const handleApplyModel = (nextModel: ThinkPadModelProfile) => {
    const next = applyModelPreset(config, nextModel, config.thermalProfile);
    engineRef.current.resetPeaks();
    commitConfig(next, nextModel);
  };

  const handleToggleDualFanIndependent = () => {
    if (!model.independentDualFanControl) return;
    const next = { ...config, dualFanIndependent: !config.dualFanIndependent };
    commitConfig(next);
  };

  const handleUpdateCurves = (
    smart1: SmartLevelPoint[],
    smart2: SmartLevelPoint[],
    fan2Smart1: SmartLevelPoint[],
    fan2Smart2: SmartLevelPoint[]
  ) => {
    const next: AppConfig = {
      ...config,
      smartLevels1: smart1,
      smartLevels2: smart2,
      fan2SmartLevels1: fan2Smart1,
      fan2SmartLevels2: fan2Smart2,
    };
    commitConfig(next);
  };

  const handleToggleSandbox = () => {
    const nextActive = !sandboxRunning;
    setSandboxRunning(nextActive);
    // Reset synthetic peak-hold counters whenever Sandbox state switches
    engineRef.current.resetPeaks();
    engineRef.current.appendLog(
      formatTimestampNow(),
      `Virtual EC Sandbox ${nextActive ? 'RESUMED' : 'PAUSED'} — peak-hold counters cleared.`
    );
    syncSnapshot();
  };

  const handleSetWorkload = (cpuPct: number, gpuPct: number, ambientC: number) => {
    engineRef.current.setSandboxWorkloadState(cpuPct, gpuPct, ambientC);
    engineRef.current.stepCycle(formatTimestampNow());
    syncSnapshot();
  };

  const handleInjectReadError = () => {
    transportRef.current.injectReadError(true);
    engineRef.current.stepCycle(formatTimestampNow());
    syncSnapshot();
  };

  const handleToggleFanStall = () => {
    const next = !fanStalled;
    setFanStalled(next);
    transportRef.current.injectFanFault(next);
    engineRef.current.stepCycle(formatTimestampNow());
    syncSnapshot();
  };

  const handleToggleLidClosed = () => {
    engineRef.current.onLidStateChanged(!snapshot.isLidClosed);
    engineRef.current.stepCycle(formatTimestampNow());
    syncSnapshot();
  };

  const handleToggleBluetooth = () => {
    engineRef.current.toggleBluetooth();
    syncSnapshot();
  };

  const handleToggleUseTwr = () => {
    const next = { ...config, useTwr: !config.useTwr };
    commitConfig(next);
  };

  const handleToggleLog2File = () => {
    commitConfig({ ...config, log2File: !config.log2File });
  };

  const handleToggleLog2Csv = () => {
    commitConfig({ ...config, log2Csv: !config.log2Csv });
  };

  const handleExportIni = () => {
    const text = serializeIniConfig(config, model);
    const blob = new Blob([text], { type: 'text/plain;charset=utf-8' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = 'TPFanControl.ini';
    a.click();
    window.setTimeout(() => URL.revokeObjectURL(url), 1000);
    engineRef.current.appendLog(formatTimestampNow(), 'Exported TPFanControl.ini configuration.');
    syncSnapshot();
  };

  const handleRestoreBios = () => {
    setFanStalled(false);
    transportRef.current.injectFanFault(false);
    engineRef.current.setMode(FanMode.Bios);
    engineRef.current.stepCycle(formatTimestampNow());
    setEmergencyModalDismissed(true);
    syncSnapshot();
  };

  if (uiStyle === 'MiniHud') {
    return (
      <>
        <MiniHudOverlay
          config={config}
          snapshot={snapshot}
          model={model}
          onSetMode={handleSetMode}
          onSetSmartProfile={handleSetSmartProfile}
          onExpand={() => setUiStyle('ModernDark')}
        />
        <EmergencyOverlay
          open={snapshot.emergencyActive && !emergencyModalDismissed}
          config={config}
          snapshot={snapshot}
          onRestoreBios={handleRestoreBios}
          onAcknowledge={() => setEmergencyModalDismissed(true)}
        />
      </>
    );
  }

  if (uiStyle === 'ClassicDialog') {
    return (
      <>
        <ClassicDialogView
          config={config}
          snapshot={snapshot}
          model={model}
          onSetMode={handleSetMode}
          onSetManualLevel={handleSetManualLevel}
          onToggleSlim={() => commitConfig({ ...config, slimDialog: !config.slimDialog })}
          onSwitchModern={() => setUiStyle('ModernDark')}
        />
        <EmergencyOverlay
          open={snapshot.emergencyActive && !emergencyModalDismissed}
          config={config}
          snapshot={snapshot}
          onRestoreBios={handleRestoreBios}
          onAcknowledge={() => setEmergencyModalDismissed(true)}
        />
      </>
    );
  }

  const tabs: { id: ConsoleTab; label: string }[] = [
    { id: 'curves', label: 'Curves' },
    { id: 'catalog', label: `ThinkPad Catalog (${THINKPAD_MODELS.length})` },
    { id: 'ini', label: 'INI Validator & Export' },
    { id: 'ec', label: 'EC Diagnostics & Sim' },
  ];

  return (
    <div
      className={`cyber-grid-bg grid min-h-dvh lg:h-dvh grid-cols-[minmax(0,1fr)] grid-rows-[auto_minmax(0,1fr)_auto] bg-[#07080D] text-[#F1F5F9] ${
        snapshot.glitchActive ? 'glitch-active' : ''
      }`}
    >
      <TopBar
        config={config}
        snapshot={snapshot}
        model={model}
        uiStyle={uiStyle}
        onSetMode={handleSetMode}
        onSetSmartProfile={handleSetSmartProfile}
        onTogglePowerSource={handleTogglePowerSource}
        onToggleAutoPower={handleToggleAutoPower}
        onToggleUnit={handleToggleUnit}
        onSetUiStyle={setUiStyle}
        onExportIni={handleExportIni}
        onOpenEmergency={() => setEmergencyModalDismissed(false)}
      />

      <div className="grid grid-cols-1 lg:grid-cols-[minmax(336px,388px)_minmax(0,1fr)] xl:grid-cols-[404px_minmax(0,1fr)] min-h-0 min-w-0">
        <LeftTelemetryDeck
          config={config}
          snapshot={snapshot}
          model={model}
          onSetManualLevel={handleSetManualLevel}
          onToggleManualLinked={handleToggleManualLinked}
          onClearPeaks={handleClearPeaks}
          onToggleShowAll={handleToggleShowAll}
          onAdjustOffset={handleAdjustOffset}
          onToggleIgnoreSensor={handleToggleIgnoreSensor}
        />

        <main className="grid grid-cols-[minmax(0,1fr)] grid-rows-[auto_minmax(0,1fr)] min-h-0 min-w-0">
          <nav
            className="flex items-center gap-1.5 overflow-x-auto border-b border-[#192334] bg-[#090D14]/85 px-3 sm:px-4 py-2 min-w-0"
            aria-label="Console Views"
            role="tablist"
          >
            {tabs.map((tab) => (
              <button
                key={tab.id}
                id={`tab-${tab.id}`}
                type="button"
                role="tab"
                aria-selected={activeTab === tab.id}
                aria-controls={`panel-${tab.id}`}
                onClick={() => setActiveTab(tab.id)}
                className={`rounded px-3 py-1.5 text-xs font-semibold transition-colors whitespace-nowrap shrink-0 cursor-pointer ${
                  activeTab === tab.id
                    ? 'bg-[#00F0FF]/15 text-[#00F0FF] ring-1 ring-[#00F0FF]/50'
                    : 'text-[#94A3B8] hover:bg-[#101826] hover:text-[#F1F5F9]'
                }`}
              >
                {tab.label}
              </button>
            ))}
          </nav>

          <div
            id={`panel-${activeTab}`}
            role="tabpanel"
            aria-labelledby={`tab-${activeTab}`}
            className="min-h-0 min-w-0 lg:overflow-y-auto p-3 sm:p-4"
          >
            {activeTab === 'curves' && (
              <CurveEditorTab
                config={config}
                snapshot={snapshot}
                model={model}
                onApplyThermalProfile={handleApplyThermalProfile}
                onToggleDualFanIndependent={handleToggleDualFanIndependent}
                onUpdateCurves={handleUpdateCurves}
              />
            )}
            {activeTab === 'catalog' && (
              <CatalogTab activeModelId={model.id} onApplyModel={handleApplyModel} />
            )}
            {activeTab === 'ini' && (
              <IniValidatorTab
                config={config}
                model={model}
                onApplyConfig={(parsed) => commitConfig(parsed)}
              />
            )}
            {activeTab === 'ec' && (
              <EcDiagnosticsTab
                config={config}
                snapshot={snapshot}
                model={model}
                fanStalled={fanStalled}
                onToggleSandbox={handleToggleSandbox}
                onInjectReadError={handleInjectReadError}
                onToggleFanStall={handleToggleFanStall}
                onToggleLidClosed={handleToggleLidClosed}
                onToggleBluetooth={handleToggleBluetooth}
                onToggleUseTwr={handleToggleUseTwr}
                onSetWorkload={handleSetWorkload}
              />
            )}
          </div>
        </main>
      </div>

      <BottomTray
        config={config}
        snapshot={snapshot}
        frameBudget={frameBudget}
        onToggleLog2File={handleToggleLog2File}
        onToggleLog2Csv={handleToggleLog2Csv}
      />

      <EmergencyOverlay
        open={snapshot.emergencyActive && !emergencyModalDismissed}
        config={config}
        snapshot={snapshot}
        onRestoreBios={handleRestoreBios}
        onAcknowledge={() => setEmergencyModalDismissed(true)}
      />
    </div>
  );
}
