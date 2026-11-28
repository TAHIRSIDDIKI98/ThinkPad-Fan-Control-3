import React, { useEffect } from 'react';
import { AlertTriangle, RotateCcw, ShieldAlert } from 'lucide-react';
import { SmartCurveEngine } from '../engine/smartCurveEngine';
import type { AppConfig, TelemetrySnapshot } from '../engine/types';

interface EmergencyOverlayProps {
  open: boolean;
  config: AppConfig;
  snapshot: TelemetrySnapshot;
  onRestoreBios: () => void;
  onAcknowledge: () => void;
}

export const EmergencyOverlay: React.FC<EmergencyOverlayProps> = ({
  open,
  config,
  snapshot,
  onRestoreBios,
  onAcknowledge,
}) => {
  useEffect(() => {
    if (!open) return;
    const onKeyDown = (e: KeyboardEvent) => {
      if (e.key === 'Escape') {
        onAcknowledge();
      }
    };
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, [open, onAcknowledge]);

  if (!open) return null;

  const dispMax = SmartCurveEngine.fromInternalCelsius(snapshot.maxTempC, config.fahrenheit);
  const unitTag = config.fahrenheit ? '°F' : '°C';

  return (
    <div
      className="fixed inset-0 z-50 flex items-center justify-center bg-black/80 p-4 backdrop-blur-xs"
      role="dialog"
      aria-modal="true"
      aria-labelledby="emergency-title"
    >
      <div className="chamfer-panel emergency-card-flicker w-full max-w-2xl border-2 border-[#FF2A3C] bg-[#0C080D] p-6 text-[#F8FAFC]">
        <div className="mb-4 flex items-start justify-between gap-4 border-b border-[#FF2A3C]/40 pb-3">
          <div className="flex items-center gap-3">
            <ShieldAlert className="h-7 w-7 text-[#FF2A3C] shrink-0" />
            <div>
              <h2 id="emergency-title" className="text-lg font-bold tracking-wide text-[#FF5E6C]">
                EMERGENCY THERMAL / HARDWARE PROTOCOL
              </h2>
              <p className="font-mono text-xs text-[#FCA5A5]">
                {snapshot.emergencyReason || 'SAFETY INTERLOCK TRIPPED'}
              </p>
            </div>
          </div>
          <span className="font-mono text-xs font-semibold text-[#FF5E6C]">ESC TO DISMISS</span>
        </div>

        <div className="mb-4 grid grid-cols-3 gap-3 font-mono text-xs">
          <div className="rounded border border-[#FF2A3C]/30 bg-[#160B10] p-2.5">
            <div className="text-[#94A3B8]">PEAK SENSOR</div>
            <div className="mt-1 text-base font-bold text-[#FF5E6C] tabular-nums">
              {dispMax}
              {unitTag} ({snapshot.sensors[snapshot.iMaxTemp]?.name ?? 'cpu'})
            </div>
          </div>
          <div className="rounded border border-[#FF2A3C]/30 bg-[#160B10] p-2.5">
            <div className="text-[#94A3B8]">FAN 1 TACHOMETER</div>
            <div className="mt-1 text-base font-bold text-[#F8FAFC] tabular-nums">
              {snapshot.fan1Rpm} RPM (0x{snapshot.fan1Ctrl.toString(16).padStart(2, '0')})
            </div>
          </div>
          <div className="rounded border border-[#FF2A3C]/30 bg-[#160B10] p-2.5">
            <div className="text-[#94A3B8]">CRITICAL LIMIT</div>
            <div className="mt-1 text-base font-bold text-[#FBBF24] tabular-nums">
              {config.criticalTempC}
              {unitTag}
            </div>
          </div>
        </div>

        <div className="mb-5">
          <div className="mb-1.5 flex items-center gap-1.5 text-xs font-mono text-[#FCA5A5]">
            <AlertTriangle className="h-3.5 w-3.5" />
            Emergency Event Log
          </div>
          <div className="max-h-44 overflow-y-auto rounded border border-[#FF2A3C]/30 bg-[#070508] p-2.5 font-mono text-[11px] leading-relaxed text-[#FECACA]">
            {snapshot.emergencyLog.length === 0 ? (
              <div>Awaiting emergency telemetry capture...</div>
            ) : (
              snapshot.emergencyLog.map((line, i) => <div key={i}>{line}</div>)
            )}
          </div>
        </div>

        <div className="flex flex-wrap items-center justify-end gap-3">
          <button
            type="button"
            onClick={onAcknowledge}
            className="rounded border border-[#475569] bg-[#1E293B] px-4 py-2 text-xs font-semibold text-[#F1F5F9] hover:bg-[#334155] transition-colors cursor-pointer"
          >
            ACKNOWLEDGE (ESC)
          </button>
          <button
            type="button"
            onClick={onRestoreBios}
            className="chamfer-btn flex items-center gap-2 bg-[#FF2A3C] px-4 py-2 text-xs font-bold text-white hover:bg-[#FF4757] transition-colors cursor-pointer"
          >
            <RotateCcw className="h-3.5 w-3.5" />
            RESTORE BIOS (0x80)
          </button>
        </div>
      </div>
    </div>
  );
};
