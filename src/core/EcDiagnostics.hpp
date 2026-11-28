#pragma once

#include "Types.hpp"

#include <array>
#include <cstdint>
#include <string>

namespace tpfan {

struct EcProbeSample {
    uint8_t fanCtrlReg = 0;      // classic 0x2F
    uint8_t fanSwitchReg = 0;    // classic 0x31
    uint8_t tachLo = 0, tachHi = 0;   // classic 0x84/0x85
    uint8_t reg93 = 0, reg95 = 0;     // NS candidates (0x93 / 0x95)
    std::array<int, 12> temps{};
    uint16_t ctrlPort = 0, dataPort = 0;
    bool readable = false;
};

struct EcReportInput {
    std::string appVersion;
    std::string modelId;
    std::string modelName;
    std::string smbios;
    std::string sku;
    std::string cpu;
    std::string biosVersion;
    std::string ecVersion;
    std::string windowsBuild;
    std::string pawnioVersion;
    std::string transportLabel;
    std::string generatedUtc;
    std::array<std::string, 12> sensorNames = {
        "cpu", "aps", "crd", "gpu", "no5", "x7d",
        "bat", "x7f", "bus", "pci", "pwr", "xc3"
    };
    EcProbeSample sample;
    bool includeFullScan = false;
    std::array<uint8_t, 256> fullScan{};
};

// Layout detection rules:
// - Classic: readable AND fanCtrlReg in IsWritableFanLevel allowlist AND
//   0x84/0x85 decode to 0 < rpm < 0x3FFF AND temps[0] (CPU) in [15, 110].
// - NonStandard: readable AND Classic checks fail AND (reg93 == 0x04 OR reg95 in [40, 255]).
// - Unknown: not readable OR readable without matching Classic or NonStandard.
[[nodiscard]] EcLayout DetectLayout(const EcProbeSample& s);
[[nodiscard]] std::string LayoutLabel(EcLayout l);
[[nodiscard]] std::string DetectLayoutReason(const EcProbeSample& s);
[[nodiscard]] std::string RedactSerial(const std::string& serial);
[[nodiscard]] std::string BuildReportText(const EcReportInput& in);
[[nodiscard]] std::string BuildIssueUrl(const EcReportInput& in, const std::string& reportText);
[[nodiscard]] std::string BuildIssueUrl(const std::string& reportText);

} // namespace tpfan
