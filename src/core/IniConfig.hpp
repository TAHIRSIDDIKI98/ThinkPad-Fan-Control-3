#pragma once

#include "Types.hpp"
#include <string>
#include <vector>

namespace tpfan {

class IniConfig {
public:
    static std::string DefaultIniText();

    static AppConfig CreateDefault();

    static AppConfig Parse(const std::string& iniText);

    static std::string Serialize(const AppConfig& config, const ThinkPadModelProfile* model = nullptr);

    static ValidationReport Validate(const AppConfig& config, const ThinkPadModelProfile* model = nullptr);

    static void ConvertTemperatureUnit(AppConfig& config, bool toFahrenheit);

    static void SanitizeCurve(std::vector<SmartLevelPoint>& curve, bool fahrenheit);

    static bool AutoFix(AppConfig& config, const ThinkPadModelProfile* model = nullptr, const std::string& issueCode = "");
};

} // namespace tpfan
