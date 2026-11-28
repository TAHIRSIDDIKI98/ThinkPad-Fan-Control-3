import {
  archToString,
  TransportTier,
  type AppConfig,
  type CpuArchitecture,
  type SmartLevelPoint,
  type ThermalProfileKind,
  type ThinkPadModelProfile,
  type ThinkPadSeries,
} from './types';

function pt(tempC: number, fanLevel: number, hystUp = 0, hystDown = 0): SmartLevelPoint {
  return { tempC, fanLevel, hystUp, hystDown };
}

export const THINKPAD_MODELS: ThinkPadModelProfile[] = [
  // X1 SERIES
  {
    id: 'x1c-gen8-11-intel',
    series: 'X1',
    modelName: 'ThinkPad X1 Carbon Gen 8–11',
    yearStart: 2020,
    yearEnd: 2023,
    generations: 'Gen 8 (2020), Gen 9 (2021), Gen 10 (2022), Gen 11 (2023)',
    smbiosTokens: ['x1 carbon gen 8', 'x1 carbon gen 9', 'x1 carbon gen 10', 'x1 carbon gen 11', '20u9', '20xw', '21cb', '21hm'],
    cpuArch: 'IntelCore',
    ecPortType: 'Type1_1604',
    fanCount: 2,
    independentDualFanControl: false,
    hasVaporChamber: false,
    maxSafeRpm1: 5200,
    maxSafeRpm2: 5200,
    defaultSensorNames: ['cpu', 'aps', 'pcm', 'x7b', 'no5', 'x7d', 'bat', 'x7f', 'bus', 'pci', 'pwr', 'xc3'],
    defaultIgnoreSensors: 'no5,x7b',
    whisperDba: 25,
    balancedDba: 33,
    perfDba: 42,
    whisperCurve: [pt(52, 0, 0, 0), pt(60, 1, 1, 3), pt(68, 2, 1, 3), pt(76, 4, 0, 3), pt(85, 7, 0, 2), pt(92, 128, 0, 0)],
    balancedCurve: [pt(46, 0, 0, 0), pt(55, 1, 0, 3), pt(63, 3, 0, 3), pt(72, 5, 0, 3), pt(82, 7, 0, 3), pt(90, 128, 0, 0)],
    perfCurve: [pt(40, 0, 0, 0), pt(48, 2, 0, 2), pt(58, 4, 0, 3), pt(68, 6, 0, 3), pt(76, 7, 0, 2), pt(86, 64, 0, 3), pt(93, 128, 0, 0)],
    fan2PerfCurve: [],
    notes: 'Ultrabook dual-mini-fan chassis (Gen 9+); unified EC control via 0x2F, tight skin-temp envelope.',
  },
  {
    id: 'x1c-gen12-14-ultra',
    series: 'X1',
    modelName: 'ThinkPad X1 Carbon Gen 12–14 Aura',
    yearStart: 2024,
    yearEnd: 2026,
    generations: 'Gen 12 (2024), Gen 13 Aura (2025), Gen 14 Aura (2026)',
    smbiosTokens: ['x1 carbon gen 12', 'x1 carbon gen 13', 'x1 carbon gen 14', 'aura', '21kc', '21ns'],
    cpuArch: 'IntelCoreUltra',
    ecPortType: 'Type1_1604',
    fanCount: 2,
    independentDualFanControl: false,
    hasVaporChamber: true,
    maxSafeRpm1: 5400,
    maxSafeRpm2: 5400,
    defaultSensorNames: ['cpu', 'aps', 'npu', 'gpu', 'no5', 'vrm', 'bat', 'skn', 'bus', 'pci', 'pwr', 'xc3'],
    defaultIgnoreSensors: 'no5',
    whisperDba: 22,
    balancedDba: 30,
    perfDba: 39,
    whisperCurve: [pt(55, 0, 0, 0), pt(63, 1, 1, 3), pt(70, 2, 1, 3), pt(78, 3, 0, 3), pt(86, 6, 0, 3), pt(94, 128, 0, 0)],
    balancedCurve: [pt(48, 0, 0, 0), pt(56, 1, 0, 3), pt(65, 3, 0, 3), pt(74, 5, 0, 3), pt(84, 7, 0, 3), pt(92, 128, 0, 0)],
    perfCurve: [pt(42, 0, 0, 0), pt(50, 2, 0, 2), pt(60, 4, 0, 3), pt(70, 6, 0, 3), pt(80, 7, 0, 3), pt(88, 64, 0, 3), pt(95, 128, 0, 0)],
    fan2PerfCurve: [],
    notes: 'Core Ultra (Meteor/Lunar/Panther Lake) dual-fan keyboard air intake; quiet idle up to 55C.',
  },
  {
    id: 'x1-extreme-gen3-5',
    series: 'X1',
    modelName: 'ThinkPad X1 Extreme Gen 3–5',
    yearStart: 2020,
    yearEnd: 2022,
    generations: 'Gen 3 (2020), Gen 4 (2021), Gen 5 (2022)',
    smbiosTokens: ['x1 extreme gen 3', 'x1 extreme gen 4', 'x1 extreme gen 5', '20tk', '20y5', '21de'],
    cpuArch: 'IntelCore',
    ecPortType: 'Type1_1604',
    fanCount: 2,
    independentDualFanControl: true,
    hasVaporChamber: true,
    maxSafeRpm1: 4900,
    maxSafeRpm2: 5100,
    defaultSensorNames: ['cpu', 'aps', 'crd', 'gpu', 'no5', 'vrm', 'bat', 'x7f', 'bus', 'pci', 'pwr', 'xc3'],
    defaultIgnoreSensors: 'no5',
    whisperDba: 27,
    balancedDba: 36,
    perfDba: 46,
    whisperCurve: [pt(52, 0, 0, 0), pt(60, 1, 1, 3), pt(68, 3, 0, 3), pt(76, 5, 0, 3), pt(85, 7, 0, 2), pt(92, 128, 0, 0)],
    balancedCurve: [pt(45, 0, 0, 0), pt(54, 1, 0, 3), pt(62, 3, 0, 3), pt(72, 5, 0, 3), pt(80, 7, 0, 3), pt(90, 128, 0, 0)],
    perfCurve: [pt(40, 0, 0, 0), pt(48, 2, 0, 2), pt(58, 4, 0, 3), pt(68, 6, 0, 3), pt(76, 7, 0, 2), pt(84, 64, 0, 3), pt(93, 128, 0, 0)],
    fan2PerfCurve: [pt(42, 0, 0, 0), pt(52, 2, 0, 3), pt(62, 4, 0, 3), pt(72, 6, 0, 3), pt(80, 7, 0, 2), pt(88, 128, 0, 0)],
    notes: 'Thin performance dual-fan + RTX dGPU; EC 0x31 selects Fan 1 (CPU) / Fan 2 (GPU).',
  },
  {
    id: 'x1-2in1-yoga-gen5-11',
    series: 'X1',
    modelName: 'ThinkPad X1 Yoga / 2-in-1 Gen 5–11',
    yearStart: 2020,
    yearEnd: 2026,
    generations: 'Yoga Gen 5–8 (2020–2023), 2-in-1 Gen 9–11 (2024–2026)',
    smbiosTokens: ['x1 yoga', 'x1 2-in-1', '20ub', '20xy', '21cd', '21hq', '21ke'],
    cpuArch: 'IntelCoreUltra',
    ecPortType: 'Type1_1604',
    fanCount: 2,
    independentDualFanControl: false,
    hasVaporChamber: false,
    maxSafeRpm1: 5000,
    maxSafeRpm2: 5000,
    defaultSensorNames: ['cpu', 'aps', 'crd', 'x7b', 'no5', 'x7d', 'bat', 'skn', 'bus', 'pci', 'pwr', 'xc3'],
    defaultIgnoreSensors: 'no5,x7b',
    whisperDba: 23,
    balancedDba: 31,
    perfDba: 40,
    whisperCurve: [pt(54, 0, 0, 0), pt(62, 1, 1, 3), pt(70, 2, 0, 3), pt(78, 4, 0, 3), pt(86, 7, 0, 3), pt(93, 128, 0, 0)],
    balancedCurve: [pt(48, 0, 0, 0), pt(56, 1, 0, 3), pt(65, 3, 0, 3), pt(74, 5, 0, 3), pt(84, 7, 0, 3), pt(92, 128, 0, 0)],
    perfCurve: [pt(42, 0, 0, 0), pt(52, 2, 0, 2), pt(62, 4, 0, 3), pt(72, 6, 0, 3), pt(82, 7, 0, 3), pt(90, 128, 0, 0)],
    fan2PerfCurve: [],
    notes: 'Convertible CNC aluminum chassis; moderate fan ramp preserves tablet-mode acoustic comfort.',
  },

  // T SERIES
  {
    id: 't14-t14s-gen1-4-intel',
    series: 'T',
    modelName: 'ThinkPad T14 / T14s Gen 1–4 (Intel)',
    yearStart: 2020,
    yearEnd: 2023,
    generations: 'Gen 1 (2020), Gen 2 (2021), Gen 3 (2022), Gen 4 (2023)',
    smbiosTokens: ['t14 gen 1', 't14 gen 2', 't14 gen 3', 't14 gen 4', '20s0', '20s1', '20s2', '20s3'],
    cpuArch: 'IntelCore',
    ecPortType: 'Type1_1604',
    fanCount: 1,
    independentDualFanControl: false,
    hasVaporChamber: false,
    maxSafeRpm1: 4700,
    maxSafeRpm2: 0,
    defaultSensorNames: ['cpu', 'aps', 'pcm', 'gpu', 'no5', 'x7d', 'bat', 'x7f', 'bus', 'pci', 'pwr', 'xc3'],
    defaultIgnoreSensors: 'no5',
    whisperDba: 24,
    balancedDba: 33,
    perfDba: 41,
    whisperCurve: [pt(53, 0, 0, 0), pt(62, 1, 1, 3), pt(70, 2, 0, 3), pt(78, 4, 0, 3), pt(86, 7, 0, 3), pt(94, 128, 0, 0)],
    balancedCurve: [pt(48, 0, 0, 0), pt(56, 1, 0, 3), pt(65, 3, 0, 3), pt(74, 5, 0, 3), pt(84, 7, 0, 3), pt(92, 128, 0, 0)],
    perfCurve: [pt(42, 0, 0, 0), pt(50, 2, 0, 2), pt(60, 4, 0, 3), pt(70, 6, 0, 3), pt(80, 7, 0, 3), pt(88, 64, 0, 3), pt(94, 128, 0, 0)],
    fan2PerfCurve: [],
    notes: 'Mainstream enterprise 14-inch Intel chassis; single high-CFM blower fan.',
  },
  {
    id: 't14-t14s-gen5-7-ultra',
    series: 'T',
    modelName: 'ThinkPad T14 / T14s Gen 5–7 (Core Ultra)',
    yearStart: 2024,
    yearEnd: 2026,
    generations: 'Gen 5 (2024), Gen 6 (2025), Gen 7 (2026)',
    smbiosTokens: ['t14 gen 5', 't14 gen 6', 't14 gen 7', 't14s gen 5', '21ml', '21ls'],
    cpuArch: 'IntelCoreUltra',
    ecPortType: 'Type1_1604',
    fanCount: 1,
    independentDualFanControl: false,
    hasVaporChamber: false,
    maxSafeRpm1: 4800,
    maxSafeRpm2: 0,
    defaultSensorNames: ['cpu', 'aps', 'npu', 'gpu', 'no5', 'vrm', 'bat', 'skn', 'bus', 'pci', 'pwr', 'xc3'],
    defaultIgnoreSensors: 'no5',
    whisperDba: 23,
    balancedDba: 31,
    perfDba: 40,
    whisperCurve: [pt(55, 0, 0, 0), pt(63, 1, 1, 3), pt(71, 2, 0, 3), pt(79, 4, 0, 3), pt(87, 7, 0, 3), pt(94, 128, 0, 0)],
    balancedCurve: [pt(48, 0, 0, 0), pt(57, 1, 0, 3), pt(66, 3, 0, 3), pt(75, 5, 0, 3), pt(84, 7, 0, 3), pt(92, 128, 0, 0)],
    perfCurve: [pt(42, 0, 0, 0), pt(52, 2, 0, 2), pt(62, 4, 0, 3), pt(72, 6, 0, 3), pt(81, 7, 0, 3), pt(89, 64, 0, 3), pt(95, 128, 0, 0)],
    fan2PerfCurve: [],
    notes: 'CRU-friendly rear-vented Core Ultra T14; improved laminar exhaust reduces whistle.',
  },
  {
    id: 't14-t14s-gen1-6-amd',
    series: 'T',
    modelName: 'ThinkPad T14 / T14s Gen 1–6 (AMD Ryzen)',
    yearStart: 2020,
    yearEnd: 2026,
    generations: 'Gen 1–4 Ryzen PRO (2020–2023), Gen 5–6 Ryzen AI PRO (2024–2026)',
    smbiosTokens: ['t14 gen 1 amd', 't14 gen 2 amd', 't14 gen 3 amd', 't14 gen 4 amd', 't14 gen 5 amd', 't14 gen 6 amd', 'ryzen', '20ud', '20ue'],
    cpuArch: 'AmdRyzenAI',
    ecPortType: 'Type1_1604',
    fanCount: 1,
    independentDualFanControl: false,
    hasVaporChamber: false,
    maxSafeRpm1: 4800,
    maxSafeRpm2: 0,
    defaultSensorNames: ['cpu', 'aps', 'stt', 'gpu', 'no5', 'vrm', 'bat', 'skn', 'bus', 'pci', 'pwr', 'xc3'],
    defaultIgnoreSensors: 'no5',
    whisperDba: 23,
    balancedDba: 32,
    perfDba: 40,
    whisperCurve: [pt(56, 0, 0, 0), pt(64, 1, 2, 3), pt(72, 2, 1, 3), pt(80, 4, 0, 3), pt(88, 7, 0, 3), pt(95, 128, 0, 0)],
    balancedCurve: [pt(50, 0, 0, 0), pt(58, 1, 1, 3), pt(67, 3, 0, 3), pt(76, 5, 0, 3), pt(85, 7, 0, 3), pt(93, 128, 0, 0)],
    perfCurve: [pt(44, 0, 0, 0), pt(54, 2, 0, 3), pt(64, 4, 0, 3), pt(74, 6, 0, 3), pt(82, 7, 0, 2), pt(90, 64, 0, 3), pt(96, 128, 0, 0)],
    fan2PerfCurve: [],
    notes: 'AMD Ryzen / Ryzen AI PRO; tuned +2C rising hysteresis to absorb brief boost temperature spikes.',
  },
  {
    id: 't14s-gen6-snapdragon',
    series: 'T',
    modelName: 'ThinkPad T14s Gen 6 (Snapdragon X Elite)',
    yearStart: 2024,
    yearEnd: 2026,
    generations: 'Gen 6 ARM64 (2024–2026)',
    smbiosTokens: ['t14s gen 6', '21n1', '21n2', 'snapdragon', 'x1e', 'arm64'],
    cpuArch: 'SnapdragonX',
    ecPortType: 'WmiAcpiOnly',
    fanCount: 2,
    independentDualFanControl: false,
    hasVaporChamber: false,
    maxSafeRpm1: 4200,
    maxSafeRpm2: 4200,
    defaultSensorNames: ['cpu', 'aps', 'npu', 'gpu', 'no5', 'pmi', 'bat', 'skn', 'bus', 'pci', 'pwr', 'xc3'],
    defaultIgnoreSensors: 'no5',
    whisperDba: 20,
    balancedDba: 27,
    perfDba: 35,
    whisperCurve: [pt(58, 0, 0, 0), pt(66, 1, 2, 4), pt(74, 2, 1, 3), pt(82, 4, 0, 3), pt(90, 128, 0, 0)],
    balancedCurve: [pt(52, 0, 0, 0), pt(60, 1, 1, 3), pt(68, 3, 0, 3), pt(76, 5, 0, 3), pt(86, 128, 0, 0)],
    perfCurve: [pt(46, 0, 0, 0), pt(55, 2, 0, 3), pt(64, 4, 0, 3), pt(74, 6, 0, 3), pt(84, 128, 0, 0)],
    fan2PerfCurve: [],
    notes: 'Windows on ARM64; operates exclusively via Native WMI/ACPI thermal profiles (no x86 EC port I/O).',
  },
  {
    id: 't15-t16-gen1-5',
    series: 'T',
    modelName: 'ThinkPad T15 / T16 Gen 1–5',
    yearStart: 2020,
    yearEnd: 2026,
    generations: 'T15 Gen 1–2 (2020–2021), T16 Gen 1–5 (2022–2026)',
    smbiosTokens: ['t15', 't16 gen 1', 't16 gen 2', 't16 gen 3', 't16 gen 4', 't16 gen 5'],
    cpuArch: 'IntelCoreUltra',
    ecPortType: 'Type1_1604',
    fanCount: 1,
    independentDualFanControl: false,
    hasVaporChamber: false,
    maxSafeRpm1: 4500,
    maxSafeRpm2: 0,
    defaultSensorNames: ['cpu', 'aps', 'pcm', 'gpu', 'no5', 'vrm', 'bat', 'skn', 'bus', 'pci', 'pwr', 'xc3'],
    defaultIgnoreSensors: 'no5',
    whisperDba: 23,
    balancedDba: 31,
    perfDba: 39,
    whisperCurve: [pt(54, 0, 0, 0), pt(62, 1, 1, 3), pt(70, 2, 0, 3), pt(78, 4, 0, 3), pt(86, 7, 0, 3), pt(94, 128, 0, 0)],
    balancedCurve: [pt(48, 0, 0, 0), pt(56, 1, 0, 3), pt(64, 3, 0, 3), pt(74, 5, 0, 3), pt(84, 7, 0, 3), pt(92, 128, 0, 0)],
    perfCurve: [pt(42, 0, 0, 0), pt(50, 2, 0, 2), pt(60, 4, 0, 3), pt(70, 6, 0, 3), pt(80, 7, 0, 3), pt(90, 64, 0, 3), pt(95, 128, 0, 0)],
    fan2PerfCurve: [],
    notes: '16-inch enterprise workhorse (Intel & AMD); larger chassis provides extra passive headroom.',
  },

  // P SERIES
  {
    id: 'p1-gen3-6-intel',
    series: 'P',
    modelName: 'ThinkPad P1 Gen 3–6',
    yearStart: 2020,
    yearEnd: 2023,
    generations: 'Gen 3 (2020), Gen 4 (2021), Gen 5 (2022), Gen 6 (2023)',
    smbiosTokens: ['p1 gen 3', 'p1 gen 4', 'p1 gen 5', 'p1 gen 6', '20th', '20y3', '21dc', '21fv'],
    cpuArch: 'IntelCore',
    ecPortType: 'Type1_1604',
    fanCount: 2,
    independentDualFanControl: true,
    hasVaporChamber: true,
    maxSafeRpm1: 4900,
    maxSafeRpm2: 5100,
    defaultSensorNames: ['cpu', 'aps', 'crd', 'gpu', 'no5', 'vrm', 'bat', 'x7f', 'bus', 'pci', 'pwr', 'xc3'],
    defaultIgnoreSensors: 'no5',
    whisperDba: 26,
    balancedDba: 36,
    perfDba: 46,
    whisperCurve: [pt(52, 0, 0, 0), pt(60, 1, 1, 3), pt(68, 3, 0, 3), pt(76, 5, 0, 3), pt(85, 7, 0, 2), pt(92, 128, 0, 0)],
    balancedCurve: [pt(46, 0, 0, 0), pt(55, 1, 0, 3), pt(64, 3, 0, 3), pt(73, 5, 0, 3), pt(82, 7, 0, 3), pt(90, 128, 0, 0)],
    perfCurve: [pt(40, 0, 0, 0), pt(48, 2, 0, 2), pt(58, 4, 0, 3), pt(68, 6, 0, 3), pt(77, 7, 0, 2), pt(85, 64, 0, 3), pt(93, 128, 0, 0)],
    fan2PerfCurve: [pt(42, 0, 0, 0), pt(52, 2, 0, 3), pt(62, 4, 0, 3), pt(72, 6, 0, 3), pt(80, 7, 0, 2), pt(88, 128, 0, 0)],
    notes: 'Thin mobile workstation with Vapor Chamber (Gen 4+); dual-fan EC 0x31 selector (CPU + RTX).',
  },
  {
    id: 'p1-gen7-9-ultra',
    series: 'P',
    modelName: 'ThinkPad P1 Gen 7–9',
    yearStart: 2024,
    yearEnd: 2026,
    generations: 'Gen 7 (2024), Gen 8 (2025), Gen 9 (2026)',
    smbiosTokens: ['p1 gen 7', 'p1 gen 8', 'p1 gen 9', '21kv', '21kw'],
    cpuArch: 'IntelCoreUltra',
    ecPortType: 'Type1_1604',
    fanCount: 2,
    independentDualFanControl: true,
    hasVaporChamber: true,
    maxSafeRpm1: 5100,
    maxSafeRpm2: 5200,
    defaultSensorNames: ['cpu', 'aps', 'npu', 'gpu', 'no5', 'vrm', 'bat', 'skn', 'bus', 'pci', 'pwr', 'xc3'],
    defaultIgnoreSensors: 'no5',
    whisperDba: 25,
    balancedDba: 34,
    perfDba: 44,
    whisperCurve: [pt(54, 0, 0, 0), pt(62, 1, 1, 3), pt(70, 2, 0, 3), pt(78, 4, 0, 3), pt(86, 7, 0, 3), pt(93, 128, 0, 0)],
    balancedCurve: [pt(48, 0, 0, 0), pt(56, 1, 0, 3), pt(64, 3, 0, 3), pt(74, 5, 0, 3), pt(82, 7, 0, 3), pt(91, 128, 0, 0)],
    perfCurve: [pt(42, 0, 0, 0), pt(50, 2, 0, 2), pt(60, 4, 0, 3), pt(70, 6, 0, 3), pt(78, 7, 0, 2), pt(86, 64, 0, 3), pt(94, 128, 0, 0)],
    fan2PerfCurve: [pt(44, 0, 0, 0), pt(54, 2, 0, 3), pt(64, 4, 0, 3), pt(74, 6, 0, 3), pt(82, 7, 0, 2), pt(90, 128, 0, 0)],
    notes: 'Core Ultra H + RTX Ada/Blackwell; liquid metal + vapor chamber; supports independent Fan 1/2 tuning.',
  },
  {
    id: 'p16-gen1-3-workstation',
    series: 'P',
    modelName: 'ThinkPad P15 / P17 / P16 Gen 1–3',
    yearStart: 2020,
    yearEnd: 2026,
    generations: 'P15/P17 (2020–2021), P16 Gen 1–3 (2022–2026)',
    smbiosTokens: ['p15', 'p17', 'p16 gen 1', 'p16 gen 2', 'p16 gen 3', '21d6', '21fa'],
    cpuArch: 'IntelCore',
    ecPortType: 'Type1_1604',
    fanCount: 2,
    independentDualFanControl: true,
    hasVaporChamber: true,
    maxSafeRpm1: 4400,
    maxSafeRpm2: 4600,
    defaultSensorNames: ['cpu', 'aps', 'crd', 'gpu', 'no5', 'vrm', 'bat', 'pwr', 'bus', 'pci', 'pwr', 'xc3'],
    defaultIgnoreSensors: 'no5',
    whisperDba: 27,
    balancedDba: 37,
    perfDba: 47,
    whisperCurve: [pt(52, 0, 0, 0), pt(60, 1, 1, 3), pt(68, 3, 0, 3), pt(76, 5, 0, 3), pt(85, 7, 0, 3), pt(93, 128, 0, 0)],
    balancedCurve: [pt(45, 0, 0, 0), pt(54, 1, 0, 3), pt(62, 3, 0, 3), pt(72, 5, 0, 3), pt(80, 7, 0, 3), pt(90, 128, 0, 0)],
    perfCurve: [pt(40, 0, 0, 0), pt(48, 2, 0, 2), pt(56, 4, 0, 3), pt(66, 6, 0, 3), pt(75, 7, 0, 2), pt(83, 64, 0, 3), pt(92, 128, 0, 0)],
    fan2PerfCurve: [pt(40, 0, 0, 0), pt(50, 2, 0, 3), pt(60, 4, 0, 3), pt(70, 6, 0, 3), pt(78, 7, 0, 2), pt(86, 128, 0, 0)],
    notes: 'Full-power HX-class workstation with dual blowers; ideal for independent CPU (Fan 1) & GPU (Fan 2) curves.',
  },
  {
    id: 'p14s-p16s-gen1-6',
    series: 'P',
    modelName: 'ThinkPad P14s / P15s / P16s Gen 1–6',
    yearStart: 2020,
    yearEnd: 2026,
    generations: 'Gen 1–6 Intel & AMD (2020–2026)',
    smbiosTokens: ['p14s', 'p15s', 'p16s', '21g2', '21ks', '21me'],
    cpuArch: 'IntelCoreUltra',
    ecPortType: 'Type1_1604',
    fanCount: 2,
    independentDualFanControl: false,
    hasVaporChamber: false,
    maxSafeRpm1: 4800,
    maxSafeRpm2: 4800,
    defaultSensorNames: ['cpu', 'aps', 'crd', 'gpu', 'no5', 'vrm', 'bat', 'skn', 'bus', 'pci', 'pwr', 'xc3'],
    defaultIgnoreSensors: 'no5',
    whisperDba: 24,
    balancedDba: 33,
    perfDba: 42,
    whisperCurve: [pt(54, 0, 0, 0), pt(62, 1, 1, 3), pt(70, 2, 0, 3), pt(78, 4, 0, 3), pt(86, 7, 0, 3), pt(94, 128, 0, 0)],
    balancedCurve: [pt(48, 0, 0, 0), pt(56, 1, 0, 3), pt(64, 3, 0, 3), pt(74, 5, 0, 3), pt(83, 7, 0, 3), pt(91, 128, 0, 0)],
    perfCurve: [pt(42, 0, 0, 0), pt(50, 2, 0, 2), pt(60, 4, 0, 3), pt(70, 6, 0, 3), pt(79, 7, 0, 2), pt(87, 64, 0, 3), pt(94, 128, 0, 0)],
    fan2PerfCurve: [],
    notes: 'Mobile workstation ultrabook; P14s Gen 5/6 Intel uses dual-fan cooling with unified EC speed control.',
  },

  // Z SERIES
  {
    id: 'z13-gen1-2-amd',
    series: 'Z',
    modelName: 'ThinkPad Z13 Gen 1–2',
    yearStart: 2022,
    yearEnd: 2024,
    generations: 'Gen 1 (2022), Gen 2 (2023–2024)',
    smbiosTokens: ['z13 gen 1', 'z13 gen 2', '21d2', '21jv'],
    cpuArch: 'AmdRyzen',
    ecPortType: 'Type1_1604',
    fanCount: 2,
    independentDualFanControl: false,
    hasVaporChamber: false,
    maxSafeRpm1: 5300,
    maxSafeRpm2: 5300,
    defaultSensorNames: ['cpu', 'aps', 'stt', 'gpu', 'no5', 'vrm', 'bat', 'skn', 'bus', 'pci', 'pwr', 'xc3'],
    defaultIgnoreSensors: 'no5',
    whisperDba: 22,
    balancedDba: 31,
    perfDba: 40,
    whisperCurve: [pt(56, 0, 0, 0), pt(64, 1, 2, 3), pt(72, 2, 1, 3), pt(80, 4, 0, 3), pt(88, 7, 0, 3), pt(95, 128, 0, 0)],
    balancedCurve: [pt(50, 0, 0, 0), pt(58, 1, 1, 3), pt(66, 3, 0, 3), pt(76, 5, 0, 3), pt(84, 7, 0, 3), pt(92, 128, 0, 0)],
    perfCurve: [pt(44, 0, 0, 0), pt(54, 2, 0, 3), pt(64, 4, 0, 3), pt(74, 6, 0, 3), pt(82, 7, 0, 2), pt(90, 128, 0, 0)],
    fan2PerfCurve: [],
    notes: 'AMD Ryzen PRO ultra-compact CNC aluminum chassis; verified dual-fan EC compatibility in TPFanCtrl2.',
  },
  {
    id: 'z16-gen1-2-amd',
    series: 'Z',
    modelName: 'ThinkPad Z16 Gen 1–2',
    yearStart: 2022,
    yearEnd: 2024,
    generations: 'Gen 1 (2022), Gen 2 (2023–2024)',
    smbiosTokens: ['z16 gen 1', 'z16 gen 2', '21d4', '21jx'],
    cpuArch: 'AmdRyzen',
    ecPortType: 'Type1_1604',
    fanCount: 2,
    independentDualFanControl: true,
    hasVaporChamber: true,
    maxSafeRpm1: 4700,
    maxSafeRpm2: 4800,
    defaultSensorNames: ['cpu', 'aps', 'stt', 'gpu', 'no5', 'vrm', 'bat', 'skn', 'bus', 'pci', 'pwr', 'xc3'],
    defaultIgnoreSensors: 'no5',
    whisperDba: 24,
    balancedDba: 33,
    perfDba: 43,
    whisperCurve: [pt(54, 0, 0, 0), pt(62, 1, 1, 3), pt(70, 2, 0, 3), pt(78, 4, 0, 3), pt(86, 7, 0, 3), pt(94, 128, 0, 0)],
    balancedCurve: [pt(48, 0, 0, 0), pt(56, 1, 0, 3), pt(65, 3, 0, 3), pt(74, 5, 0, 3), pt(83, 7, 0, 3), pt(91, 128, 0, 0)],
    perfCurve: [pt(42, 0, 0, 0), pt(50, 2, 0, 2), pt(60, 4, 0, 3), pt(70, 6, 0, 3), pt(79, 7, 0, 2), pt(88, 64, 0, 3), pt(95, 128, 0, 0)],
    fan2PerfCurve: [pt(44, 0, 0, 0), pt(54, 2, 0, 3), pt(64, 4, 0, 3), pt(74, 6, 0, 3), pt(82, 7, 0, 2), pt(90, 128, 0, 0)],
    notes: 'AMD Ryzen H + Radeon RX 6500M/6550M dual-fan vapor chamber; confirmed in TPFanCtrl2.',
  },

  // L SERIES
  {
    id: 'l13-l14-l15-l16-gen1-7',
    series: 'L',
    modelName: 'ThinkPad L13 / L14 / L15 / L16 Gen 1–7',
    yearStart: 2020,
    yearEnd: 2026,
    generations: 'Gen 1–7 Intel & AMD (2020–2026)',
    smbiosTokens: ['l13', 'l14', 'l15', 'l16'],
    cpuArch: 'IntelCoreUltra',
    ecPortType: 'Type1_1604',
    fanCount: 1,
    independentDualFanControl: false,
    hasVaporChamber: false,
    maxSafeRpm1: 4500,
    maxSafeRpm2: 0,
    defaultSensorNames: ['cpu', 'aps', 'pcm', 'gpu', 'no5', 'x7d', 'bat', 'x7f', 'bus', 'pci', 'pwr', 'xc3'],
    defaultIgnoreSensors: 'no5,gpu',
    whisperDba: 25,
    balancedDba: 33,
    perfDba: 41,
    whisperCurve: [pt(54, 0, 0, 0), pt(62, 1, 1, 3), pt(70, 2, 0, 3), pt(78, 4, 0, 3), pt(86, 7, 0, 3), pt(94, 128, 0, 0)],
    balancedCurve: [pt(48, 0, 0, 0), pt(56, 1, 0, 3), pt(65, 3, 0, 3), pt(74, 5, 0, 3), pt(84, 7, 0, 3), pt(92, 128, 0, 0)],
    perfCurve: [pt(42, 0, 0, 0), pt(52, 2, 0, 2), pt(62, 4, 0, 3), pt(72, 6, 0, 3), pt(81, 7, 0, 3), pt(90, 128, 0, 0)],
    fan2PerfCurve: [],
    notes: 'Enterprise value series (Intel & AMD); single blower fan with conservative BIOS thermal trip.',
  },

  // E SERIES
  {
    id: 'e14-e15-e16-gen1-8',
    series: 'E',
    modelName: 'ThinkPad E14 / E15 / E16 Gen 1–8',
    yearStart: 2020,
    yearEnd: 2026,
    generations: 'Gen 1–8 Intel & AMD (2020–2026)',
    smbiosTokens: ['e14', 'e15', 'e16'],
    cpuArch: 'AmdRyzenAI',
    ecPortType: 'Type1_1604',
    fanCount: 1,
    independentDualFanControl: false,
    hasVaporChamber: false,
    maxSafeRpm1: 4600,
    maxSafeRpm2: 0,
    defaultSensorNames: ['cpu', 'aps', 'pcm', 'gpu', 'no5', 'x7d', 'bat', 'x7f', 'bus', 'pci', 'pwr', 'xc3'],
    defaultIgnoreSensors: 'no5',
    whisperDba: 25,
    balancedDba: 34,
    perfDba: 42,
    whisperCurve: [pt(55, 0, 0, 0), pt(63, 1, 1, 3), pt(71, 2, 0, 3), pt(79, 4, 0, 3), pt(87, 7, 0, 3), pt(95, 128, 0, 0)],
    balancedCurve: [pt(48, 0, 0, 0), pt(57, 1, 0, 3), pt(66, 3, 0, 3), pt(75, 5, 0, 3), pt(84, 7, 0, 3), pt(92, 128, 0, 0)],
    perfCurve: [pt(42, 0, 0, 0), pt(52, 2, 0, 2), pt(62, 4, 0, 3), pt(72, 6, 0, 3), pt(82, 7, 0, 3), pt(91, 128, 0, 0)],
    fan2PerfCurve: [],
    notes: 'SMB ThinkPad E-series (Intel Core / Core Ultra & AMD Ryzen); single fan; uses Type1 EC or WMI fallback.',
  },
];

export function findModelById(id: string): ThinkPadModelProfile | undefined {
  return THINKPAD_MODELS.find((m) => m.id === id);
}

export function getDefaultModel(): ThinkPadModelProfile {
  return findModelById('p1-gen7-9-ultra') ?? THINKPAD_MODELS[0];
}

export function filterModels(
  series: ThinkPadSeries | null,
  arch: CpuArchitecture | null,
  searchQuery: string
): ThinkPadModelProfile[] {
  const q = searchQuery.trim().toLowerCase();
  return THINKPAD_MODELS.filter((m) => {
    if (series && m.series !== series) return false;
    if (arch) {
      const wantIntel = arch === 'IntelCore' || arch === 'IntelCoreUltra';
      const isIntel = m.cpuArch === 'IntelCore' || m.cpuArch === 'IntelCoreUltra';
      const wantAmd = arch === 'AmdRyzen' || arch === 'AmdRyzenAI';
      const isAmd = m.cpuArch === 'AmdRyzen' || m.cpuArch === 'AmdRyzenAI';
      if (wantIntel && !isIntel) return false;
      if (wantAmd && !isAmd) return false;
      if (arch === 'SnapdragonX' && m.cpuArch !== 'SnapdragonX') return false;
    }
    if (q) {
      const hay = `${m.modelName} ${m.generations} ${m.notes} ${archToString(m.cpuArch)}`.toLowerCase();
      if (!hay.includes(q)) return false;
    }
    return true;
  });
}

function cloneCurve(curve: SmartLevelPoint[]): SmartLevelPoint[] {
  return curve.map((c) => ({ ...c }));
}

export function switchThermalProfile(
  config: AppConfig,
  model: ThinkPadModelProfile,
  profile: ThermalProfileKind
): AppConfig {
  let sm1: SmartLevelPoint[];
  let sm2: SmartLevelPoint[];
  let label1: string;
  let label2: string;

  if (profile === 'Whisper') {
    sm1 = cloneCurve(model.whisperCurve);
    sm2 = cloneCurve(model.balancedCurve);
    label1 = 'Whisper';
    label2 = 'Balanced';
  } else if (profile === 'Balanced') {
    sm1 = cloneCurve(model.balancedCurve);
    sm2 = cloneCurve(model.perfCurve);
    label1 = 'Balanced';
    label2 = 'Performance';
  } else {
    sm1 = cloneCurve(model.perfCurve);
    sm2 = cloneCurve(model.whisperCurve);
    label1 = 'Performance';
    label2 = 'Whisper';
  }

  let f2Sm1 =
    config.dualFanIndependent && model.fan2PerfCurve.length > 0
      ? cloneCurve(model.fan2PerfCurve)
      : cloneCurve(sm1);
  let f2Sm2 =
    config.dualFanIndependent && model.fan2PerfCurve.length > 0
      ? cloneCurve(model.fan2PerfCurve)
      : cloneCurve(sm2);

  if (config.fahrenheit) {
    const toFahrCurve = (curve: SmartLevelPoint[]) =>
      curve.map((pt) => ({
        ...pt,
        tempC: Math.round((pt.tempC * 9) / 5 + 32),
        hystUp: pt.hystUp > 0 ? Math.max(1, Math.round((pt.hystUp * 9) / 5)) : 0,
        hystDown: pt.hystDown > 0 ? Math.max(1, Math.round((pt.hystDown * 9) / 5)) : 0,
      }));
    sm1 = toFahrCurve(sm1);
    sm2 = toFahrCurve(sm2);
    f2Sm1 = toFahrCurve(f2Sm1);
    f2Sm2 = toFahrCurve(f2Sm2);
  }

  return {
    ...config,
    thermalProfile: profile,
    menuLabelSm1: label1,
    menuLabelSm2: label2,
    smartLevels1: sm1,
    smartLevels2: sm2,
    fan2SmartLevels1: f2Sm1,
    fan2SmartLevels2: f2Sm2,
  };
}

export function applyModelPreset(
  config: AppConfig,
  model: ThinkPadModelProfile,
  profile: ThermalProfileKind
): AppConfig {
  const dualIndependent = model.independentDualFanControl && model.fan2PerfCurve.length > 0;
  const next: AppConfig = {
    ...config,
    modelProfileId: model.id,
    sensorNames: [...model.defaultSensorNames],
    ignoreSensors: model.defaultIgnoreSensors,
    dualFanIndependent: dualIndependent,
    manualFansLinked: !dualIndependent,
    fan1SensorSource: dualIndependent ? 'cpu' : 'max',
    fan2SensorSource: dualIndependent ? 'gpu' : 'max',
    transportPreference:
      model.ecPortType === 'WmiAcpiOnly'
        ? TransportTier.NativeWmiAcpi
        : config.transportPreference,
  };

  return switchThermalProfile(next, model, profile);
}
