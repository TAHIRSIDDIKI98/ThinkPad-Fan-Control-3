#include "EcMemoryMap.hpp"

#include <algorithm>

namespace tpfan {

EcMemoryMap GetMemoryMapForProfile(const ThinkPadModelProfile& profile) {
    EcMemoryMap map;
    map.portType = profile.ecPortType;
    map.layout = profile.ecLayout;

    if (profile.ecPortType == EcPortType::Type2_66) {
        map.cmdPort = 0x66;
        map.dataPort = 0x62;
        map.fallbackCmdPort = 0x1604;
        map.fallbackDataPort = 0x1600;
        map.mapLabel = "ThinkPad EC Type2 (0x66/0x62)";
    } else if (profile.ecPortType == EcPortType::WmiAcpiOnly) {
        map.cmdPort = 0;
        map.dataPort = 0;
        map.fallbackCmdPort = 0;
        map.fallbackDataPort = 0;
        map.mapLabel = "Native WMI/ACPI Thermal Zones (ARM64/Locked)";
    } else {
        map.cmdPort = 0x1604;
        map.dataPort = 0x1600;
        map.fallbackCmdPort = 0x66;
        map.fallbackDataPort = 0x62;
        map.mapLabel = "ThinkPad EC Type1 (0x1604/0x1600)";
    }

    map.nsCtrlStatusReg = 0x93;
    map.nsSpeedReg = 0x95;

    if (profile.ecLayout == EcLayout::NonStandard) {
        // TPACPI_FAN_NS family (read-only in v3.1): control/status at 0x93, speed at 0x95.
        map.fanSwitchReg = 0x31;
        map.fanCtrlReg = 0x00;
        map.fanSpeedLowReg = 0x95;
        map.fanSpeedHighReg = 0x00;
        map.supportsDualFanSwitch = false;
        map.mapLabel += " · NS Layout (0x93/0x95 Read-Only)";
    } else {
        // Standard ThinkPad EC register map (2020-2026 X1, T, P, Z, L, E)
        map.fanSwitchReg = 0x31;      // Fan index selector (0x00=Fan1 CPU, 0x01=Fan2 GPU/AUX)
        map.fanCtrlReg = 0x2F;        // Fan duty control byte
        map.fanSpeedLowReg = 0x84;    // Tachometer LSB
        map.fanSpeedHighReg = 0x85;   // Tachometer MSB
        map.supportsDualFanSwitch = (profile.fanCount >= 2);
    }

    map.tempBank0Start = 0x78;    // Sensors 1..8 (0x78..0x7F)
    map.tempBank0Count = 8;
    map.tempBank1Start = 0xC0;    // Sensors 9..12 (0xC0..0xC3)
    map.tempBank1Count = 4;
    map.btEdrOffset = 58;
    map.btLegacyOffset = 59;
    map.rpmGlitchThreshold = 0x3FFF;

    switch (profile.series) {
        case ThinkPadSeries::X1:
            map.mapLabel += " · X1 Ultra-Thin Dual/Unified";
            break;
        case ThinkPadSeries::P:
            map.mapLabel += profile.independentDualFanControl
                ? " · P-Series Dual-Fan Workstation (0x31 Split)"
                : " · P-Series Workstation";
            break;
        case ThinkPadSeries::T:
            map.mapLabel += " · T-Series Enterprise";
            break;
        case ThinkPadSeries::Z:
            map.mapLabel += " · Z-Series Ryzen/Dual-Fan";
            break;
        case ThinkPadSeries::L:
            map.mapLabel += " · L-Series Enterprise";
            break;
        case ThinkPadSeries::E:
            map.mapLabel += " · E-Series SMB";
            break;
    }

    return map;
}

std::string FormatFanStopLabel(int level) {
    if (level == 128) return "BIOS";
    if (level == 64) return "MAX64";
    return "L" + std::to_string(std::clamp(level, 0, 7));
}

} // namespace tpfan
