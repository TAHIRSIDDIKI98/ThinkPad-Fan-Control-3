import React, { useEffect, useState } from 'react';
import { AlertCircle, CheckCircle2, Copy, Info, RefreshCw } from 'lucide-react';
import { parseIniConfig, serializeIniConfig, validateIniConfig } from '../engine/iniConfig';
import type { AppConfig, ThinkPadModelProfile } from '../engine/types';

interface IniValidatorTabProps {
  config: AppConfig;
  model: ThinkPadModelProfile;
  onApplyConfig: (cfg: AppConfig) => void;
}

export const IniValidatorTab: React.FC<IniValidatorTabProps> = ({
  config,
  model,
  onApplyConfig,
}) => {
  const [iniDraft, setIniDraft] = useState(() => serializeIniConfig(config, model));
  const [copied, setCopied] = useState(false);

  useEffect(() => {
    setIniDraft(serializeIniConfig(config, model));
  }, [config, model]);

  const parsedDraft = parseIniConfig(iniDraft);
  const report = validateIniConfig(parsedDraft, model);

  const handleCopy = async () => {
    try {
      await navigator.clipboard.writeText(iniDraft);
      setCopied(true);
      setTimeout(() => setCopied(false), 1600);
    } catch {
      // Clipboard blocked in non-HTTPS contexts; ignore silently
    }
  };

  return (
    <div className="min-w-0 grid grid-cols-1 gap-4 xl:grid-cols-2">
      {/* Validation Issues Panel */}
      <div className="min-w-0 space-y-3 rounded border border-[#192334] bg-[#0B1019] p-3">
        <div className="flex flex-wrap items-center justify-between gap-2 border-b border-[#192334] pb-2">
          <div>
            <h3 className="text-xs font-semibold text-[#F1F5F9]">Safety & Schema Audit</h3>
            <p className="font-mono text-[11px] text-[#94A3B8] tabular-nums">
              {report.errorCount} Errors · {report.warningCount} Warnings ·{' '}
              {report.valid ? 'PASS' : 'BLOCKED'}
            </p>
          </div>
          <button
            type="button"
            onClick={() => onApplyConfig(parsedDraft)}
            disabled={!report.valid}
            className="flex items-center gap-1.5 rounded bg-[#00F0FF] px-3 py-1.5 text-xs font-semibold text-[#05080F] hover:bg-[#38F5FF] disabled:opacity-40 cursor-pointer disabled:cursor-not-allowed"
          >
            <RefreshCw className="h-3.5 w-3.5" />
            Apply INI to Engine
          </button>
        </div>

        <div className="space-y-2 max-h-[420px] overflow-y-auto pr-1">
          {report.issues.map((issue, idx) => {
            const tone =
              issue.severity === 'Error'
                ? 'border-[#FF2A3C]/50 bg-[#1B0C11] text-[#FCA5A5]'
                : issue.severity === 'Warning'
                  ? 'border-[#F59E0B]/50 bg-[#1A1308] text-[#FDE68A]'
                  : 'border-[#10B981]/40 bg-[#081A14] text-[#A7F3D0]';
            const Icon =
              issue.severity === 'Error'
                ? AlertCircle
                : issue.severity === 'Warning'
                  ? AlertCircle
                  : issue.code === 'CONFIG_VALID'
                    ? CheckCircle2
                    : Info;

            return (
              <div key={idx} className={`rounded border p-2.5 text-xs ${tone}`}>
                <div className="flex items-center justify-between gap-2 font-mono text-[11px] font-semibold">
                  <span className="flex items-center gap-1.5">
                    <Icon className="h-3.5 w-3.5 shrink-0" />
                    {issue.code}
                  </span>
                  <span>{issue.field}</span>
                </div>
                <p className="mt-1 text-[#F1F5F9]">{issue.message}</p>
                <p className="mt-1 text-[11px] opacity-85">Fix: {issue.suggestion}</p>
              </div>
            );
          })}
        </div>
      </div>

      {/* Live INI Editor & Export Preview */}
      <div className="min-w-0 flex flex-col rounded border border-[#192334] bg-[#0B1019] p-3">
        <div className="mb-2 flex flex-wrap items-center justify-between gap-2">
          <h3 className="font-mono text-xs font-semibold text-[#E2E8F0]">TPFanControl.ini</h3>
          <div className="flex items-center gap-2">
            <button
              type="button"
              onClick={() => setIniDraft(serializeIniConfig(config, model))}
              className="rounded border border-[#243247] bg-[#0E1624] px-2.5 py-1 text-xs text-[#CBD5E1] hover:text-white cursor-pointer"
            >
              Sync from Engine
            </button>
            <button
              type="button"
              onClick={handleCopy}
              className="flex items-center gap-1 rounded border border-[#243247] bg-[#0E1624] px-2.5 py-1 text-xs text-[#00F0FF] hover:bg-[#132035] cursor-pointer"
            >
              <Copy className="h-3.5 w-3.5" />
              {copied ? 'Copied' : 'Copy'}
            </button>
          </div>
        </div>
        <textarea
          value={iniDraft}
          onChange={(e) => setIniDraft(e.target.value)}
          spellCheck={false}
          className="h-[420px] w-full flex-1 resize-none rounded border border-[#1E293B] bg-[#06090F] p-3 font-mono text-[11px] leading-relaxed text-[#CBD5E1] focus:border-[#00F0FF] focus:outline-none"
        />
      </div>
    </div>
  );
};
