import React from 'react';
import { Maximize2 } from 'lucide-react';
import { formatFanStopLabel } from '../engine/ecMemoryMap';
import { SmartCurveEngine } from '../engine/smartCurveEngine';
import { FanMode, type AppConfig, type TelemetrySnapshot, type ThinkPadModelProfile } from '../engine/types';

interface MiniHudOverlayProps {
  config: AppConfig;
  snapshot: TelemetrySnapshot;
  model: ThinkPadModelProfile;
  onSetMode: (mode: FanMode) => void;
  onSetSmartProfile: (index: number) => void;
  onExpand: () => void;
}

export const MiniHudOverlay: React.FC<MiniHudOverlayProps> = ({
  config,
  snapshot,
  model,
  onSetMode,
  onSetSmartProfile,
  onExpand,
}) => {
  const dispMax = SmartCurveEngine.fromInternalCelsius(snapshot.maxTempC, config.fahrenheit);
  const unitTag = config.fahrenheit ? '°F' : '°C';
  const tempColor =
    snapshot.maxTempC >= 85
      ? 'text-[#FF2A3C]'
      : snapshot.maxTempC >= 70
        ? 'text-[#F59E0B]'
        : 'text-[#00F0FF]';

  return (
    <div className="flex min-h-screen items-center justify-center bg-[#07080D] p-6">
      <div className="chamfer-panel w-full max-w-sm border border-[#1E293B] bg-[#0B1018] p-4 shadow-2xl">
        <div className="mb-3 flex items-center justify-between border-b border-[#192334] pb-2">
          <div>
            <div className="text-xs font-bold text-[#F1F5F9]">TPFanCtrl3 Mini HUD</div>
            <div className="font-mono text-[10px] text-[#64748B]">{model.modelName}</div>
          </div>
          <button
            type="button"
            onClick={onExpand}
            className="flex items-center gap-1 rounded border border-[#243247] bg-[#101826] px-2.5 py-1 text-xs font-medium text-[#CBD5E1] hover:border-[#00F0FF]/50 hover:text-[#00F0FF] cursor-pointer"
          >
            <Maximize2 className="h-3.5 w-3.5" />
            Expand Console
          </button>
        </div>

        <div className="mb-3 flex items-baseline justify-between">
          <div>
            <div className="font-mono text-[10px] text-[#94A3B8]">
              MAX ({snapshot.sensors[snapshot.iMaxTemp]?.name ?? 'cpu'})
            </div>
            <div className={`font-mono text-3xl font-bold tabular-nums ${tempColor}`}>
              {dispMax}
              {unitTag}
            </div>
          </div>
          <div className="text-right font-mono text-xs">
            <div className="text-[#E2E8F0] tabular-nums">
              F1: {snapshot.fan1Rpm} RPM ({formatFanStopLabel(snapshot.fan1Ctrl)})
            </div>
            {model.fanCount >= 2 && (
              <div className="text-[#94A3B8] tabular-nums">
                F2: {snapshot.fan2Rpm} RPM ({formatFanStopLabel(snapshot.fan2Ctrl)})
              </div>
            )}
          </div>
        </div>

        <div className="grid grid-cols-4 gap-1.5">
          <button
            type="button"
            onClick={() => onSetMode(FanMode.Bios)}
            className={`rounded py-1.5 text-xs font-semibold cursor-pointer ${
              snapshot.currentMode === FanMode.Bios
                ? 'bg-[#334155] text-white'
                : 'bg-[#111827] text-[#94A3B8] hover:text-white'
            }`}
          >
            BIOS
          </button>
          <button
            type="button"
            onClick={() => onSetSmartProfile(0)}
            className={`rounded py-1.5 text-xs font-semibold cursor-pointer ${
              snapshot.currentMode === FanMode.Smart && snapshot.smartProfileIndex === 0
                ? 'bg-[#00F0FF]/20 text-[#00F0FF] ring-1 ring-[#00F0FF]/50'
                : 'bg-[#111827] text-[#94A3B8] hover:text-white'
            }`}
          >
            SM1
          </button>
          <button
            type="button"
            onClick={() => onSetSmartProfile(1)}
            className={`rounded py-1.5 text-xs font-semibold cursor-pointer ${
              snapshot.currentMode === FanMode.Smart && snapshot.smartProfileIndex === 1
                ? 'bg-[#00F0FF]/20 text-[#00F0FF] ring-1 ring-[#00F0FF]/50'
                : 'bg-[#111827] text-[#94A3B8] hover:text-white'
            }`}
          >
            SM2
          </button>
          <button
            type="button"
            onClick={() => onSetMode(FanMode.Manual)}
            className={`rounded py-1.5 text-xs font-semibold cursor-pointer ${
              snapshot.currentMode === FanMode.Manual
                ? 'bg-[#F59E0B]/20 text-[#FBBF24] ring-1 ring-[#F59E0B]/50'
                : 'bg-[#111827] text-[#94A3B8] hover:text-white'
            }`}
          >
            MAN
          </button>
        </div>
      </div>
    </div>
  );
};
