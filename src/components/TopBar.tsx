import React from 'react';
import {
  Activity,
  AlertTriangle,
  Battery,
  Download,
  Monitor,
  PlugZap,
  Sliders,
  Thermometer,
} from 'lucide-react';
import {
  FanMode,
  type AppConfig,
  type TelemetrySnapshot,
  type ThinkPadModelProfile,
  type UiStyle,
} from '../engine/types';

interface TopBarProps {
  config: AppConfig;
  snapshot: TelemetrySnapshot;
  model: ThinkPadModelProfile;
  uiStyle: UiStyle;
  onSetMode: (mode: FanMode) => void;
  onSetSmartProfile: (index: number) => void;
  onTogglePowerSource: () => void;
  onToggleAutoPower: () => void;
  onToggleUnit: () => void;
  onSetUiStyle: (style: UiStyle) => void;
  onExportIni: () => void;
  onOpenEmergency: () => void;
}

export const TopBar: React.FC<TopBarProps> = ({
  config,
  snapshot,
  model,
  uiStyle,
  onSetMode,
  onSetSmartProfile,
  onTogglePowerSource,
  onToggleAutoPower,
  onToggleUnit,
  onSetUiStyle,
  onExportIni,
  onOpenEmergency,
}) => {
  const isSm1 = snapshot.currentMode === FanMode.Smart && snapshot.smartProfileIndex === 0;
  const isSm2 = snapshot.currentMode === FanMode.Smart && snapshot.smartProfileIndex === 1;

  return (
    <header className="min-w-0 flex flex-wrap items-center justify-between gap-2 sm:gap-3 border-b border-[#1A2433] bg-[#0B0F17] px-3 sm:px-4 py-2">
      {/* Brand & Hardware Identity */}
      <div className="flex items-center gap-2 sm:gap-3 min-w-0 max-w-full flex-1 basis-[260px]">
        <div className="flex items-center gap-2 shrink-0">
          <Activity className="h-4 w-4 text-[#00F0FF]" aria-hidden="true" />
          <span className="text-base font-bold tracking-tight text-[#F1F5F9] whitespace-nowrap">
            TPFanCtrl3
          </span>
        </div>
        <span className="text-[#2B3A4E] shrink-0" aria-hidden="true">
          ·
        </span>
        <div className="flex items-center gap-1.5 text-xs text-[#94A3B8] min-w-0 truncate">
          <span className="font-medium text-[#CBD5E1] truncate">{model.modelName}</span>
          <span className="shrink-0" aria-hidden="true">·</span>
          <span className="font-mono truncate">
            {model.fanCount}F · {snapshot.transportLabel}
          </span>
        </div>
        {snapshot.emergencyActive && (
          <button
            type="button"
            onClick={onOpenEmergency}
            className="chamfer-btn ml-1 flex items-center gap-1.5 border border-[#FF2A3C] bg-[#FF2A3C]/20 px-2.5 py-1 font-mono text-[11px] font-bold text-[#FF5E6C] hover:bg-[#FF2A3C]/30 transition-colors whitespace-nowrap shrink-0 cursor-pointer"
          >
            <AlertTriangle className="h-3.5 w-3.5" />
            ! EMERGENCY
          </button>
        )}
      </div>

      {/* Mode Switcher & Quick Controls */}
      <div className="flex flex-wrap items-center gap-1.5 sm:gap-2 min-w-0 max-w-full">
        <div
          className="flex flex-wrap items-center rounded border border-[#1E293B] bg-[#070A10] p-0.5 max-w-full"
          role="group"
          aria-label="Fan Control Mode"
        >
          <button
            type="button"
            aria-pressed={snapshot.currentMode === FanMode.Bios}
            onClick={() => onSetMode(FanMode.Bios)}
            className={`px-2.5 py-1 text-xs font-medium rounded-sm transition-colors whitespace-nowrap shrink-0 cursor-pointer ${
              snapshot.currentMode === FanMode.Bios
                ? 'bg-[#334155] text-[#F8FAFC]'
                : 'text-[#94A3B8] hover:text-[#F1F5F9]'
            }`}
          >
            BIOS
          </button>
          <button
            type="button"
            aria-pressed={isSm1}
            onClick={() => onSetSmartProfile(0)}
            className={`px-2.5 py-1 text-xs font-medium rounded-sm transition-colors whitespace-nowrap shrink-0 cursor-pointer ${
              isSm1
                ? 'bg-[#00F0FF]/20 text-[#00F0FF] ring-1 ring-[#00F0FF]/50'
                : 'text-[#94A3B8] hover:text-[#F1F5F9]'
            }`}
          >
            Smart 1
          </button>
          <button
            type="button"
            aria-pressed={isSm2}
            onClick={() => onSetSmartProfile(1)}
            className={`px-2.5 py-1 text-xs font-medium rounded-sm transition-colors whitespace-nowrap shrink-0 cursor-pointer ${
              isSm2
                ? 'bg-[#00F0FF]/20 text-[#00F0FF] ring-1 ring-[#00F0FF]/50'
                : 'text-[#94A3B8] hover:text-[#F1F5F9]'
            }`}
          >
            Smart 2
          </button>
          <button
            type="button"
            aria-pressed={snapshot.currentMode === FanMode.Manual}
            onClick={() => onSetMode(FanMode.Manual)}
            className={`px-2.5 py-1 text-xs font-medium rounded-sm transition-colors whitespace-nowrap shrink-0 cursor-pointer ${
              snapshot.currentMode === FanMode.Manual
                ? 'bg-[#F59E0B]/20 text-[#FBBF24] ring-1 ring-[#F59E0B]/50'
                : 'text-[#94A3B8] hover:text-[#F1F5F9]'
            }`}
          >
            Manual
          </button>
        </div>

        <div className="flex items-center rounded border border-[#1E293B] bg-[#070A10] p-0.5">
          <button
            type="button"
            onClick={onTogglePowerSource}
            title="Toggle simulated AC Mains / Battery power source"
            className="flex items-center gap-1 px-2 py-1 text-xs font-mono text-[#CBD5E1] hover:text-[#00F0FF] transition-colors whitespace-nowrap shrink-0 cursor-pointer"
          >
            {snapshot.onAcPower ? (
              <PlugZap className="h-3.5 w-3.5 text-[#10B981]" />
            ) : (
              <Battery className="h-3.5 w-3.5 text-[#F59E0B]" />
            )}
            {snapshot.onAcPower ? 'AC' : 'BAT'}
          </button>
          <button
            type="button"
            aria-pressed={config.autoPowerSwitch}
            onClick={onToggleAutoPower}
            title="Toggle automatic AC/Battery thermal profile switching"
            className={`px-2 py-1 text-xs font-medium rounded-sm transition-colors whitespace-nowrap shrink-0 cursor-pointer ${
              config.autoPowerSwitch
                ? 'bg-[#10B981]/20 text-[#34D399]'
                : 'text-[#64748B] hover:text-[#CBD5E1]'
            }`}
          >
            Auto
          </button>
        </div>

        <button
          type="button"
          onClick={onToggleUnit}
          title="Convert all temperatures & curve thresholds between °C and °F"
          className="flex items-center gap-1 rounded border border-[#1E293B] bg-[#0D131F] px-2.5 py-1 font-mono text-xs font-medium text-[#E2E8F0] hover:border-[#00F0FF]/60 hover:text-[#00F0FF] transition-colors whitespace-nowrap shrink-0 cursor-pointer"
        >
          <Thermometer className="h-3.5 w-3.5" />
          {config.fahrenheit ? '°F' : '°C'}
        </button>

        <button
          type="button"
          aria-pressed={uiStyle === 'MiniHud'}
          onClick={() => onSetUiStyle(uiStyle === 'MiniHud' ? 'ModernDark' : 'MiniHud')}
          className={`flex items-center gap-1 rounded border px-2.5 py-1 text-xs font-medium transition-colors whitespace-nowrap shrink-0 cursor-pointer ${
            uiStyle === 'MiniHud'
              ? 'border-[#00F0FF]/60 bg-[#00F0FF]/15 text-[#00F0FF]'
              : 'border-[#1E293B] bg-[#0D131F] text-[#CBD5E1] hover:border-[#334155]'
          }`}
        >
          <Monitor className="h-3.5 w-3.5" />
          Mini HUD
        </button>

        <button
          type="button"
          aria-pressed={uiStyle === 'ClassicDialog'}
          onClick={() => onSetUiStyle(uiStyle === 'ClassicDialog' ? 'ModernDark' : 'ClassicDialog')}
          className={`flex items-center gap-1 rounded border px-2.5 py-1 text-xs font-medium transition-colors whitespace-nowrap shrink-0 cursor-pointer ${
            uiStyle === 'ClassicDialog'
              ? 'border-[#00F0FF]/60 bg-[#00F0FF]/15 text-[#00F0FF]'
              : 'border-[#1E293B] bg-[#0D131F] text-[#CBD5E1] hover:border-[#334155]'
          }`}
        >
          <Sliders className="h-3.5 w-3.5" />
          Classic
        </button>

        <button
          type="button"
          onClick={onExportIni}
          className="chamfer-btn flex items-center gap-1.5 bg-[#00F0FF] px-3 py-1.5 text-xs font-semibold text-[#05080F] hover:bg-[#38F5FF] transition-colors whitespace-nowrap shrink-0 cursor-pointer"
        >
          <Download className="h-3.5 w-3.5" />
          Export INI
        </button>
      </div>
    </header>
  );
};
