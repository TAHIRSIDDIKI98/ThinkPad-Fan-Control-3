import React, { useMemo, useState } from 'react';
import { Check, Search } from 'lucide-react';
import { filterModels, THINKPAD_MODELS } from '../engine/modelDatabase';
import {
  archToString,
  ecPortToString,
  type CpuArchitecture,
  type ThinkPadModelProfile,
  type ThinkPadSeries,
} from '../engine/types';

interface CatalogTabProps {
  activeModelId: string;
  onApplyModel: (model: ThinkPadModelProfile) => void;
}

const SERIES_FILTERS: (ThinkPadSeries | null)[] = [null, 'X1', 'T', 'P', 'Z', 'L', 'E'];
const ARCH_FILTERS: { label: string; value: CpuArchitecture | null }[] = [
  { label: 'All CPUs', value: null },
  { label: 'Intel', value: 'IntelCoreUltra' },
  { label: 'AMD Ryzen', value: 'AmdRyzenAI' },
  { label: 'Snapdragon X', value: 'SnapdragonX' },
];

export const CatalogTab: React.FC<CatalogTabProps> = ({ activeModelId, onApplyModel }) => {
  const [series, setSeries] = useState<ThinkPadSeries | null>(null);
  const [arch, setArch] = useState<CpuArchitecture | null>(null);
  const [query, setQuery] = useState('');

  const models = useMemo(() => filterModels(series, arch, query), [series, arch, query]);

  return (
    <div className="min-w-0 grid grid-cols-1 gap-3">
      <div className="min-w-0 grid grid-cols-1 xl:grid-cols-[minmax(200px,1fr)_auto_auto] items-center gap-2.5 rounded border border-[#192334] bg-[#0B1019] p-3">
        <div className="relative min-w-0">
          <Search className="pointer-events-none absolute left-2.5 top-2.5 h-3.5 w-3.5 text-[#64748B]" />
          <input
            type="text"
            value={query}
            onChange={(e) => setQuery(e.target.value)}
            aria-label="Filter ThinkPad model profiles"
            placeholder="Filter ThinkPad X1, T14, P1, Z16, Gen, or CPU..."
            className="w-full rounded border border-[#1E293B] bg-[#070B12] py-1.5 pl-8 pr-3 text-xs text-[#F1F5F9] placeholder-[#64748B] focus:border-[#00F0FF] focus:outline-none"
          />
        </div>

        <div className="flex flex-wrap items-center gap-1.5">
          {SERIES_FILTERS.map((s) => (
            <button
              key={s ?? 'all'}
              type="button"
              aria-pressed={series === s}
              onClick={() => setSeries(s)}
              className={`rounded px-2.5 py-1 text-xs font-medium transition-colors whitespace-nowrap cursor-pointer ${
                series === s
                  ? 'bg-[#00F0FF]/20 text-[#00F0FF] ring-1 ring-[#00F0FF]/50'
                  : 'bg-[#0E1624] text-[#94A3B8] hover:text-white'
              }`}
            >
              {s ?? 'All Series'}
            </button>
          ))}
        </div>

        <div className="flex flex-wrap items-center gap-1.5">
          {ARCH_FILTERS.map((a) => (
            <button
              key={a.label}
              type="button"
              aria-pressed={arch === a.value}
              onClick={() => setArch(a.value)}
              className={`rounded px-2.5 py-1 text-xs font-medium transition-colors whitespace-nowrap cursor-pointer ${
                arch === a.value
                  ? 'bg-[#10B981]/20 text-[#34D399] ring-1 ring-[#10B981]/50'
                  : 'bg-[#0E1624] text-[#94A3B8] hover:text-white'
              }`}
            >
              {a.label}
            </button>
          ))}
        </div>
      </div>

      {models.length === 0 ? (
        <div className="rounded border border-[#192334] bg-[#0B1019] p-8 text-center text-xs text-[#94A3B8]">
          No ThinkPad profiles matched "{query}". Clear the search or series filter to view all {THINKPAD_MODELS.length} profiles.
        </div>
      ) : (
        <div className="grid grid-cols-1 gap-3 md:grid-cols-2">
          {models.map((m) => {
            const isActive = m.id === activeModelId;
            return (
              <div
                key={m.id}
                className={`flex flex-col justify-between rounded border p-3.5 transition-colors ${
                  isActive
                    ? 'border-[#00F0FF] bg-[#0D1724]'
                    : 'border-[#192334] bg-[#0B1019] hover:border-[#2B3B52]'
                }`}
              >
                <div>
                  <div className="flex items-start justify-between gap-2">
                    <div>
                      <h3 className="text-sm font-semibold text-[#F8FAFC]">{m.modelName}</h3>
                      <p className="mt-0.5 text-xs text-[#94A3B8]">
                        {archToString(m.cpuArch)} · {m.yearStart}–{m.yearEnd} · {m.fanCount} Fan
                        {m.fanCount > 1 ? 's' : ''}
                        {m.hasVaporChamber ? ' · Vapor Chamber' : ''}
                      </p>
                    </div>
                    <button
                      type="button"
                      onClick={() => onApplyModel(m)}
                      className={`flex items-center gap-1 rounded px-2.5 py-1 text-xs font-semibold whitespace-nowrap shrink-0 cursor-pointer ${
                        isActive
                          ? 'bg-[#00F0FF] text-[#05080F]'
                          : 'border border-[#243247] bg-[#101826] text-[#E2E8F0] hover:border-[#00F0FF]/60 hover:text-[#00F0FF]'
                      }`}
                    >
                      {isActive && <Check className="h-3 w-3" />}
                      {isActive ? 'Active' : 'Apply Preset'}
                    </button>
                  </div>

                  <p className="mt-2 font-mono text-[11px] text-[#64748B]">
                    {ecPortToString(m.ecPortType)} · Max RPM {m.maxSafeRpm1}
                    {m.maxSafeRpm2 > 0 ? ` / ${m.maxSafeRpm2}` : ''} ·{' '}
                    {m.independentDualFanControl ? 'Independent 0x31' : 'Unified EC'}
                  </p>
                  <p className="mt-2 text-xs leading-relaxed text-[#CBD5E1]">{m.notes}</p>
                </div>
              </div>
            );
          })}
        </div>
      )}
    </div>
  );
};
