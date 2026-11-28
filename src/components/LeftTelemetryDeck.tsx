import React, { useEffect, useRef, useState } from 'react';
import { Link2, Unlink, RotateCcw } from 'lucide-react';
import {
  DISCRETE_FAN_STOPS,
  formatFanStopLabel,
  sliderIndexFromLevel,
} from '../engine/ecMemoryMap';
import { SmartCurveEngine } from '../engine/smartCurveEngine';
import {
  FanMode,
  type AppConfig,
  type TelemetrySnapshot,
  type ThinkPadModelProfile,
} from '../engine/types';

interface LeftTelemetryDeckProps {
  config: AppConfig;
  snapshot: TelemetrySnapshot;
  model: ThinkPadModelProfile;
  onSetManualLevel: (fanIndex: number, level: number) => void;
  onToggleManualLinked: () => void;
  onClearPeaks: () => void;
  onToggleShowAll: () => void;
  onAdjustOffset: (sensorIndex: number, delta: number) => void;
  onToggleIgnoreSensor: (sensorName: string) => void;
}

function describeArc(cx: number, cy: number, r: number, startDeg: number, endDeg: number): string {
  const rad = (deg: number) => ((deg - 90) * Math.PI) / 180;
  const startX = cx + r * Math.cos(rad(startDeg));
  const startY = cy + r * Math.sin(rad(startDeg));
  const endX = cx + r * Math.cos(rad(endDeg));
  const endY = cy + r * Math.sin(rad(endDeg));
  const largeArc = Math.abs(endDeg - startDeg) > 180 ? 1 : 0;
  return `M ${startX.toFixed(2)} ${startY.toFixed(2)} A ${r} ${r} 0 ${largeArc} 1 ${endX.toFixed(2)} ${endY.toFixed(2)}`;
}

function getHeatColor(tempC: number): string {
  if (tempC < 45) return '#00F0FF';
  if (tempC < 60) return '#10B981';
  if (tempC < 75) return '#F59E0B';
  if (tempC < 88) return '#FB923C';
  return '#FF2A3C';
}

interface RadialGaugeProps {
  label: string;
  rpm: number;
  peakRpm: number;
  maxSafeRpm: number;
  ctrlByte: number;
  disabled?: boolean;
}

const RadialTachometer: React.FC<RadialGaugeProps> = ({
  label,
  rpm,
  peakRpm,
  maxSafeRpm,
  ctrlByte,
  disabled = false,
}) => {
  const safeMax = Math.max(1000, maxSafeRpm || 5000);
  const ratio = disabled ? 0 : Math.min(1, rpm / safeMax);
  const peakRatio = disabled ? 0 : Math.min(1, peakRpm / safeMax);
  const startAngle = -130;
  const sweep = 260;
  const activeEnd = startAngle + sweep * ratio;
  const peakAngle = startAngle + sweep * peakRatio;
  const isRedline = ratio >= 0.85;
  const strokeColor = disabled ? '#334155' : isRedline ? '#FF2A3C' : '#00F0FF';

  const peakRad = ((peakAngle - 90) * Math.PI) / 180;
  const pX1 = 80 + 42 * Math.cos(peakRad);
  const pY1 = 68 + 42 * Math.sin(peakRad);
  const pX2 = 80 + 53 * Math.cos(peakRad);
  const pY2 = 68 + 53 * Math.sin(peakRad);

  return (
    <div className="min-w-0 flex flex-col items-center rounded border border-[#192334] bg-[#0B1019] p-2">
      <div className="flex w-full items-center justify-between gap-1 text-[10px] sm:text-[11px] font-mono text-[#94A3B8] min-w-0">
        <span className="truncate">{label}</span>
        <span className={`shrink-0 ${ctrlByte === 64 ? 'text-[#FF5E6C] font-semibold' : 'text-[#CBD5E1]'}`}>
          {disabled ? 'N/A' : formatFanStopLabel(ctrlByte)}
        </span>
      </div>
      <svg viewBox="0 0 160 116" className="w-full max-w-[152px] overflow-visible">
        <path
          d={describeArc(80, 68, 48, startAngle, startAngle + sweep)}
          fill="none"
          stroke="#182232"
          strokeWidth="8.5"
          strokeLinecap="round"
        />
        {!disabled && ratio > 0.005 && (
          <path
            d={describeArc(80, 68, 48, startAngle, activeEnd)}
            fill="none"
            stroke={strokeColor}
            strokeWidth="8.5"
            strokeLinecap="round"
          />
        )}
        {!disabled && peakRpm > 0 && (
          <line
            x1={pX1}
            y1={pY1}
            x2={pX2}
            y2={pY2}
            stroke="#F59E0B"
            strokeWidth="2.5"
            strokeLinecap="round"
          />
        )}
        <text
          x="80"
          y="68"
          textAnchor="middle"
          className="fill-[#F8FAFC] font-mono text-[19px] font-bold"
          style={{ fontVariantNumeric: 'tabular-nums' }}
        >
          {disabled ? '—' : Math.round(rpm)}
        </text>
        <text
          x="80"
          y="84"
          textAnchor="middle"
          className="fill-[#64748B] font-mono text-[10px]"
        >
          {disabled ? 'SINGLE-FAN MODE' : `RPM · PK ${peakRpm}`}
        </text>
      </svg>
    </div>
  );
};

export const LeftTelemetryDeck: React.FC<LeftTelemetryDeckProps> = ({
  config,
  snapshot,
  model,
  onSetManualLevel,
  onToggleManualLinked,
  onClearPeaks,
  onToggleShowAll,
  onAdjustOffset,
  onToggleIgnoreSensor,
}) => {
  const [dispRpm, setDispRpm] = useState({ r1: snapshot.fan1Rpm, r2: snapshot.fan2Rpm });
  const targetRef = useRef({ r1: snapshot.fan1Rpm, r2: snapshot.fan2Rpm });

  useEffect(() => {
    targetRef.current = { r1: snapshot.fan1Rpm, r2: snapshot.fan2Rpm };

    if (typeof window !== 'undefined' && window.matchMedia?.('(prefers-reduced-motion: reduce)').matches) {
      setDispRpm({ r1: snapshot.fan1Rpm, r2: snapshot.fan2Rpm });
      return;
    }

    let raf = 0;
    const step = () => {
      let needsNext = false;
      setDispRpm((prev) => {
        const d1 = targetRef.current.r1 - prev.r1;
        const d2 = targetRef.current.r2 - prev.r2;
        const nextR1 = Math.abs(d1) < 6 ? targetRef.current.r1 : prev.r1 + d1 * 0.28;
        const nextR2 = Math.abs(d2) < 6 ? targetRef.current.r2 : prev.r2 + d2 * 0.28;
        if (nextR1 !== targetRef.current.r1 || nextR2 !== targetRef.current.r2) {
          needsNext = true;
        }
        if (nextR1 === prev.r1 && nextR2 === prev.r2) return prev;
        return { r1: nextR1, r2: nextR2 };
      });
      if (needsNext) {
        raf = requestAnimationFrame(step);
      }
    };
    raf = requestAnimationFrame(step);
    return () => cancelAnimationFrame(raf);
  }, [snapshot.fan1Rpm, snapshot.fan2Rpm]);

  const fan1Idx = sliderIndexFromLevel(snapshot.manualSpeedFan1);
  const fan2Idx = sliderIndexFromLevel(snapshot.manualSpeedFan2);
  const isManual = snapshot.currentMode === FanMode.Manual;
  const visibleSensors = snapshot.sensors.filter(
    (s) => config.showAll || s.active || s.rawTempC > 0
  );
  const unitSuffix = config.fahrenheit ? '°F' : '°C';

  return (
    <aside className="min-w-0 grid grid-cols-1 md:grid-cols-2 lg:grid-cols-1 lg:grid-rows-[auto_minmax(0,1fr)] gap-2.5 border-b lg:border-b-0 lg:border-r border-[#1A2433] bg-[#080C12] p-2.5 sm:p-3 min-h-0">
      {/* Left/Top Column on md+: Dual Radial Tachometers + Manual Stops */}
      <div className="min-w-0 grid grid-cols-1 gap-2.5 content-start">
        <div className="min-w-0 grid grid-cols-2 gap-2">
          <RadialTachometer
            label="FAN 1 · CPU"
            rpm={dispRpm.r1}
            peakRpm={snapshot.fan1PeakRpm}
            maxSafeRpm={model.maxSafeRpm1}
            ctrlByte={snapshot.fan1Ctrl}
          />
          <RadialTachometer
            label="FAN 2 · GPU/AUX"
            rpm={dispRpm.r2}
            peakRpm={snapshot.fan2PeakRpm}
            maxSafeRpm={model.maxSafeRpm2}
            ctrlByte={snapshot.fan2Ctrl}
            disabled={model.fanCount < 2}
          />
        </div>

        {/* Discrete 10-Stop Manual Duty Deck */}
        <section className="min-w-0 rounded border border-[#192334] bg-[#0B1019] p-2.5">
        <div className="mb-2 flex items-center justify-between gap-2">
          <div className="flex items-center gap-2">
            <span className="text-xs font-semibold text-[#E2E8F0]">Manual EC Stops</span>
            <span className="font-mono text-[11px] text-[#64748B]">
              {isManual ? 'ACTIVE' : 'STANDBY'}
            </span>
          </div>
          {model.fanCount >= 2 && (
            <button
              type="button"
              onClick={onToggleManualLinked}
              className={`flex items-center gap-1 rounded border px-2 py-0.5 text-[11px] font-medium transition-colors whitespace-nowrap shrink-0 cursor-pointer ${
                snapshot.manualFansLinked
                  ? 'border-[#00F0FF]/50 bg-[#00F0FF]/10 text-[#00F0FF]'
                  : 'border-[#334155] bg-[#111827] text-[#CBD5E1]'
              }`}
            >
              {snapshot.manualFansLinked ? (
                <>
                  <Link2 className="h-3 w-3" /> Fans: Linked
                </>
              ) : (
                <>
                  <Unlink className="h-3 w-3" /> Fans: Split
                </>
              )}
            </button>
          )}
        </div>

        <div className="space-y-2.5">
          <div>
            <div className="mb-1 flex items-center justify-between text-xs font-mono">
              <span className="text-[#94A3B8]">
                {snapshot.manualFansLinked || model.fanCount < 2 ? 'Primary EC (0x2F)' : 'Fan 1 (0x31=0)'}
              </span>
              <span className="font-semibold text-[#00F0FF]">
                {formatFanStopLabel(snapshot.manualSpeedFan1)} ({snapshot.manualSpeedFan1})
              </span>
            </div>
            <input
              type="range"
              min={0}
              max={DISCRETE_FAN_STOPS.length - 1}
              step={1}
              value={fan1Idx}
              onChange={(e) =>
                onSetManualLevel(0, DISCRETE_FAN_STOPS[Number.parseInt(e.target.value, 10)])
              }
              className="w-full accent-[#00F0FF] cursor-pointer"
              aria-label="Manual Fan 1 EC Stop"
            />
            <div className="mt-0.5 flex justify-between font-mono text-[10px] text-[#64748B]">
              {DISCRETE_FAN_STOPS.map((stop) => (
                <button
                  key={stop}
                  type="button"
                  onClick={() => onSetManualLevel(0, stop)}
                  className={`px-0.5 cursor-pointer transition-colors ${
                    snapshot.manualSpeedFan1 === stop
                      ? 'text-[#00F0FF] font-bold'
                      : 'hover:text-[#CBD5E1]'
                  }`}
                >
                  {stop === 64 ? 'M' : stop === 128 ? 'B' : stop}
                </button>
              ))}
            </div>
          </div>

          {model.fanCount >= 2 && !snapshot.manualFansLinked && (
            <div>
              <div className="mb-1 flex items-center justify-between text-xs font-mono">
                <span className="text-[#94A3B8]">Fan 2 (0x31=1)</span>
                <span className="font-semibold text-[#FBBF24]">
                  {formatFanStopLabel(snapshot.manualSpeedFan2)} ({snapshot.manualSpeedFan2})
                </span>
              </div>
              <input
                type="range"
                min={0}
                max={DISCRETE_FAN_STOPS.length - 1}
                step={1}
                value={fan2Idx}
                onChange={(e) =>
                  onSetManualLevel(1, DISCRETE_FAN_STOPS[Number.parseInt(e.target.value, 10)])
                }
                className="w-full accent-[#F59E0B] cursor-pointer"
                aria-label="Manual Fan 2 EC Stop"
              />
            </div>
          )}
        </div>
      </section>
      </div>

      {/* Sensor Heatmap Matrix */}
      <section className="min-w-0 grid grid-cols-[minmax(0,1fr)] grid-rows-[auto_minmax(0,1fr)] rounded border border-[#192334] bg-[#0B1019] p-2.5 min-h-0">
        <div className="mb-2 flex items-center justify-between gap-2 min-w-0">
          <div className="flex items-center gap-2 min-w-0">
            <span className="truncate text-[11px] font-semibold tracking-wide text-[#CBD5E1]">
              HEATMAP · PEAK · OFFSET
            </span>
          </div>
          <div className="flex items-center gap-1.5 shrink-0">
            <button
              type="button"
              onClick={onClearPeaks}
              className="flex items-center gap-1 rounded border border-[#243247] bg-[#0E1624] px-2 py-0.5 text-[11px] font-medium text-[#CBD5E1] hover:border-[#00F0FF]/50 hover:text-[#00F0FF] transition-colors whitespace-nowrap cursor-pointer"
            >
              <RotateCcw className="h-3 w-3" />
              Clear Peaks
            </button>
            <button
              type="button"
              aria-pressed={config.showAll}
              onClick={onToggleShowAll}
              className="rounded border border-[#243247] bg-[#0E1624] px-2 py-0.5 font-mono text-[11px] font-medium text-[#CBD5E1] hover:border-[#00F0FF]/50 hover:text-[#00F0FF] transition-colors whitespace-nowrap cursor-pointer"
            >
              {config.showAll ? 'All' : 'Act'}
            </button>
          </div>
        </div>

        <div className="min-w-0 grid grid-cols-1 gap-1 content-start overflow-y-auto pr-0.5 min-h-0">
          {visibleSensors.map((s) => {
            const fillPct = s.active
              ? Math.max(0, Math.min(100, ((s.biasedTempC - 20) / 80) * 100))
              : 0;
            const peakPct = s.peakTempC > 0
              ? Math.max(0, Math.min(100, ((s.peakTempC - 20) / 80) * 100))
              : 0;
            const dispTemp = s.active
              ? SmartCurveEngine.fromInternalCelsius(s.biasedTempC, config.fahrenheit)
              : null;
            const dispPeak = s.peakTempC > 0
              ? SmartCurveEngine.fromInternalCelsius(s.peakTempC, config.fahrenheit)
              : null;
            const barColor = s.ignored ? '#475569' : getHeatColor(s.biasedTempC);
            const trendChar = s.trendDir > 0 ? '▲' : s.trendDir < 0 ? '▼' : '·';
            const trendCls =
              s.trendDir > 0
                ? 'text-[#FF5E6C]'
                : s.trendDir < 0
                  ? 'text-[#00F0FF]'
                  : 'text-[#64748B]';

            return (
              <div
                key={s.index}
                className={`min-w-0 grid grid-cols-[2.15rem_minmax(28px,1fr)_0.65rem_2.15rem_2.25rem_auto] items-center gap-1.5 rounded px-1.5 py-1 text-xs transition-colors ${
                  s.ignored
                    ? 'bg-[#090D14] opacity-55'
                    : s.index === snapshot.iMaxTemp && s.active
                      ? 'bg-[#121C2B] ring-1 ring-[#00F0FF]/30'
                      : 'hover:bg-[#101826]'
                }`}
              >
                <button
                  type="button"
                  onClick={() => onToggleIgnoreSensor(s.name)}
                  title={`Click to ${s.ignored ? 'include' : 'ignore'} sensor ${s.name} (0x${s.ecAddr.toString(16).toUpperCase()})`}
                  className="text-left font-mono text-[11px] font-semibold text-[#E2E8F0] hover:text-[#00F0FF] cursor-pointer truncate"
                >
                  {s.name}
                </button>

                {/* 5-stop spectrum heatmap bar + peak-hold tick */}
                <div className="relative h-2.5 min-w-0 overflow-hidden rounded-sm bg-[#131C2B]">
                  <div
                    className="h-full transition-[width] duration-200"
                    style={{
                      width: `${fillPct}%`,
                      backgroundColor: barColor,
                    }}
                  />
                  {peakPct > 0 && (
                    <div
                      className="absolute top-0 bottom-0 w-0.5 bg-[#F59E0B]"
                      style={{ left: `calc(${peakPct}% - 1px)` }}
                      title={dispPeak !== null ? `Peak: ${dispPeak}${unitSuffix}` : undefined}
                    />
                  )}
                </div>

                {/* Trend Arrow + Live Temp + Persistent Peak Readout */}
                <span className={`text-center font-mono text-[10px] ${trendCls}`}>
                  {trendChar}
                </span>
                <span
                  className="text-right font-mono text-xs font-semibold tabular-nums"
                  style={{ color: s.active ? barColor : '#64748B' }}
                >
                  {dispTemp !== null ? `${dispTemp}°` : '--'}
                </span>
                <span
                  className="text-right font-mono text-[11px] text-[#F59E0B] tabular-nums"
                  title="Session peak-hold temperature"
                >
                  {dispPeak !== null ? `↑${dispPeak}°` : '—'}
                </span>

                {/* Inline Offset Control */}
                <div className="flex items-center rounded border border-[#1E293B] bg-[#070B12] font-mono text-[10px] shrink-0">
                  <button
                    type="button"
                    onClick={() => onAdjustOffset(s.index, -1)}
                    className="px-1 py-0.5 text-[#94A3B8] hover:text-[#00F0FF] cursor-pointer"
                    aria-label={`Decrease offset for ${s.name}`}
                  >
                    -
                  </button>
                  <span className="w-6 text-center text-[#CBD5E1] tabular-nums">
                    {(config.sensorOffsets[s.index]?.offs ?? 0) > 0
                      ? `+${config.sensorOffsets[s.index].offs}`
                      : (config.sensorOffsets[s.index]?.offs ?? 0)}
                    °
                  </span>
                  <button
                    type="button"
                    onClick={() => onAdjustOffset(s.index, 1)}
                    className="px-1 py-0.5 text-[#94A3B8] hover:text-[#00F0FF] cursor-pointer"
                    aria-label={`Increase offset for ${s.name}`}
                  >
                    +
                  </button>
                </div>
              </div>
            );
          })}
        </div>
      </section>
    </aside>
  );
};
