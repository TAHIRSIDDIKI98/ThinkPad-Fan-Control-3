#include "ModelDatabase.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <ranges>

namespace tpfan {

namespace {

std::string ToLower(std::string s) {
    std::ranges::transform(s, s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

std::array<std::string, 12> MakeSensors(
    const char* s1, const char* s2, const char* s3, const char* s4,
    const char* s5, const char* s6, const char* s7, const char* s8,
    const char* s9, const char* s10, const char* s11, const char* s12) {
    return {s1, s2, s3, s4, s5, s6, s7, s8, s9, s10, s11, s12};
}

} // namespace

const std::vector<ThinkPadModelProfile>& ModelDatabase::AllModels() {
    static const std::vector<ThinkPadModelProfile> models = {
        // =====================================================================
        // X1 SERIES (2020-2026)
        // =====================================================================
        {
            "x1c-gen8-11-intel",
            ThinkPadSeries::X1,
            "ThinkPad X1 Carbon Gen 8–11",
            2020, 2023,
            "Gen 8 (2020), Gen 9 (2021), Gen 10 (2022), Gen 11 (2023)",
            {"x1 carbon gen 8", "x1 carbon gen 9", "x1 carbon gen 10", "x1 carbon gen 11", "x1 carbon 8th", "20u9", "20xw", "21cb", "21hm"},
            CpuArchitecture::IntelCore,
            EcPortType::Type1_1604,
            2, false, false, 5200, 5200,
            MakeSensors("cpu", "aps", "pcm", "x7b", "no5", "x7d", "bat", "x7f", "bus", "pci", "pwr", "xc3"),
            "no5,x7b",
            25, 33, 42,
            {{52, 0, 0, 0}, {60, 1, 1, 3}, {68, 2, 1, 3}, {76, 4, 0, 3}, {85, 7, 0, 2}, {92, 128, 0, 0}},
            {{46, 0, 0, 0}, {55, 1, 0, 3}, {63, 3, 0, 3}, {72, 5, 0, 3}, {82, 7, 0, 3}, {90, 128, 0, 0}},
            {{40, 0, 0, 0}, {48, 2, 0, 2}, {58, 4, 0, 3}, {68, 6, 0, 3}, {76, 7, 0, 2}, {86, 64, 0, 3}, {93, 128, 0, 0}},
            {},
            "Ultrabook dual-mini-fan chassis (Gen 9+); unified EC control via 0x2F, tight skin-temp envelope.",
            false, "", EcLayout::Classic
        },
        {
            "x1c-gen12-14-ultra",
            ThinkPadSeries::X1,
            "ThinkPad X1 Carbon Gen 12–14 Aura",
            2024, 2026,
            "Gen 12 (2024), Gen 13 Aura (2025), Gen 14 Aura (2026)",
            {"x1 carbon gen 12", "x1 carbon gen 13", "x1 carbon gen 14", "aura", "21kc", "21ns", "21hm"},
            CpuArchitecture::IntelCoreUltra,
            EcPortType::Type1_1604,
            2, false, true, 5400, 5400,
            MakeSensors("cpu", "aps", "npu", "gpu", "no5", "vrm", "bat", "skn", "bus", "pci", "pwr", "xc3"),
            "no5",
            22, 30, 39,
            {{55, 0, 0, 0}, {63, 1, 1, 3}, {70, 2, 1, 3}, {78, 3, 0, 3}, {86, 6, 0, 3}, {94, 128, 0, 0}},
            {{48, 0, 0, 0}, {56, 1, 0, 3}, {65, 3, 0, 3}, {74, 5, 0, 3}, {84, 7, 0, 3}, {92, 128, 0, 0}},
            {{42, 0, 0, 0}, {50, 2, 0, 2}, {60, 4, 0, 3}, {70, 6, 0, 3}, {80, 7, 0, 3}, {88, 64, 0, 3}, {95, 128, 0, 0}},
            {},
            "Core Ultra (Meteor/Lunar/Panther Lake) dual-fan keyboard air intake; quiet idle up to 55C. Unverified: 2024+ EC layouts vary; see kernel bug 221228. Read-only until a report proves the map.",
            false, "", EcLayout::Classic
        },
        {
            "x1-extreme-gen3-5",
            ThinkPadSeries::X1,
            "ThinkPad X1 Extreme Gen 3–5",
            2020, 2022,
            "Gen 3 (2020), Gen 4 (2021), Gen 5 (2022)",
            {"x1 extreme gen 3", "x1 extreme gen 4", "x1 extreme gen 5", "20tk", "20y5", "21de"},
            CpuArchitecture::IntelCore,
            EcPortType::Type1_1604,
            2, true, true, 4900, 5100,
            MakeSensors("cpu", "aps", "crd", "gpu", "no5", "vrm", "bat", "x7f", "bus", "pci", "pwr", "xc3"),
            "no5",
            27, 36, 46,
            {{52, 0, 0, 0}, {60, 1, 1, 3}, {68, 3, 0, 3}, {76, 5, 0, 3}, {85, 7, 0, 2}, {92, 128, 0, 0}},
            {{45, 0, 0, 0}, {54, 1, 0, 3}, {62, 3, 0, 3}, {72, 5, 0, 3}, {80, 7, 0, 3}, {90, 128, 0, 0}},
            {{40, 0, 0, 0}, {48, 2, 0, 2}, {58, 4, 0, 3}, {68, 6, 0, 3}, {76, 7, 0, 2}, {84, 64, 0, 3}, {93, 128, 0, 0}},
            {{42, 0, 0, 0}, {52, 2, 0, 3}, {62, 4, 0, 3}, {72, 6, 0, 3}, {80, 7, 0, 2}, {88, 128, 0, 0}},
            "Thin performance dual-fan + RTX dGPU; EC 0x31 selects Fan 1 (CPU) / Fan 2 (GPU).",
            false, "", EcLayout::Classic
        },
        {
            "x1-2in1-yoga-gen5-11",
            ThinkPadSeries::X1,
            "ThinkPad X1 Yoga / 2-in-1 Gen 5–11",
            2020, 2026,
            "Yoga Gen 5–8 (2020–2023), 2-in-1 Gen 9–11 (2024–2026)",
            {"x1 yoga", "x1 2-in-1", "20ub", "20xy", "21cd", "21hq", "21ke"},
            CpuArchitecture::IntelCoreUltra,
            EcPortType::Type1_1604,
            2, false, false, 5000, 5000,
            MakeSensors("cpu", "aps", "crd", "x7b", "no5", "x7d", "bat", "skn", "bus", "pci", "pwr", "xc3"),
            "no5,x7b",
            23, 31, 40,
            {{54, 0, 0, 0}, {62, 1, 1, 3}, {70, 2, 0, 3}, {78, 4, 0, 3}, {86, 7, 0, 3}, {93, 128, 0, 0}},
            {{48, 0, 0, 0}, {56, 1, 0, 3}, {65, 3, 0, 3}, {74, 5, 0, 3}, {84, 7, 0, 3}, {92, 128, 0, 0}},
            {{42, 0, 0, 0}, {52, 2, 0, 2}, {62, 4, 0, 3}, {72, 6, 0, 3}, {82, 7, 0, 3}, {90, 128, 0, 0}},
            {},
            "Convertible CNC aluminum chassis; moderate fan ramp preserves tablet-mode acoustic comfort.",
            false, "", EcLayout::Classic
        },

        // =====================================================================
        // T SERIES (2020-2026)
        // =====================================================================
        {
            "t14-t14s-gen1-4-intel",
            ThinkPadSeries::T,
            "ThinkPad T14 / T14s Gen 1–4 (Intel)",
            2020, 2023,
            "Gen 1 (2020), Gen 2 (2021), Gen 3 (2022), Gen 4 (2023)",
            {"t14 gen 1", "t14 gen 2", "t14 gen 3", "t14 gen 4", "t14s gen 1", "t14s gen 2", "t14s gen 3", "t14s gen 4", "20s0", "20s1", "20s2", "20s3"},
            CpuArchitecture::IntelCore,
            EcPortType::Type1_1604,
            // Measured on a real T14 Gen 1 (20S0S1MC00) with PawnIO direct EC:
            // ~6593 RPM at EC 0x2F=0x40, tachometer 0x1A0A decodes to 6666 (observed max).
            1, false, false, 6666, 0,
            MakeSensors("cpu", "aps", "pcm", "gpu", "no5", "x7d", "bat", "x7f", "bus", "pci", "pwr", "xc3"),
            "no5",
            24, 33, 41,
            {{53, 0, 0, 0}, {62, 1, 1, 3}, {70, 2, 0, 3}, {78, 4, 0, 3}, {86, 7, 0, 3}, {94, 128, 0, 0}},
            {{48, 0, 0, 0}, {56, 1, 0, 3}, {65, 3, 0, 3}, {74, 5, 0, 3}, {84, 7, 0, 3}, {92, 128, 0, 0}},
            {{42, 0, 0, 0}, {50, 2, 0, 2}, {60, 4, 0, 3}, {70, 6, 0, 3}, {80, 7, 0, 3}, {88, 64, 0, 3}, {94, 128, 0, 0}},
            {},
            "Mainstream enterprise 14-inch Intel chassis; single high-CFM blower fan.",
            true,
            "docs/T14_GEN1_HARDWARE_VALIDATION.md — 20S0S1MC00: 6637 rpm at 0x2F=0x40, L7 ~4257 rpm, BIOS 0x80 restore verified",
            EcLayout::Classic
        },
        {
            "t14-t14s-gen5-7-ultra",
            ThinkPadSeries::T,
            "ThinkPad T14 / T14s Gen 5–7 (Core Ultra)",
            2024, 2026,
            "Gen 5 (2024), Gen 6 (2025), Gen 7 (2026)",
            {"t14 gen 5", "t14 gen 6", "t14 gen 7", "t14s gen 5", "t14s gen 6 intel", "21ml", "21ls"},
            CpuArchitecture::IntelCoreUltra,
            EcPortType::Type1_1604,
            1, false, false, 4800, 0,
            MakeSensors("cpu", "aps", "npu", "gpu", "no5", "vrm", "bat", "skn", "bus", "pci", "pwr", "xc3"),
            "no5",
            23, 31, 40,
            {{55, 0, 0, 0}, {63, 1, 1, 3}, {71, 2, 0, 3}, {79, 4, 0, 3}, {87, 7, 0, 3}, {94, 128, 0, 0}},
            {{48, 0, 0, 0}, {57, 1, 0, 3}, {66, 3, 0, 3}, {75, 5, 0, 3}, {84, 7, 0, 3}, {92, 128, 0, 0}},
            {{42, 0, 0, 0}, {52, 2, 0, 2}, {62, 4, 0, 3}, {72, 6, 0, 3}, {81, 7, 0, 3}, {89, 64, 0, 3}, {95, 128, 0, 0}},
            {},
            "CRU-friendly rear-vented Core Ultra T14; improved laminar exhaust reduces whistle. Unverified: 2024+ EC layouts vary; see kernel bug 221228. Read-only until a report proves the map.",
            false, "", EcLayout::Classic
        },
        {
            "t14-t14s-gen1-6-amd",
            ThinkPadSeries::T,
            "ThinkPad T14 / T14s Gen 1–6 (AMD Ryzen)",
            2020, 2026,
            "Gen 1–4 Ryzen PRO (2020–2023), Gen 5–6 Ryzen AI PRO (2024–2026)",
            {"t14 gen 1", "t14 gen 1 amd", "t14 gen 2 amd", "t14 gen 3 amd", "t14 gen 4 amd", "t14 gen 5 amd", "t14 gen 6 amd", "t14s", "ryzen", "20ud", "20ue"},
            CpuArchitecture::AmdRyzenAI,
            EcPortType::Type1_1604,
            1, false, false, 4800, 0,
            MakeSensors("cpu", "aps", "stt", "gpu", "no5", "vrm", "bat", "skn", "bus", "pci", "pwr", "xc3"),
            "no5",
            23, 32, 40,
            {{56, 0, 0, 0}, {64, 1, 2, 3}, {72, 2, 1, 3}, {80, 4, 0, 3}, {88, 7, 0, 3}, {95, 128, 0, 0}},
            {{50, 0, 0, 0}, {58, 1, 1, 3}, {67, 3, 0, 3}, {76, 5, 0, 3}, {85, 7, 0, 3}, {93, 128, 0, 0}},
            {{44, 0, 0, 0}, {54, 2, 0, 3}, {64, 4, 0, 3}, {74, 6, 0, 3}, {82, 7, 0, 2}, {90, 64, 0, 3}, {96, 128, 0, 0}},
            {},
            "AMD Ryzen / Ryzen AI PRO; tuned +2C rising hysteresis to absorb brief boost temperature spikes.",
            false, "", EcLayout::Classic
        },
        {
            "t14s-gen6-snapdragon",
            ThinkPadSeries::T,
            "ThinkPad T14s Gen 6 (Snapdragon X Elite)",
            2024, 2026,
            "Gen 6 ARM64 (2024–2026)",
            {"t14s gen 6", "21n1", "21n2", "snapdragon", "x1e", "arm64"},
            CpuArchitecture::SnapdragonX,
            EcPortType::WmiAcpiOnly,
            2, false, false, 4200, 4200,
            MakeSensors("cpu", "aps", "npu", "gpu", "no5", "pmi", "bat", "skn", "bus", "pci", "pwr", "xc3"),
            "no5",
            20, 27, 35,
            {{58, 0, 0, 0}, {66, 1, 2, 4}, {74, 2, 1, 3}, {82, 4, 0, 3}, {90, 128, 0, 0}},
            {{52, 0, 0, 0}, {60, 1, 1, 3}, {68, 3, 0, 3}, {76, 5, 0, 3}, {86, 128, 0, 0}},
            {{46, 0, 0, 0}, {55, 2, 0, 3}, {64, 4, 0, 3}, {74, 6, 0, 3}, {84, 128, 0, 0}},
            {},
            "Windows on ARM64; operates exclusively via Native WMI/ACPI thermal profiles (no x86 EC port I/O). Unverified: ARM64 uses WMI/ACPI only; no direct EC path validated.",
            false, "", EcLayout::Classic
        },
        {
            "t15-t16-gen1-5",
            ThinkPadSeries::T,
            "ThinkPad T15 / T16 Gen 1–5",
            2020, 2026,
            "T15 Gen 1–2 (2020–2021), T16 Gen 1–5 (2022–2026)",
            {"t15", "t16 gen 1", "t16 gen 2", "t16 gen 3", "t16 gen 4", "t16 gen 5"},
            CpuArchitecture::IntelCoreUltra,
            EcPortType::Type1_1604,
            1, false, false, 4500, 0,
            MakeSensors("cpu", "aps", "pcm", "gpu", "no5", "vrm", "bat", "skn", "bus", "pci", "pwr", "xc3"),
            "no5",
            23, 31, 39,
            {{54, 0, 0, 0}, {62, 1, 1, 3}, {70, 2, 0, 3}, {78, 4, 0, 3}, {86, 7, 0, 3}, {94, 128, 0, 0}},
            {{48, 0, 0, 0}, {56, 1, 0, 3}, {64, 3, 0, 3}, {74, 5, 0, 3}, {84, 7, 0, 3}, {92, 128, 0, 0}},
            {{42, 0, 0, 0}, {50, 2, 0, 2}, {60, 4, 0, 3}, {70, 6, 0, 3}, {80, 7, 0, 3}, {90, 64, 0, 3}, {95, 128, 0, 0}},
            {},
            "16-inch enterprise workhorse (Intel & AMD); larger chassis provides extra passive headroom.",
            false, "", EcLayout::Classic
        },

        // =====================================================================
        // P SERIES WORKSTATIONS (2020-2026)
        // =====================================================================
        {
            "p1-gen3-6-intel",
            ThinkPadSeries::P,
            "ThinkPad P1 Gen 3–6",
            2020, 2023,
            "Gen 3 (2020), Gen 4 (2021), Gen 5 (2022), Gen 6 (2023)",
            {"p1 gen 3", "p1 gen 4", "p1 gen 5", "p1 gen 6", "20th", "20y3", "21dc", "21fv"},
            CpuArchitecture::IntelCore,
            EcPortType::Type1_1604,
            2, true, true, 4900, 5100,
            MakeSensors("cpu", "aps", "crd", "gpu", "no5", "vrm", "bat", "x7f", "bus", "pci", "pwr", "xc3"),
            "no5",
            26, 36, 46,
            {{52, 0, 0, 0}, {60, 1, 1, 3}, {68, 3, 0, 3}, {76, 5, 0, 3}, {85, 7, 0, 2}, {92, 128, 0, 0}},
            {{46, 0, 0, 0}, {55, 1, 0, 3}, {64, 3, 0, 3}, {73, 5, 0, 3}, {82, 7, 0, 3}, {90, 128, 0, 0}},
            {{40, 0, 0, 0}, {48, 2, 0, 2}, {58, 4, 0, 3}, {68, 6, 0, 3}, {77, 7, 0, 2}, {85, 64, 0, 3}, {93, 128, 0, 0}},
            {{42, 0, 0, 0}, {52, 2, 0, 3}, {62, 4, 0, 3}, {72, 6, 0, 3}, {80, 7, 0, 2}, {88, 128, 0, 0}},
            "Thin mobile workstation with Vapor Chamber (Gen 4+); dual-fan EC 0x31 selector (CPU + RTX).",
            false, "", EcLayout::Classic
        },
        {
            "p1-gen7-9-ultra",
            ThinkPadSeries::P,
            "ThinkPad P1 Gen 7–9",
            2024, 2026,
            "Gen 7 (2024), Gen 8 (2025), Gen 9 (2026)",
            {"p1 gen 7", "p1 gen 8", "p1 gen 9", "21kv", "21kw"},
            CpuArchitecture::IntelCoreUltra,
            EcPortType::Type1_1604,
            2, true, true, 5100, 5200,
            MakeSensors("cpu", "aps", "npu", "gpu", "no5", "vrm", "bat", "skn", "bus", "pci", "pwr", "xc3"),
            "no5",
            25, 34, 44,
            {{54, 0, 0, 0}, {62, 1, 1, 3}, {70, 2, 0, 3}, {78, 4, 0, 3}, {86, 7, 0, 3}, {93, 128, 0, 0}},
            {{48, 0, 0, 0}, {56, 1, 0, 3}, {64, 3, 0, 3}, {74, 5, 0, 3}, {82, 7, 0, 3}, {91, 128, 0, 0}},
            {{42, 0, 0, 0}, {50, 2, 0, 2}, {60, 4, 0, 3}, {70, 6, 0, 3}, {78, 7, 0, 2}, {86, 64, 0, 3}, {94, 128, 0, 0}},
            {{44, 0, 0, 0}, {54, 2, 0, 3}, {64, 4, 0, 3}, {74, 6, 0, 3}, {82, 7, 0, 2}, {90, 128, 0, 0}},
            "Core Ultra H + RTX Ada/Blackwell; liquid metal + vapor chamber; supports independent Fan 1/2 tuning. Unverified: 2024+ EC layouts vary; see kernel bug 221228. Read-only until a report proves the map.",
            false, "", EcLayout::Classic
        },
        {
            "p16-gen1-3-workstation",
            ThinkPadSeries::P,
            "ThinkPad P15 / P17 / P16 Gen 1–3",
            2020, 2026,
            "P15/P17 (2020–2021), P16 Gen 1–3 (2022–2026)",
            {"p15", "p17", "p16 gen 1", "p16 gen 2", "p16 gen 3", "21d6", "21fa"},
            CpuArchitecture::IntelCore,
            EcPortType::Type1_1604,
            2, true, true, 4400, 4600,
            MakeSensors("cpu", "aps", "crd", "gpu", "no5", "vrm", "bat", "pwr", "bus", "pci", "pwr", "xc3"),
            "no5",
            27, 37, 47,
            {{52, 0, 0, 0}, {60, 1, 1, 3}, {68, 3, 0, 3}, {76, 5, 0, 3}, {85, 7, 0, 3}, {93, 128, 0, 0}},
            {{45, 0, 0, 0}, {54, 1, 0, 3}, {62, 3, 0, 3}, {72, 5, 0, 3}, {80, 7, 0, 3}, {90, 128, 0, 0}},
            {{40, 0, 0, 0}, {48, 2, 0, 2}, {56, 4, 0, 3}, {66, 6, 0, 3}, {75, 7, 0, 2}, {83, 64, 0, 3}, {92, 128, 0, 0}},
            {{40, 0, 0, 0}, {50, 2, 0, 3}, {60, 4, 0, 3}, {70, 6, 0, 3}, {78, 7, 0, 2}, {86, 128, 0, 0}},
            "Full-power HX-class workstation with dual blowers; ideal for independent CPU (Fan 1) & GPU (Fan 2) curves. Unverified: 2024+ EC layouts vary; see kernel bug 221228. Read-only until a report proves the map.",
            false, "", EcLayout::Classic
        },
        {
            "p14s-p16s-gen1-6",
            ThinkPadSeries::P,
            "ThinkPad P14s / P15s / P16s Gen 1–6",
            2020, 2026,
            "Gen 1–6 Intel & AMD (2020–2026)",
            {"p14s", "p15s", "p16s", "21g2", "21ks", "21me"},
            CpuArchitecture::IntelCoreUltra,
            EcPortType::Type1_1604,
            2, false, false, 4800, 4800,
            MakeSensors("cpu", "aps", "crd", "gpu", "no5", "vrm", "bat", "skn", "bus", "pci", "pwr", "xc3"),
            "no5",
            24, 33, 42,
            {{54, 0, 0, 0}, {62, 1, 1, 3}, {70, 2, 0, 3}, {78, 4, 0, 3}, {86, 7, 0, 3}, {94, 128, 0, 0}},
            {{48, 0, 0, 0}, {56, 1, 0, 3}, {64, 3, 0, 3}, {74, 5, 0, 3}, {83, 7, 0, 3}, {91, 128, 0, 0}},
            {{42, 0, 0, 0}, {50, 2, 0, 2}, {60, 4, 0, 3}, {70, 6, 0, 3}, {79, 7, 0, 2}, {87, 64, 0, 3}, {94, 128, 0, 0}},
            {},
            "Mobile workstation ultrabook; P14s Gen 5/6 Intel uses dual-fan cooling with unified EC speed control. Unverified: 2024+ EC layouts vary; see kernel bug 221228. Read-only until a report proves the map.",
            false, "", EcLayout::Classic
        },

        // =====================================================================
        // Z SERIES (2022-2024)
        // =====================================================================
        {
            "z13-gen1-2-amd",
            ThinkPadSeries::Z,
            "ThinkPad Z13 Gen 1–2",
            2022, 2024,
            "Gen 1 (2022), Gen 2 (2023–2024)",
            {"z13 gen 1", "z13 gen 2", "21d2", "21jv"},
            CpuArchitecture::AmdRyzen,
            EcPortType::Type1_1604,
            2, false, false, 5300, 5300,
            MakeSensors("cpu", "aps", "stt", "gpu", "no5", "vrm", "bat", "skn", "bus", "pci", "pwr", "xc3"),
            "no5",
            22, 31, 40,
            {{56, 0, 0, 0}, {64, 1, 2, 3}, {72, 2, 1, 3}, {80, 4, 0, 3}, {88, 7, 0, 3}, {95, 128, 0, 0}},
            {{50, 0, 0, 0}, {58, 1, 1, 3}, {66, 3, 0, 3}, {76, 5, 0, 3}, {84, 7, 0, 3}, {92, 128, 0, 0}},
            {{44, 0, 0, 0}, {54, 2, 0, 3}, {64, 4, 0, 3}, {74, 6, 0, 3}, {82, 7, 0, 2}, {90, 128, 0, 0}},
            {},
            "AMD Ryzen PRO ultra-compact CNC aluminum chassis; historical TPFanCtrl2 dual-fan EC layout, unverified in v3.1.",
            false, "", EcLayout::Classic
        },
        {
            "z16-gen1-2-amd",
            ThinkPadSeries::Z,
            "ThinkPad Z16 Gen 1–2",
            2022, 2024,
            "Gen 1 (2022), Gen 2 (2023–2024)",
            {"z16 gen 1", "z16 gen 2", "21d4", "21jx"},
            CpuArchitecture::AmdRyzen,
            EcPortType::Type1_1604,
            2, true, true, 4700, 4800,
            MakeSensors("cpu", "aps", "stt", "gpu", "no5", "vrm", "bat", "skn", "bus", "pci", "pwr", "xc3"),
            "no5",
            24, 33, 43,
            {{54, 0, 0, 0}, {62, 1, 1, 3}, {70, 2, 0, 3}, {78, 4, 0, 3}, {86, 7, 0, 3}, {94, 128, 0, 0}},
            {{48, 0, 0, 0}, {56, 1, 0, 3}, {65, 3, 0, 3}, {74, 5, 0, 3}, {83, 7, 0, 3}, {91, 128, 0, 0}},
            {{42, 0, 0, 0}, {50, 2, 0, 2}, {60, 4, 0, 3}, {70, 6, 0, 3}, {79, 7, 0, 2}, {88, 64, 0, 3}, {95, 128, 0, 0}},
            {{44, 0, 0, 0}, {54, 2, 0, 3}, {64, 4, 0, 3}, {74, 6, 0, 3}, {82, 7, 0, 2}, {90, 128, 0, 0}},
            "AMD Ryzen H + Radeon RX 6500M/6550M dual-fan vapor chamber; historical TPFanCtrl2 layout, unverified in v3.1.",
            false, "", EcLayout::Classic
        },

        // =====================================================================
        // L SERIES (2020-2026)
        // =====================================================================
        {
            "l13-l14-l15-l16-gen1-7",
            ThinkPadSeries::L,
            "ThinkPad L13 / L14 / L15 / L16 Gen 1–7",
            2020, 2026,
            "Gen 1–7 Intel & AMD (2020–2026)",
            {"l13", "l14", "l15", "l16"},
            CpuArchitecture::IntelCoreUltra,
            EcPortType::Type1_1604,
            1, false, false, 4500, 0,
            MakeSensors("cpu", "aps", "pcm", "gpu", "no5", "x7d", "bat", "x7f", "bus", "pci", "pwr", "xc3"),
            "no5,gpu",
            25, 33, 41,
            {{54, 0, 0, 0}, {62, 1, 1, 3}, {70, 2, 0, 3}, {78, 4, 0, 3}, {86, 7, 0, 3}, {94, 128, 0, 0}},
            {{48, 0, 0, 0}, {56, 1, 0, 3}, {65, 3, 0, 3}, {74, 5, 0, 3}, {84, 7, 0, 3}, {92, 128, 0, 0}},
            {{42, 0, 0, 0}, {52, 2, 0, 2}, {62, 4, 0, 3}, {72, 6, 0, 3}, {81, 7, 0, 3}, {90, 128, 0, 0}},
            {},
            "Enterprise value series (Intel & AMD); single blower fan with conservative BIOS thermal trip. Unverified: TPACPI_FAN_NS models use 0x93/0x95, not 0x2F/0x84.",
            false, "", EcLayout::Classic
        },

        // =====================================================================
        // E SERIES (2020-2026)
        // =====================================================================
        {
            "e14-e15-e16-gen1-8",
            ThinkPadSeries::E,
            "ThinkPad E14 / E15 / E16 Gen 1–8",
            2020, 2026,
            "Gen 1–8 Intel & AMD (2020–2026)",
            {"e14", "e15", "e16"},
            CpuArchitecture::AmdRyzenAI,
            EcPortType::Type1_1604,
            1, false, false, 4600, 0,
            MakeSensors("cpu", "aps", "pcm", "gpu", "no5", "x7d", "bat", "x7f", "bus", "pci", "pwr", "xc3"),
            "no5",
            25, 34, 42,
            {{55, 0, 0, 0}, {63, 1, 1, 3}, {71, 2, 0, 3}, {79, 4, 0, 3}, {87, 7, 0, 3}, {95, 128, 0, 0}},
            {{48, 0, 0, 0}, {57, 1, 0, 3}, {66, 3, 0, 3}, {75, 5, 0, 3}, {84, 7, 0, 3}, {92, 128, 0, 0}},
            {{42, 0, 0, 0}, {52, 2, 0, 2}, {62, 4, 0, 3}, {72, 6, 0, 3}, {82, 7, 0, 3}, {91, 128, 0, 0}},
            {},
            "SMB ThinkPad E-series (Intel Core / Core Ultra & AMD Ryzen); single fan; uses Type1 EC or WMI fallback. Unverified: E14 Gen 7 reports non-standard EC firmware (kernel bug 220796).",
            false, "", EcLayout::Classic
        }
    };
    return models;
}

const ThinkPadModelProfile* ModelDatabase::FindById(const std::string& id) {
    for (const auto& m : AllModels()) {
        if (m.id == id) return &m;
    }
    return nullptr;
}

const ThinkPadModelProfile& ModelDatabase::DefaultModel() {
    if (const auto* p = FindById("p1-gen7-9-ultra")) return *p;
    return AllModels().front();
}

const ThinkPadModelProfile& ModelDatabase::DetectFromSmbios(
    const std::string& productVersion,
    const std::string& systemSku,
    CpuArchitecture detectedArch) {
    const std::string haystack = ToLower(productVersion + " " + systemSku);
    int bestScore = -1;
    const ThinkPadModelProfile* best = &DefaultModel();

    const bool detIntel = (detectedArch == CpuArchitecture::IntelCore || detectedArch == CpuArchitecture::IntelCoreUltra);
    const bool detAmd = (detectedArch == CpuArchitecture::AmdRyzen || detectedArch == CpuArchitecture::AmdRyzenAI);

    for (const auto& m : AllModels()) {
        int score = 0;
        for (const auto& tok : m.smbiosTokens) {
            if (!tok.empty() && haystack.contains(tok)) {
                score += static_cast<int>(tok.size()) * 10;
            }
        }
        const bool modIntel = (m.cpuArch == CpuArchitecture::IntelCore || m.cpuArch == CpuArchitecture::IntelCoreUltra);
        const bool modAmd = (m.cpuArch == CpuArchitecture::AmdRyzen || m.cpuArch == CpuArchitecture::AmdRyzenAI);
        if ((detIntel && modIntel) || (detAmd && modAmd)) {
            score += 25;
        }
        if (m.cpuArch == detectedArch) {
            score += 10;
        }
        if (detectedArch == CpuArchitecture::SnapdragonX && m.cpuArch == CpuArchitecture::SnapdragonX) {
            score += 50;
        }
        if (score > bestScore) {
            bestScore = score;
            best = &m;
        }
    }
    return *best;
}

std::vector<const ThinkPadModelProfile*> ModelDatabase::FilterModels(
    std::optional<ThinkPadSeries> series,
    std::optional<CpuArchitecture> arch,
    const std::string& searchQuery) {
    std::vector<const ThinkPadModelProfile*> result;
    const std::string q = ToLower(searchQuery);

    for (const auto& m : AllModels()) {
        if (series.has_value() && m.series != *series) continue;
        if (arch.has_value()) {
            // Group IntelCore + IntelCoreUltra or AmdRyzen + AmdRyzenAI nicely when filtering
            const bool wantIntel = (*arch == CpuArchitecture::IntelCore || *arch == CpuArchitecture::IntelCoreUltra);
            const bool isIntel = (m.cpuArch == CpuArchitecture::IntelCore || m.cpuArch == CpuArchitecture::IntelCoreUltra);
            const bool wantAmd = (*arch == CpuArchitecture::AmdRyzen || *arch == CpuArchitecture::AmdRyzenAI);
            const bool isAmd = (m.cpuArch == CpuArchitecture::AmdRyzen || m.cpuArch == CpuArchitecture::AmdRyzenAI);
            if (wantIntel && !isIntel) continue;
            if (wantAmd && !isAmd) continue;
            if (*arch == CpuArchitecture::SnapdragonX && m.cpuArch != CpuArchitecture::SnapdragonX) continue;
        }
        if (!q.empty()) {
            const std::string text = ToLower(m.modelName + " " + m.generations + " " + m.notes + " " + ArchToString(m.cpuArch));
            if (!text.contains(q)) continue;
        }
        result.push_back(&m);
    }
    return result;
}

void ModelDatabase::SwitchThermalProfile(
    AppConfig& config,
    const ThinkPadModelProfile& model,
    ThermalProfileKind profile) {
    config.modelProfileId = model.id;
    config.thermalProfile = profile;

    // Select curve for SM1 based on requested profile, and SM2 as complementary fallback
    switch (profile) {
        case ThermalProfileKind::Whisper:
            config.smartLevels1 = model.whisperCurve;
            config.smartLevels2 = model.balancedCurve;
            config.menuLabelSm1 = "Whisper";
            config.menuLabelSm2 = "Balanced";
            break;
        case ThermalProfileKind::Balanced:
            config.smartLevels1 = model.balancedCurve;
            config.smartLevels2 = model.perfCurve;
            config.menuLabelSm1 = "Balanced";
            config.menuLabelSm2 = "Performance";
            break;
        case ThermalProfileKind::Performance:
            config.smartLevels1 = model.perfCurve;
            config.smartLevels2 = model.whisperCurve;
            config.menuLabelSm1 = "Performance";
            config.menuLabelSm2 = "Whisper";
            break;
    }

    if (config.dualFanIndependent && !model.fan2PerfCurve.empty()) {
        config.fan2SmartLevels1 = model.fan2PerfCurve;
        config.fan2SmartLevels2 = model.fan2PerfCurve;
    } else {
        config.fan2SmartLevels1 = config.smartLevels1;
        config.fan2SmartLevels2 = config.smartLevels2;
    }

    if (config.fahrenheit) {
        auto toFahrCurve = [](std::vector<SmartLevelPoint>& curve) {
            for (auto& pt : curve) {
                pt.tempC = static_cast<int>(std::round(static_cast<double>(pt.tempC) * 9.0 / 5.0 + 32.0));
                if (pt.hystUp > 0) {
                    pt.hystUp = std::max(1, static_cast<int>(std::round(static_cast<double>(pt.hystUp) * 9.0 / 5.0)));
                }
                if (pt.hystDown > 0) {
                    pt.hystDown = std::max(1, static_cast<int>(std::round(static_cast<double>(pt.hystDown) * 9.0 / 5.0)));
                }
            }
        };
        toFahrCurve(config.smartLevels1);
        toFahrCurve(config.smartLevels2);
        toFahrCurve(config.fan2SmartLevels1);
        toFahrCurve(config.fan2SmartLevels2);
    }
}

void ModelDatabase::ApplyModelPreset(
    AppConfig& config,
    const ThinkPadModelProfile& model,
    ThermalProfileKind profile) {
    config.modelProfileId = model.id;
    config.sensorNames = model.defaultSensorNames;
    config.ignoreSensors = model.defaultIgnoreSensors;
    config.dualFanIndependent = model.independentDualFanControl && !model.fan2PerfCurve.empty();
    config.manualFansLinked = !config.dualFanIndependent;
    if (config.dualFanIndependent) {
        config.fan1SensorSource = "cpu";
        config.fan2SensorSource = "gpu";
    } else {
        config.fan1SensorSource = "max";
        config.fan2SensorSource = "max";
    }

    if (model.ecPortType == EcPortType::WmiAcpiOnly) {
        config.transportPreference = TransportTier::NativeWmiAcpi;
    }

    SwitchThermalProfile(config, model, profile);
}

} // namespace tpfan
