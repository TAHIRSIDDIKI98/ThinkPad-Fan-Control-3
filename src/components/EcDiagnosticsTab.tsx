import React from 'react';
import { Bluetooth, Cpu, Flame, Laptop, ShieldAlert, ZapOff } from 'lucide-react';
import { getMemoryMapForProfile } from '../engine/ecMemoryMap';
import type { AppConfig, TelemetrySnapshot, ThinkPadModelProfile } from '../engine/types';

interface EcDiagnosticsTabProps {
  config: AppConfig;
  snapshot: TelemetrySnapshot;
  model: ThinkPadModelProfile;
  fanStalled: boolean;
  onToggleSandbox: () => void;
  onInjectReadError: () => void;
  onToggleFanStall: () => void;
  onToggleLidClosed: () => void;
  onToggleBluetooth: () => void;
  onToggleUseTwr: () => void;
  onSetWorkload: (cpuPct: number, gpuPct: number, ambientC: number) => void;
}

function hex8(v: number): string {
  return `0x${(v & 0xff).toString(16).toUpperCase().padStart(2, '0')}`;
}

export const EcDiagnosticsTab: React.FC<EcDiagnosticsTabProps> = ({
  config,
  snapshot,
  model,
  fanStalled,
  onToggleSandbox,
  onInjectReadError,
  onToggleFanStall,
  onToggleLidClosed,
  onToggleBluetooth,
  onToggleUseTwr,
  onSetWorkload,
}) => {
  const ecMap = getMemoryMapForProfile(model);
  const f1Lsb = snapshot.fan1Rpm & 0xff;
  const f1Msb = (snapshot.fan1Rpm >> 8) & 0xff;

  const f2Lsb = snapshot.fan2Rpm & 0xff;
  const f2Msb = (snapshot.fan2Rpm >> 8) & 0xff;

  const registers = [
    { addr: '0x2F', name: 'FAN_CTRL (F1)', hex: hex8(snapshot.fan1Ctrl), desc: '0..7, 0x40 MAX, 0x80 BIOS' },
    { addr: '0x31', name: 'FAN_SELECT', hex: model.fanCount >= 2 ? '0x00 / 0x01' : '0x00', desc: ecMap.supportsDualFanSwitch ? 'Dual-fan selector active' : 'Single-fan chassis' },
    { addr: '0x84', name: 'TACHO_LSB', hex: hex8(f1Lsb), desc: `Low byte (${f1Lsb})` },
    { addr: '0x85', name: 'TACHO_MSB', hex: hex8(f1Msb), desc: `Decoded F1 ${snapshot.fan1Rpm} RPM` },
    ...(model.fanCount >= 2
      ? [
          {
            addr: '0x31:1',
            name: 'FAN2_TACHO',
            hex: `${hex8(f2Msb)}${hex8(f2Lsb).slice(2)}`,
            desc: `Ctrl ${hex8(snapshot.fan2Ctrl)} · Decoded F2 ${snapshot.fan2Rpm} RPM`,
          },
        ]
      : []),
    ...snapshot.sensors.map((s) => ({
      addr: hex8(s.ecAddr),
      name: s.name.toUpperCase(),
      hex: s.active ? hex8(s.rawTempC) : '0x00',
      desc: s.active ? `${s.rawTempC} °C raw (bias ${s.appliedOffset >= 0 ? `+${s.appliedOffset}` : s.appliedOffset}°)` : 'Inactive / phantom',
    })),
  ];

  return (
    <div className="min-w-0 grid grid-cols-1 gap-4 xl:grid-cols-2">
      {/* Virtual EC & Fault Injection Simulator */}
      <div className="min-w-0 space-y-4 rounded border border-[#192334] bg-[#0B1019] p-3.5">
        <div className="flex flex-wrap items-center justify-between gap-2 border-b border-[#192334] pb-2.5">
          <div>
            <h3 className="text-xs font-semibold text-[#F1F5F9]">Thermal Workload & Safety Fault Simulator</h3>
            <p className="font-mono text-[11px] text-[#94A3B8]">
              {ecMap.mapLabel} · Read Errors: {snapshot.readErrorCount}/{config.maxReadErrors}
            </p>
          </div>
          <button
            type="button"
            onClick={onToggleSandbox}
            className={`rounded border px-2.5 py-1 font-mono text-xs font-semibold cursor-pointer ${
              snapshot.sandboxActive
                ? 'border-[#00F0FF] bg-[#00F0FF]/15 text-[#00F0FF]'
                : 'border-[#334155] bg-[#111827] text-[#94A3B8]'
            }`}
          >
            Sandbox: {snapshot.sandboxActive ? 'ON' : 'PAUSED'}
          </button>
        </div>

        {/* Presets */}
        <div className="flex flex-wrap items-center gap-2">
          <button
            type="button"
            onClick={() => onSetWorkload(15, 5, 23)}
            className="rounded border border-[#243247] bg-[#0E1624] px-3 py-1.5 text-xs font-medium text-[#CBD5E1] hover:border-[#00F0FF]/60 hover:text-[#00F0FF] cursor-pointer"
          >
            Idle (15%)
          </button>
          <button
            type="button"
            onClick={() => onSetWorkload(80, 45, 25)}
            className="rounded border border-[#243247] bg-[#0E1624] px-3 py-1.5 text-xs font-medium text-[#FBBF24] hover:border-[#F59E0B]/60 cursor-pointer"
          >
            Compile (80%)
          </button>
          <button
            type="button"
            onClick={() => onSetWorkload(100, 100, 36)}
            className="flex items-center gap-1 rounded border border-[#FF2A3C]/50 bg-[#1B0C11] px-3 py-1.5 text-xs font-semibold text-[#FF5E6C] hover:bg-[#FF2A3C]/20 cursor-pointer"
          >
            <Flame className="h-3.5 w-3.5" />
            Stress (100%)
          </button>
        </div>

        {/* Sliders */}
        <div className="space-y-3 font-mono text-xs">
          <div>
            <div className="mb-1 flex justify-between text-[#CBD5E1]">
              <span>CPU Load</span>
              <span className="tabular-nums text-[#00F0FF]">{snapshot.simCpuLoadPct}%</span>
            </div>
            <input
              type="range"
              aria-label="Simulated CPU Load Percentage"
              min={0}
              max={100}
              value={snapshot.simCpuLoadPct}
              onChange={(e) =>
                onSetWorkload(
                  Number.parseInt(e.target.value, 10),
                  snapshot.simGpuLoadPct,
                  snapshot.simAmbientC
                )
              }
              className="w-full accent-[#00F0FF] cursor-pointer"
            />
          </div>

          <div>
            <div className="mb-1 flex justify-between text-[#CBD5E1]">
              <span>dGPU Load</span>
              <span className="tabular-nums text-[#FBBF24]">{snapshot.simGpuLoadPct}%</span>
            </div>
            <input
              type="range"
              aria-label="Simulated dGPU Load Percentage"
              min={0}
              max={100}
              value={snapshot.simGpuLoadPct}
              onChange={(e) =>
                onSetWorkload(
                  snapshot.simCpuLoadPct,
                  Number.parseInt(e.target.value, 10),
                  snapshot.simAmbientC
                )
              }
              className="w-full accent-[#F59E0B] cursor-pointer"
            />
          </div>

          <div>
            <div className="mb-1 flex justify-between text-[#CBD5E1]">
              <span>Ambient Intake</span>
              <span className="tabular-nums text-[#10B981]">{snapshot.simAmbientC} °C</span>
            </div>
            <input
              type="range"
              aria-label="Simulated Ambient Intake Temperature"
              min={15}
              max={40}
              value={snapshot.simAmbientC}
              onChange={(e) =>
                onSetWorkload(
                  snapshot.simCpuLoadPct,
                  snapshot.simGpuLoadPct,
                  Number.parseInt(e.target.value, 10)
                )
              }
              className="w-full accent-[#10B981] cursor-pointer"
            />
          </div>
        </div>

        {/* Fault & Hardware Interlock Buttons */}
        <div className="grid grid-cols-1 sm:grid-cols-2 gap-2 pt-1">
          <button
            type="button"
            onClick={onInjectReadError}
            className="flex items-center justify-center gap-1.5 rounded border border-[#243247] bg-[#0E1624] px-3 py-2 text-xs font-medium text-[#FCA5A5] hover:border-[#FF2A3C]/60 cursor-pointer"
          >
            <ZapOff className="h-3.5 w-3.5" />
            EC Error (+1)
          </button>
          <button
            type="button"
            onClick={onToggleFanStall}
            className={`flex items-center justify-center gap-1.5 rounded border px-3 py-2 text-xs font-medium cursor-pointer ${
              fanStalled
                ? 'border-[#FF2A3C] bg-[#FF2A3C]/20 text-[#FF5E6C]'
                : 'border-[#243247] bg-[#0E1624] text-[#CBD5E1] hover:border-[#FF2A3C]/60'
            }`}
          >
            <ShieldAlert className="h-3.5 w-3.5" />
            Fan Stall: {fanStalled ? 'ON' : 'OFF'}
          </button>
          <button
            type="button"
            onClick={onToggleLidClosed}
            className={`flex items-center justify-center gap-1.5 rounded border px-3 py-2 text-xs font-medium cursor-pointer ${
              snapshot.isLidClosed
                ? 'border-[#F59E0B] bg-[#F59E0B]/15 text-[#FBBF24]'
                : 'border-[#243247] bg-[#0E1624] text-[#CBD5E1]'
            }`}
          >
            <Laptop className="h-3.5 w-3.5" />
            Lid: {snapshot.isLidClosed ? 'CLOSED (0x80)' : 'OPEN'}
          </button>
          <button
            type="button"
            onClick={onToggleBluetooth}
            className={`flex items-center justify-center gap-1.5 rounded border px-3 py-2 text-xs font-medium cursor-pointer ${
              snapshot.bluetoothEnabled
                ? 'border-[#00F0FF]/50 bg-[#00F0FF]/10 text-[#00F0FF]'
                : 'border-[#243247] bg-[#0E1624] text-[#94A3B8]'
            }`}
          >
            <Bluetooth className="h-3.5 w-3.5" />
            BT EC: {snapshot.bluetoothEnabled ? 'ON' : 'OFF'}
          </button>
        </div>

        <div className="flex flex-wrap items-center justify-between gap-2 rounded border border-[#192334] bg-[#080C12] px-3 py-2 text-xs">
          <div className="flex items-center gap-2 text-[#CBD5E1] min-w-0">
            <Cpu className="h-3.5 w-3.5 text-[#00F0FF] shrink-0" />
            <span>UseTWR (ThinkPad Row-Transfer 0x1610..0x161F)</span>
          </div>
          <button
            type="button"
            onClick={onToggleUseTwr}
            className={`rounded px-2.5 py-0.5 font-mono text-xs font-semibold cursor-pointer shrink-0 ${
              config.useTwr
                ? 'bg-[#00F0FF]/20 text-[#00F0FF]'
                : 'bg-[#111827] text-[#94A3B8]'
            }`}
          >
            UseTWR={config.useTwr ? '1' : '0'}
          </button>
        </div>
      </div>

      {/* Live EC Register Map Hex Table */}
      <div className="min-w-0 rounded border border-[#192334] bg-[#0B1019] p-3.5">
        <div className="mb-2 flex flex-wrap items-center justify-between gap-2 border-b border-[#192334] pb-2">
          <h3 className="text-xs font-semibold text-[#F1F5F9]">ThinkPad EC Register Map</h3>
          <span className="font-mono text-[11px] text-[#64748B]">
            Ports 0x{ecMap.cmdPort.toString(16).toUpperCase()} / 0x{ecMap.dataPort.toString(16).toUpperCase()}
          </span>
        </div>
        <div className="max-h-[400px] overflow-auto">
          <table className="w-full text-left font-mono text-xs">
            <thead>
              <tr className="border-b border-[#192334] text-[#64748B]">
                <th className="py-1.5 pr-3">Reg</th>
                <th className="py-1.5 pr-3">Symbol</th>
                <th className="py-1.5 pr-3">Hex</th>
                <th className="py-1.5">Decoded Telemetry</th>
              </tr>
            </thead>
            <tbody className="divide-y divide-[#131C2B]">
              {registers.map((r) => (
                <tr key={r.addr} className="hover:bg-[#101826]">
                  <td className="py-1 pr-3 text-[#00F0FF]">{r.addr}</td>
                  <td className="py-1 pr-3 text-[#E2E8F0]">{r.name}</td>
                  <td className="py-1 pr-3 font-semibold text-[#FBBF24] tabular-nums">{r.hex}</td>
                  <td className="py-1 text-[#94A3B8]">{r.desc}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </div>
    </div>
  );
};
