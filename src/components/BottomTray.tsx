import React from 'react';
import { FileText, Table } from 'lucide-react';
import { SmartCurveEngine } from '../engine/smartCurveEngine';
import type { AppConfig, TelemetrySnapshot } from '../engine/types';

export interface FrameBudgetSnapshot {
  fps: number;
  lastFrameMs: number;
  droppedFrames: number;
}

interface BottomTrayProps {
  config: AppConfig;
  snapshot: TelemetrySnapshot;
  frameBudget: FrameBudgetSnapshot;
  onToggleLog2File: () => void;
  onToggleLog2Csv: () => void;
}

function buildSparkPath(values: number[], minVal: number, maxVal: number, w: number, h: number): string {
  if (values.length < 2) return '';
  const span = Math.max(1, maxVal - minVal);
  return values
    .map((v, i) => {
      const x = (i / Math.max(1, values.length - 1)) * w;
      const y = h - Math.max(0, Math.min(1, (v - minVal) / span)) * (h - 6) - 3;
      return `${i === 0 ? 'M' : 'L'} ${x.toFixed(1)} ${y.toFixed(1)}`;
    })
    .join(' ');
}

export const BottomTray: React.FC<BottomTrayProps> = ({
  config,
  snapshot,
  frameBudget,
  onToggleLog2File,
  onToggleLog2Csv,
}) => {
  const w = 360;
  const h = 64;
  const tempPath = buildSparkPath(snapshot.tempHistory, 25, 100, w, h);
  const f1Path = buildSparkPath(snapshot.fan1RpmHistory, 0, 5500, w, h);
  const f2Path = buildSparkPath(snapshot.fan2RpmHistory, 0, 5500, w, h);
  const dispMax = SmartCurveEngine.fromInternalCelsius(snapshot.maxTempC, config.fahrenheit);

  return (
    <footer className="min-w-0 border-t border-[#1A2433] bg-[#080B11] px-3 sm:px-4 py-2">
      <div className="grid grid-cols-1 gap-2.5 md:grid-cols-12 min-w-0">
        {/* 60-Sample Multi-Trace Sparkline */}
        <div className="min-w-0 md:col-span-5 lg:col-span-4 grid grid-cols-[minmax(0,1fr)] grid-rows-[auto_1fr] rounded border border-[#192334] bg-[#0B1019] p-2">
          <div className="mb-1 flex items-center justify-between gap-2 font-mono text-[10px] text-[#94A3B8] min-w-0">
            <span className="truncate">60-SAMPLE TELEMETRY TRACE</span>
            <span className="tabular-nums text-[#E2E8F0] shrink-0">
              Peak {dispMax}°{config.fahrenheit ? 'F' : 'C'} · F1 {snapshot.fan1Rpm}
            </span>
          </div>
          <svg viewBox={`0 0 ${w} ${h}`} className="h-11 w-full rounded bg-[#070A10]">
            {f1Path && <path d={f1Path} fill="none" stroke="#00F0FF" strokeWidth="1.5" opacity={0.75} />}
            {f2Path && <path d={f2Path} fill="none" stroke="#10B981" strokeWidth="1.2" opacity={0.65} />}
            {tempPath && <path d={tempPath} fill="none" stroke="#F59E0B" strokeWidth="2" />}
          </svg>
        </div>

        {/* Diagnostic Log Stream & Frame Budget */}
        <div className="min-w-0 md:col-span-7 lg:col-span-8 grid grid-cols-[minmax(0,1fr)] grid-rows-[auto_1fr] rounded border border-[#192334] bg-[#0B1019] p-2">
          <div className="mb-1 flex flex-wrap items-center justify-between gap-2 text-[11px] min-w-0">
            <span className="min-w-0 flex-1 basis-[200px] font-mono text-[#CBD5E1] truncate">
              {snapshot.statusLine || 'Initializing...'}
            </span>
            <div className="flex flex-wrap items-center gap-1.5 sm:gap-2 shrink-0">
              <span
                className="font-mono text-[11px] text-[#64748B] tabular-nums"
                title="Browser render frame budget monitor"
              >
                {frameBudget.fps.toFixed(1)} FPS · {frameBudget.lastFrameMs.toFixed(1)}ms ·{' '}
                {frameBudget.droppedFrames} drops
              </span>
              <button
                type="button"
                aria-pressed={config.log2File}
                onClick={onToggleLog2File}
                className={`flex items-center gap-1 rounded border px-2 py-0.5 font-mono text-[10px] cursor-pointer ${
                  config.log2File
                    ? 'border-[#00F0FF]/50 bg-[#00F0FF]/10 text-[#00F0FF]'
                    : 'border-[#243247] text-[#94A3B8]'
                }`}
              >
                <FileText className="h-3 w-3" />
                Log2File
              </button>
              <button
                type="button"
                aria-pressed={config.log2Csv}
                onClick={onToggleLog2Csv}
                className={`flex items-center gap-1 rounded border px-2 py-0.5 font-mono text-[10px] cursor-pointer ${
                  config.log2Csv
                    ? 'border-[#10B981]/50 bg-[#10B981]/10 text-[#34D399]'
                    : 'border-[#243247] text-[#94A3B8]'
                }`}
              >
                <Table className="h-3 w-3" />
                Log2Csv
              </button>
            </div>
          </div>

          <div className="h-11 min-w-0 overflow-y-auto overflow-x-hidden rounded bg-[#070A10] px-2 py-1 font-mono text-[11px] leading-snug text-[#94A3B8]">
            {snapshot.logs.slice(-12).map((line, i) => (
              <div
                key={i}
                className={`break-words ${line.includes('[EMERGENCY]') ? 'text-[#FF5E6C]' : ''}`}
              >
                {line}
              </div>
            ))}
          </div>
        </div>
      </div>
    </footer>
  );
};
