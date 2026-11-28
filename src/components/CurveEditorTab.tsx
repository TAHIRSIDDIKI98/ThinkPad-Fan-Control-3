import React, { useEffect, useRef, useState } from 'react';
import { Plus, Trash2, Volume2 } from 'lucide-react';
import { formatFanStopLabel, snapToDiscreteFanStop } from '../engine/ecMemoryMap';
import { SmartCurveEngine } from '../engine/smartCurveEngine';
import type {
  AppConfig,
  SmartLevelPoint,
  TelemetrySnapshot,
  ThermalProfileKind,
  ThinkPadModelProfile,
} from '../engine/types';

interface CurveEditorTabProps {
  config: AppConfig;
  snapshot: TelemetrySnapshot;
  model: ThinkPadModelProfile;
  onApplyThermalProfile: (profile: ThermalProfileKind) => void;
  onToggleDualFanIndependent: () => void;
  onUpdateCurves: (
    smart1: SmartLevelPoint[],
    smart2: SmartLevelPoint[],
    fan2Smart1: SmartLevelPoint[],
    fan2Smart2: SmartLevelPoint[]
  ) => void;
}

const FAN_Y_LEVELS = [0, 1, 2, 3, 4, 5, 6, 7, 64, 128];

function levelToNormY(lvl: number): number {
  const idx = FAN_Y_LEVELS.indexOf(snapToDiscreteFanStop(lvl));
  return idx >= 0 ? idx / (FAN_Y_LEVELS.length - 1) : 0;
}

function normYToLevel(normY: number): number {
  const idx = Math.max(
    0,
    Math.min(FAN_Y_LEVELS.length - 1, Math.round(normY * (FAN_Y_LEVELS.length - 1)))
  );
  return FAN_Y_LEVELS[idx];
}

export const CurveEditorTab: React.FC<CurveEditorTabProps> = ({
  config,
  snapshot,
  model,
  onApplyThermalProfile,
  onToggleDualFanIndependent,
  onUpdateCurves,
}) => {
  const [editingCurve, setEditingCurve] = useState<'sm1' | 'sm2' | 'f2sm1' | 'f2sm2'>('sm1');
  const [draggingIdx, setDraggingIdx] = useState<number | null>(null);
  const svgRef = useRef<SVGSVGElement | null>(null);

  useEffect(() => {
    if ((!config.dualFanIndependent || model.fanCount < 2) && editingCurve.startsWith('f2')) {
      setEditingCurve('sm1');
      setDraggingIdx(null);
    }
  }, [config.dualFanIndependent, model.fanCount, editingCurve]);

  const activeCurve: SmartLevelPoint[] =
    editingCurve === 'sm1'
      ? config.smartLevels1
      : editingCurve === 'sm2'
        ? config.smartLevels2
        : editingCurve === 'f2sm1'
          ? config.fan2SmartLevels1
          : config.fan2SmartLevels2;

  const setActiveCurve = (next: SmartLevelPoint[]): SmartLevelPoint[] => {
    const sorted = [...next].sort((a, b) => a.tempC - b.tempC);
    onUpdateCurves(
      editingCurve === 'sm1' ? sorted : config.smartLevels1,
      editingCurve === 'sm2' ? sorted : config.smartLevels2,
      editingCurve === 'f2sm1' ? sorted : config.fan2SmartLevels1,
      editingCurve === 'f2sm2' ? sorted : config.fan2SmartLevels2
    );
    return sorted;
  };

  const tMin = config.fahrenheit ? 85 : 30;
  const tMax = config.fahrenheit ? 220 : 105;
  const padL = 48;
  const padR = 18;
  const padT = 16;
  const padB = 28;
  const w = 600;
  const h = 252;
  const plotW = w - padL - padR;
  const plotH = h - padT - padB;

  const tempToX = (t: number) =>
    padL + Math.max(0, Math.min(1, (t - tMin) / (tMax - tMin))) * plotW;
  const levelToY = (lvl: number) => padT + (1 - levelToNormY(lvl)) * plotH;

  const handleSvgPointerMove = (e: React.PointerEvent<SVGSVGElement>) => {
    if (draggingIdx === null || !svgRef.current || draggingIdx >= activeCurve.length) return;
    const rect = svgRef.current.getBoundingClientRect();
    if (rect.width <= 0 || rect.height <= 0) return;
    const relX = ((e.clientX - rect.left) / rect.width) * w;
    const relY = ((e.clientY - rect.top) / rect.height) * h;

    const normX = Math.max(0, Math.min(1, (relX - padL) / plotW));
    const normY = Math.max(0, Math.min(1, 1 - (relY - padT) / plotH));

    const newTemp = Math.round(tMin + normX * (tMax - tMin));
    const newLvl = normYToLevel(normY);

    const movedPoint = { ...activeCurve[draggingIdx], tempC: newTemp, fanLevel: newLvl };
    const updated = activeCurve.map((pt, i) => (i === draggingIdx ? movedPoint : pt));
    const sorted = setActiveCurve(updated);
    const nextIdx = sorted.indexOf(movedPoint);
    if (nextIdx >= 0 && nextIdx !== draggingIdx) {
      setDraggingIdx(nextIdx);
    }
  };

  const stepPath = (() => {
    if (activeCurve.length === 0) return '';
    const sorted = [...activeCurve].sort((a, b) => a.tempC - b.tempC);
    const pts: string[] = [];
    pts.push(`M ${tempToX(tMin).toFixed(1)} ${levelToY(sorted[0].fanLevel).toFixed(1)}`);
    for (let i = 0; i < sorted.length; i++) {
      const x = tempToX(sorted[i].tempC);
      const y = levelToY(sorted[i].fanLevel);
      if (i > 0) {
        const prevY = levelToY(sorted[i - 1].fanLevel);
        pts.push(`L ${x.toFixed(1)} ${prevY.toFixed(1)}`);
      }
      pts.push(`L ${x.toFixed(1)} ${y.toFixed(1)}`);
    }
    pts.push(`L ${tempToX(tMax).toFixed(1)} ${levelToY(sorted[sorted.length - 1].fanLevel).toFixed(1)}`);
    return pts.join(' ');
  })();

  const liveTemp = SmartCurveEngine.fromInternalCelsius(
    editingCurve.startsWith('f2') ? snapshot.fan2TargetTempC : snapshot.fan1TargetTempC,
    config.fahrenheit
  );
  const liveX = tempToX(liveTemp);
  const exitX = tempToX(config.manModeExit);

  const profiles: { kind: ThermalProfileKind; dba: number }[] = [
    { kind: 'Whisper', dba: model.whisperDba },
    { kind: 'Balanced', dba: model.balancedDba },
    { kind: 'Performance', dba: model.perfDba },
  ];

  const adjustRow = (idx: number, patch: Partial<SmartLevelPoint>) => {
    const next = activeCurve.map((pt, i) => (i === idx ? { ...pt, ...patch } : pt));
    setActiveCurve(next);
  };

  const addStep = () => {
    const last = activeCurve[activeCurve.length - 1];
    const nextTemp = Math.min(tMax - 2, (last ? last.tempC : tMin + 15) + (config.fahrenheit ? 8 : 5));
    setActiveCurve([...activeCurve, { tempC: nextTemp, fanLevel: 7, hystUp: 0, hystDown: 2 }]);
  };

  return (
    <div className="min-w-0 grid grid-cols-1 gap-3">
      {/* Top Curve Preset & Target Bar */}
      <div className="min-w-0 flex flex-wrap items-center justify-between gap-2.5 rounded border border-[#192334] bg-[#0B1019] p-2.5">
        <div className="flex flex-wrap items-center gap-2 min-w-0">
          {profiles.map(({ kind, dba }) => (
            <button
              key={kind}
              type="button"
              aria-pressed={config.thermalProfile === kind}
              onClick={() => onApplyThermalProfile(kind)}
              className={`flex items-center gap-1.5 rounded border px-3 py-1.5 text-xs font-medium transition-colors whitespace-nowrap shrink-0 cursor-pointer ${
                config.thermalProfile === kind
                  ? 'border-[#00F0FF] bg-[#00F0FF]/15 text-[#00F0FF]'
                  : 'border-[#1E293B] bg-[#0E1624] text-[#CBD5E1] hover:border-[#334155]'
              }`}
            >
              <Volume2 className="h-3.5 w-3.5" />
              {kind} · ~{dba} dBA
            </button>
          ))}
        </div>

        <div className="flex flex-wrap items-center gap-2 min-w-0 max-w-full">
          <div className="flex flex-wrap items-center rounded border border-[#1E293B] bg-[#070B12] p-0.5 text-xs max-w-full">
            <button
              type="button"
              onClick={() => setEditingCurve('sm1')}
              className={`px-2.5 py-1 rounded-sm cursor-pointer whitespace-nowrap ${
                editingCurve === 'sm1' ? 'bg-[#00F0FF]/20 text-[#00F0FF] font-semibold' : 'text-[#94A3B8]'
              }`}
            >
              SM1 ({config.menuLabelSm1})
            </button>
            <button
              type="button"
              onClick={() => setEditingCurve('sm2')}
              className={`px-2.5 py-1 rounded-sm cursor-pointer whitespace-nowrap ${
                editingCurve === 'sm2' ? 'bg-[#00F0FF]/20 text-[#00F0FF] font-semibold' : 'text-[#94A3B8]'
              }`}
            >
              SM2 ({config.menuLabelSm2})
            </button>
            {config.dualFanIndependent && model.fanCount >= 2 && (
              <>
                <button
                  type="button"
                  onClick={() => setEditingCurve('f2sm1')}
                  className={`px-2.5 py-1 rounded-sm cursor-pointer whitespace-nowrap ${
                    editingCurve === 'f2sm1'
                      ? 'bg-[#F59E0B]/20 text-[#FBBF24] font-semibold'
                      : 'text-[#94A3B8]'
                  }`}
                >
                  Fan 2 SM1
                </button>
                <button
                  type="button"
                  onClick={() => setEditingCurve('f2sm2')}
                  className={`px-2.5 py-1 rounded-sm cursor-pointer whitespace-nowrap ${
                    editingCurve === 'f2sm2'
                      ? 'bg-[#F59E0B]/20 text-[#FBBF24] font-semibold'
                      : 'text-[#94A3B8]'
                  }`}
                >
                  Fan 2 SM2
                </button>
              </>
            )}
          </div>

          {model.fanCount >= 2 && (
            <button
              type="button"
              onClick={onToggleDualFanIndependent}
              disabled={!model.independentDualFanControl}
              title={
                model.independentDualFanControl
                  ? 'Enable independent EC 0x31 Fan 2 thermal curve'
                  : 'This model uses unified EC fan control'
              }
              className={`rounded border px-2.5 py-1.5 text-xs font-medium whitespace-nowrap shrink-0 cursor-pointer disabled:opacity-45 disabled:cursor-not-allowed ${
                config.dualFanIndependent
                  ? 'border-[#F59E0B]/60 bg-[#F59E0B]/15 text-[#FBBF24]'
                  : 'border-[#1E293B] bg-[#0E1624] text-[#94A3B8]'
              }`}
            >
              Fan 1/2 Independent: {config.dualFanIndependent ? 'ON' : 'OFF'}
            </button>
          )}
        </div>
      </div>

      {/* Responsive CSS Grid: Side-by-side on wide desktops, stacked on compact displays */}
      <div className="min-w-0 grid grid-cols-1 xl:grid-cols-[minmax(0,1.02fr)_minmax(430px,0.98fr)] items-start gap-3">
      {/* Interactive Step Curve SVG Chart */}
      <div className="min-w-0 rounded border border-[#192334] bg-[#0B1019] p-3">
        <div className="mb-2 flex flex-wrap items-center justify-between gap-1.5 text-xs text-[#94A3B8]">
          <span>Interactive Step Curve (drag breakpoints to tune °{config.fahrenheit ? 'F' : 'C'} / EC level)</span>
          <span className="font-mono text-[#00F0FF] tabular-nums">
            Live Probe: {liveTemp}°{config.fahrenheit ? 'F' : 'C'} · ManModeExit: {config.manModeExit}°
          </span>
        </div>
        <svg
          ref={svgRef}
          viewBox={`0 0 ${w} ${h}`}
          className="w-full select-none touch-none rounded bg-[#070A10]"
          onPointerMove={handleSvgPointerMove}
          onPointerUp={() => setDraggingIdx(null)}
          onPointerCancel={() => setDraggingIdx(null)}
          onPointerLeave={() => setDraggingIdx(null)}
        >
          {/* Horizontal grid lines */}
          {FAN_Y_LEVELS.map((lvl) => {
            const y = levelToY(lvl);
            return (
              <g key={lvl}>
                <line x1={padL} y1={y} x2={w - padR} y2={y} stroke="#141E2E" strokeWidth="1" />
                <text
                  x={padL - 8}
                  y={y + 3.5}
                  textAnchor="end"
                  className="fill-[#64748B] font-mono text-[10px]"
                >
                  {formatFanStopLabel(lvl)}
                </text>
              </g>
            );
          })}

          {/* Temperature ticks */}
          {[0, 0.25, 0.5, 0.75, 1].map((frac) => {
            const t = Math.round(tMin + frac * (tMax - tMin));
            const x = tempToX(t);
            return (
              <g key={t}>
                <line x1={x} y1={padT} x2={x} y2={h - padB} stroke="#141E2E" strokeWidth="1" />
                <text
                  x={x}
                  y={h - 10}
                  textAnchor="middle"
                  className="fill-[#64748B] font-mono text-[10px]"
                >
                  {t}°
                </text>
              </g>
            );
          })}

          {/* Hysteresis deadband shading */}
          {activeCurve.map((pt, i) => {
            const x1 = tempToX(pt.tempC - pt.hystDown);
            const x2 = tempToX(pt.tempC + pt.hystUp);
            const y = levelToY(pt.fanLevel);
            if (x2 <= x1) return null;
            return (
              <rect
                key={`hyst-${i}`}
                x={x1}
                y={Math.max(padT, y - 6)}
                width={x2 - x1}
                height={12}
                fill="#00F0FF"
                fillOpacity={0.14}
              />
            );
          })}

          {/* ManModeExit vertical dashed line */}
          <line
            x1={exitX}
            y1={padT}
            x2={exitX}
            y2={h - padB}
            stroke="#FF2A3C"
            strokeDasharray="4 4"
            strokeWidth="1.5"
          />

          {/* Live Thermal Probe Cursor */}
          <line
            x1={liveX}
            y1={padT}
            x2={liveX}
            y2={h - padB}
            stroke="#10B981"
            strokeWidth="1.5"
          />

          {/* Step curve polyline */}
          {stepPath && (
            <path
              d={stepPath}
              fill="none"
              stroke={editingCurve.startsWith('f2') ? '#F59E0B' : '#00F0FF'}
              strokeWidth="2.5"
            />
          )}

          {/* Draggable Breakpoints */}
          {activeCurve.map((pt, i) => {
            const cx = tempToX(pt.tempC);
            const cy = levelToY(pt.fanLevel);
            return (
              <g
                key={i}
                className="cursor-grab active:cursor-grabbing"
                onPointerDown={(e) => {
                  e.stopPropagation();
                  e.currentTarget.setPointerCapture?.(e.pointerId);
                  setDraggingIdx(i);
                }}
              >
                <circle
                  cx={cx}
                  cy={cy}
                  r={draggingIdx === i ? 7 : 5.5}
                  fill="#070A10"
                  stroke={editingCurve.startsWith('f2') ? '#F59E0B' : '#00F0FF'}
                  strokeWidth="2.5"
                />
              </g>
            );
          })}
        </svg>
      </div>

      {/* Editable Breakpoints Table */}
      <div className="min-w-0 rounded border border-[#192334] bg-[#0B1019] p-3">
        <div className="mb-2 flex items-center justify-between gap-2">
          <h3 className="text-xs font-semibold text-[#E2E8F0]">Curve Breakpoints & Hysteresis</h3>
          <button
            type="button"
            onClick={addStep}
            className="flex items-center gap-1 rounded border border-[#243247] bg-[#0E1624] px-2.5 py-1 text-xs font-medium text-[#00F0FF] hover:bg-[#132035] cursor-pointer shrink-0"
          >
            <Plus className="h-3.5 w-3.5" />
            Add Step
          </button>
        </div>

        <div className="min-w-0 overflow-x-auto">
          <table className="w-full text-left font-mono text-xs">
            <thead>
              <tr className="border-b border-[#192334] text-[#64748B]">
                <th className="py-1.5 pr-2">Step</th>
                <th className="py-1.5 pr-2">Thresh ({config.fahrenheit ? '°F' : '°C'})</th>
                <th className="py-1.5 pr-2">EC Level</th>
                <th className="py-1.5 pr-2">Up</th>
                <th className="py-1.5 pr-2">Down</th>
                <th className="py-1.5 text-right">Del</th>
              </tr>
            </thead>
            <tbody className="divide-y divide-[#131C2B]">
              {activeCurve.map((pt, i) => (
                <tr key={i} className="hover:bg-[#101826]">
                  <td className="py-1.5 pr-3 text-[#94A3B8]">#{i + 1}</td>
                  <td className="py-1.5 pr-3">
                    <div className="inline-flex items-center gap-1">
                      <button
                        type="button"
                        aria-label={`Decrease threshold temperature for step ${i + 1}`}
                        onClick={() => adjustRow(i, { tempC: Math.max(tMin, pt.tempC - 1) })}
                        className="rounded border border-[#243247] px-1.5 py-0.5 text-[#94A3B8] hover:text-white cursor-pointer"
                      >
                        -
                      </button>
                      <span className="w-10 text-center text-[#F1F5F9] tabular-nums">{pt.tempC}°</span>
                      <button
                        type="button"
                        aria-label={`Increase threshold temperature for step ${i + 1}`}
                        onClick={() => adjustRow(i, { tempC: Math.min(tMax, pt.tempC + 1) })}
                        className="rounded border border-[#243247] px-1.5 py-0.5 text-[#94A3B8] hover:text-white cursor-pointer"
                      >
                        +
                      </button>
                    </div>
                  </td>
                  <td className="py-1.5 pr-3">
                    <select
                      aria-label={`EC fan level for step ${i + 1}`}
                      value={snapToDiscreteFanStop(pt.fanLevel)}
                      onChange={(e) =>
                        adjustRow(i, { fanLevel: Number.parseInt(e.target.value, 10) })
                      }
                      className="rounded border border-[#243247] bg-[#070B12] px-2 py-0.5 text-[#00F0FF] cursor-pointer"
                    >
                      {FAN_Y_LEVELS.map((lvl) => (
                        <option key={lvl} value={lvl}>
                          {formatFanStopLabel(lvl)} ({lvl})
                        </option>
                      ))}
                    </select>
                  </td>
                  <td className="py-1.5 pr-3">
                    <div className="inline-flex items-center gap-1">
                      <button
                        type="button"
                        aria-label={`Decrease hyst up for step ${i + 1}`}
                        onClick={() => adjustRow(i, { hystUp: Math.max(0, pt.hystUp - 1) })}
                        className="rounded border border-[#243247] px-1.5 py-0.5 text-[#94A3B8] hover:text-white cursor-pointer"
                      >
                        -
                      </button>
                      <span className="w-6 text-center tabular-nums">{pt.hystUp}</span>
                      <button
                        type="button"
                        aria-label={`Increase hyst up for step ${i + 1}`}
                        onClick={() => adjustRow(i, { hystUp: Math.min(10, pt.hystUp + 1) })}
                        className="rounded border border-[#243247] px-1.5 py-0.5 text-[#94A3B8] hover:text-white cursor-pointer"
                      >
                        +
                      </button>
                    </div>
                  </td>
                  <td className="py-1.5 pr-3">
                    <div className="inline-flex items-center gap-1">
                      <button
                        type="button"
                        aria-label={`Decrease hyst down for step ${i + 1}`}
                        onClick={() => adjustRow(i, { hystDown: Math.max(0, pt.hystDown - 1) })}
                        className="rounded border border-[#243247] px-1.5 py-0.5 text-[#94A3B8] hover:text-white cursor-pointer"
                      >
                        -
                      </button>
                      <span className="w-6 text-center tabular-nums">{pt.hystDown}</span>
                      <button
                        type="button"
                        aria-label={`Increase hyst down for step ${i + 1}`}
                        onClick={() => adjustRow(i, { hystDown: Math.min(15, pt.hystDown + 1) })}
                        className="rounded border border-[#243247] px-1.5 py-0.5 text-[#94A3B8] hover:text-white cursor-pointer"
                      >
                        +
                      </button>
                    </div>
                  </td>
                  <td className="py-1.5 text-right">
                    <button
                      type="button"
                      disabled={activeCurve.length <= 2}
                      onClick={() => setActiveCurve(activeCurve.filter((_, idx) => idx !== i))}
                      className="rounded p-1 text-[#94A3B8] hover:text-[#FF5E6C] disabled:opacity-30 cursor-pointer disabled:cursor-not-allowed"
                      aria-label={`Remove step ${i + 1}`}
                    >
                      <Trash2 className="h-3.5 w-3.5" />
                    </button>
                  </td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </div>
      </div>
    </div>
  );
};
