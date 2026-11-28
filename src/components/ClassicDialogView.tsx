import React from 'react';
import { Monitor } from 'lucide-react';
import { SmartCurveEngine } from '../engine/smartCurveEngine';
import { FanMode, type AppConfig, type TelemetrySnapshot, type ThinkPadModelProfile } from '../engine/types';

interface ClassicDialogViewProps {
  config: AppConfig;
  snapshot: TelemetrySnapshot;
  model: ThinkPadModelProfile;
  onSetMode: (mode: FanMode) => void;
  onSetManualLevel: (fanIndex: number, level: number) => void;
  onToggleSlim: () => void;
  onSwitchModern: () => void;
}

function formatClassicFanCtrl(ctrl: number): string {
  if (ctrl === 0x80) return '0x80 (BIOS Controlled)';
  if (ctrl === 0x40) return '0x40 (Disengaged / Full Speed)';
  if (ctrl <= 7) return `Fan Level ${ctrl}`;
  return `0x${ctrl.toString(16).toUpperCase().padStart(2, '0')} (Custom)`;
}

export const ClassicDialogView: React.FC<ClassicDialogViewProps> = ({
  config,
  snapshot,
  model,
  onSetMode,
  onSetManualLevel,
  onToggleSlim,
  onSwitchModern,
}) => {
  const unitTag = config.fahrenheit ? '°F' : '°C';
  const activeSensors = snapshot.sensors.filter((s) => s.active);

  return (
    <div className="flex min-h-screen items-center justify-center bg-[#0D1117] p-6">
      <div className="w-full max-w-2xl rounded border border-[#30363D] bg-[#161B22] p-5 text-[#E6EDF3] shadow-2xl">
        <div className="mb-4 flex items-center justify-between border-b border-[#30363D] pb-3">
          <div>
            <h1 className="text-sm font-bold">TPFanControl Classic Dialog — {model.modelName}</h1>
            <p className="font-mono text-xs text-[#8B949E]">
              State: {formatClassicFanCtrl(snapshot.fan1Ctrl)} · F1 {snapshot.fan1Rpm} RPM
              {model.fanCount >= 2 ? ` · F2 ${snapshot.fan2Rpm} RPM` : ''}
            </p>
          </div>
          <div className="flex items-center gap-2">
            <button
              type="button"
              onClick={onToggleSlim}
              className="rounded border border-[#30363D] bg-[#21262D] px-2.5 py-1 text-xs hover:border-[#58A6FF] cursor-pointer"
            >
              {config.slimDialog ? 'Full Dialog' : 'Slim Dialog'}
            </button>
            <button
              type="button"
              onClick={onSwitchModern}
              className="flex items-center gap-1 rounded bg-[#00F0FF] px-3 py-1 text-xs font-semibold text-[#05080F] hover:bg-[#38F5FF] cursor-pointer"
            >
              <Monitor className="h-3.5 w-3.5" />
              Modern Console
            </button>
          </div>
        </div>

        {/* Mode Radio Row */}
        <div className="mb-4 flex flex-wrap items-center gap-4 rounded border border-[#30363D] bg-[#0D1117] p-3 text-xs">
          <label className="flex items-center gap-1.5 cursor-pointer">
            <input
              type="radio"
              checked={snapshot.currentMode === FanMode.Bios}
              onChange={() => onSetMode(FanMode.Bios)}
            />
            BIOS (0x80)
          </label>
          <label className="flex items-center gap-1.5 cursor-pointer">
            <input
              type="radio"
              checked={snapshot.currentMode === FanMode.Smart}
              onChange={() => onSetMode(FanMode.Smart)}
            />
            Smart ({snapshot.smartProfileIndex === 0 ? config.menuLabelSm1 : config.menuLabelSm2})
          </label>
          <label className="flex items-center gap-1.5 cursor-pointer">
            <input
              type="radio"
              checked={snapshot.currentMode === FanMode.Manual}
              onChange={() => onSetMode(FanMode.Manual)}
            />
            Manual Level:
          </label>
          <input
            type="number"
            min={0}
            max={128}
            value={snapshot.manualSpeedFan1}
            onChange={(e) => {
              const v = Number.parseInt(e.target.value, 10);
              if (!Number.isNaN(v)) onSetManualLevel(0, v);
            }}
            className="w-20 rounded border border-[#30363D] bg-[#161B22] px-2 py-1 font-mono text-xs tabular-nums"
          />
          <button
            type="button"
            onClick={() => onSetManualLevel(0, 64)}
            className="rounded border border-[#30363D] bg-[#21262D] px-2 py-1 font-mono text-[11px] hover:border-[#F59E0B] cursor-pointer"
          >
            Set 0x40 (64)
          </button>
        </div>

        {!config.slimDialog && (
          <div className="grid grid-cols-1 gap-4 md:grid-cols-2">
            <div className="rounded border border-[#30363D] bg-[#0D1117] p-3">
              <div className="mb-2 text-xs font-semibold text-[#8B949E]">Active Sensors</div>
              <div className="space-y-1 font-mono text-xs">
                {activeSensors.map((s) => (
                  <div key={s.index} className="flex justify-between">
                    <span className={s.ignored ? 'text-[#6E7681] line-through' : 'text-[#C9D1D9]'}>
                      {s.index + 1} {s.name} (0x{s.ecAddr.toString(16).toUpperCase()})
                    </span>
                    <span className="tabular-nums text-[#58A6FF]">
                      {SmartCurveEngine.fromInternalCelsius(s.biasedTempC, config.fahrenheit)}
                      {unitTag}
                    </span>
                  </div>
                ))}
              </div>
            </div>

            <div className="rounded border border-[#30363D] bg-[#0D1117] p-3">
              <div className="mb-2 text-xs font-semibold text-[#8B949E]">Event Log</div>
              <div className="h-44 overflow-y-auto font-mono text-[11px] leading-snug text-[#8B949E]">
                {snapshot.logs.slice(-14).map((line, i) => (
                  <div key={i}>{line}</div>
                ))}
              </div>
            </div>
          </div>
        )}
      </div>
    </div>
  );
};
