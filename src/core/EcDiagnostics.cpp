#include "EcDiagnostics.hpp"
#include "EcMemoryMap.hpp"

#include <algorithm>
#include <cstdio>
#include <sstream>

namespace tpfan {

namespace {

bool IsUnreservedUrlChar(unsigned char c) noexcept {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
        return true;
    }
    return c == '-' || c == '_' || c == '.' || c == '~';
}

std::string PercentEncode(const std::string& s) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(s.size() * 2);
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        if (IsUnreservedUrlChar(c)) {
            out.push_back(ch);
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0x0F]);
            out.push_back(kHex[c & 0x0F]);
        }
    }
    return out;
}

std::string Hex2(uint8_t v) {
    char buf[8];
    std::snprintf(buf, sizeof(buf), "0x%02X", v);
    return buf;
}

std::string Hex4(uint16_t v) {
    char buf[8];
    std::snprintf(buf, sizeof(buf), "0x%04X", v);
    return buf;
}

} // namespace

EcLayout DetectLayout(const EcProbeSample& s) {
    if (!s.readable) {
        return EcLayout::Unknown;
    }

    const int rpm = (static_cast<int>(s.tachHi) << 8) | static_cast<int>(s.tachLo);
    const bool classicCtrl = IsWritableFanLevel(static_cast<int>(s.fanCtrlReg));
    const bool classicRpm = (rpm > 0 && rpm < 0x3FFF);
    const bool classicCpuTemp = (s.temps[0] >= 15 && s.temps[0] <= 110);

    if (classicCtrl && classicRpm && classicCpuTemp) {
        return EcLayout::Classic;
    }

    if (s.reg93 == 0x04 || s.reg95 >= 40) {
        return EcLayout::NonStandard;
    }

    return EcLayout::Unknown;
}

std::string LayoutLabel(EcLayout l) {
    switch (l) {
        case EcLayout::Classic: return "Classic";
        case EcLayout::NonStandard: return "NonStandard";
        case EcLayout::Unknown: return "Unknown";
    }
    return "Unknown";
}

std::string DetectLayoutReason(const EcProbeSample& s) {
    if (!s.readable) {
        return "EC probe did not return readable telemetry.";
    }
    const EcLayout layout = DetectLayout(s);
    const int rpm = (static_cast<int>(s.tachHi) << 8) | static_cast<int>(s.tachLo);
    if (layout == EcLayout::Classic) {
        return "Classic 0x2F control byte, live 0x84/0x85 tach (" + std::to_string(rpm) +
               " rpm), and CPU sensor (" + std::to_string(s.temps[0]) + " C) verified.";
    }
    if (layout == EcLayout::NonStandard) {
        return "Classic 0x2F/0x84 checks failed while NS registers (0x93=" + Hex2(s.reg93) +
               ", 0x95=" + std::to_string(s.reg95) + ") indicate TPACPI_FAN_NS.";
    }
    return "Readable EC bytes did not satisfy Classic or NonStandard register signatures.";
}

std::string RedactSerial(const std::string& serial) {
    if (serial.size() <= 4) {
        return serial;
    }
    std::string out = serial.substr(0, 4);
    out.append(serial.size() - 4, '*');
    return out;
}

std::string BuildReportText(const EcReportInput& in) {
    const EcLayout layout = DetectLayout(in.sample);
    const int rpm = (static_cast<int>(in.sample.tachHi) << 8) | static_cast<int>(in.sample.tachLo);
    const std::string reason = DetectLayoutReason(in.sample);
    const std::string redactedSku = in.sku.empty() ? "(unavailable)" : RedactSerial(in.sku);
    const std::string timestamp = in.generatedUtc.empty() ? "UTC-unknown" : in.generatedUtc;

    std::ostringstream out;
    out << "TPFanCtrl3 EC report — " << (in.appVersion.empty() ? kAppVersion : in.appVersion) << "\r\n";
    out << "Generated: " << timestamp << "\r\n";
    out << "Model: " << in.modelName << " [" << in.modelId << "]\r\n";
    out << "SMBIOS: " << (in.smbios.empty() ? "(unavailable)" : in.smbios) << "\r\n";
    out << "SKU: " << redactedSku << "\r\n";
    out << "CPU: " << (in.cpu.empty() ? "(unavailable)" : in.cpu) << "\r\n";
    out << "BIOS: " << (in.biosVersion.empty() ? "(unavailable)" : in.biosVersion)
        << "   EC: " << (in.ecVersion.empty() ? "(unavailable)" : in.ecVersion) << "\r\n";
    out << "Windows: " << (in.windowsBuild.empty() ? "(unavailable)" : in.windowsBuild)
        << "   PawnIO: " << (in.pawnioVersion.empty() ? "not installed" : in.pawnioVersion) << "\r\n";
    out << "Transport: " << (in.transportLabel.empty() ? "(none)" : in.transportLabel)
        << "   Ports: ctrl=" << Hex4(in.sample.ctrlPort)
        << " data=" << Hex4(in.sample.dataPort) << "\r\n\r\n";

    out << "Layout verdict: " << LayoutLabel(layout) << " — " << reason << "\r\n";
    out << "Fan control reg: " << Hex2(in.sample.fanCtrlReg) << " (0x2F classic)\r\n";
    out << "Fan switch reg:  " << Hex2(in.sample.fanSwitchReg) << "\r\n";
    out << "Tachometer:      " << Hex2(in.sample.tachLo) << " / " << Hex2(in.sample.tachHi)
        << " -> " << rpm << " rpm\r\n";
    out << "NS candidates:   0x93=" << Hex2(in.sample.reg93)
        << " 0x95=" << Hex2(in.sample.reg95) << "\r\n";

    out << "Temps 0x78-0x7F:";
    for (int i = 0; i < 8; ++i) {
        out << " " << in.sample.temps[static_cast<size_t>(i)];
    }
    out << "\r\n";
    out << "Temps 0xC0-0xC3:";
    for (int i = 8; i < 12; ++i) {
        out << " " << in.sample.temps[static_cast<size_t>(i)];
    }
    out << "\r\n";
    out << "Sensors:";
    for (size_t i = 0; i < 12; ++i) {
        out << " S" << (i + 1) << "(" << in.sensorNames[i] << ")=" << in.sample.temps[i];
    }
    out << "\r\n";

    out << "Full 0x00-0xFF scan: " << (in.includeFullScan ? "included" : "omitted") << "\r\n";
    if (in.includeFullScan) {
        for (int row = 0; row < 16; ++row) {
            char hdr[16];
            std::snprintf(hdr, sizeof(hdr), "%02X:", row * 16);
            out << hdr;
            for (int col = 0; col < 16; ++col) {
                char cell[8];
                std::snprintf(cell, sizeof(cell), " %02X", in.fullScan[static_cast<size_t>(row * 16 + col)]);
                out << cell;
            }
            out << "\r\n";
        }
    }

    return out.str();
}

std::string BuildIssueUrl(const EcReportInput& in, const std::string& reportText) {
    const std::string layout = LayoutLabel(DetectLayout(in.sample));
    const std::string model = in.modelName.empty() ? in.modelId : in.modelName;
    const std::string title = "EC report: " + (model.empty() ? std::string("Unknown ThinkPad") : model) +
                              " (" + layout + ")";

    std::string bodyText = "```text\n" + reportText + "\n```";
    if (bodyText.size() >= 6000) {
        bodyText = "EC diagnostic report exceeded URL limit — report attached as file (TPFanCtrl3-ECREPORT-*.txt).\n\n"
                   "Model: " + model + " [" + in.modelId + "]\nLayout verdict: " + layout;
    }

    return "https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/issues/new?title=" +
           PercentEncode(title) + "&body=" + PercentEncode(bodyText);
}

std::string BuildIssueUrl(const std::string& reportText) {
    std::string modelName = "Unknown ThinkPad";
    std::string layout = "Unknown";

    auto extractLine = [&](const std::string& prefix) -> std::string {
        const size_t pos = reportText.find(prefix);
        if (pos == std::string::npos) return {};
        const size_t start = pos + prefix.size();
        const size_t end = reportText.find_first_of("\r\n", start);
        return reportText.substr(start, end == std::string::npos ? std::string::npos : (end - start));
    };

    const std::string modelLine = extractLine("Model: ");
    if (!modelLine.empty()) {
        const size_t bracket = modelLine.find(" [");
        modelName = (bracket != std::string::npos) ? modelLine.substr(0, bracket) : modelLine;
    }
    const std::string layoutLine = extractLine("Layout verdict: ");
    if (!layoutLine.empty()) {
        const size_t dash = layoutLine.find(" — ");
        const size_t space = layoutLine.find(' ');
        const size_t cut = std::min(dash, space);
        layout = (cut != std::string::npos) ? layoutLine.substr(0, cut) : layoutLine;
    }

    const std::string title = "EC report: " + modelName + " (" + layout + ")";
    std::string bodyText = "```text\n" + reportText + "\n```";
    if (bodyText.size() >= 6000) {
        bodyText = "EC diagnostic report exceeded URL limit — report attached.\n\nModel: " +
                   modelName + "\nLayout verdict: " + layout;
    }

    return "https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/issues/new?title=" +
           PercentEncode(title) + "&body=" + PercentEncode(bodyText);
}

} // namespace tpfan
