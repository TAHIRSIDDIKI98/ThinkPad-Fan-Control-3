#pragma once

#include "Types.hpp"
#include <optional>
#include <string>
#include <vector>

namespace tpfan {

class ModelDatabase {
public:
    static const std::vector<ThinkPadModelProfile>& AllModels();

    static const ThinkPadModelProfile* FindById(const std::string& id);

    static const ThinkPadModelProfile& DefaultModel();

    static const ThinkPadModelProfile& DetectFromSmbios(
        const std::string& productVersion,
        const std::string& systemSku,
        CpuArchitecture detectedArch);

    static std::vector<const ThinkPadModelProfile*> FilterModels(
        std::optional<ThinkPadSeries> series,
        std::optional<CpuArchitecture> arch,
        const std::string& searchQuery);

    static void ApplyModelPreset(
        AppConfig& config,
        const ThinkPadModelProfile& model,
        ThermalProfileKind profile);

    static void SwitchThermalProfile(
        AppConfig& config,
        const ThinkPadModelProfile& model,
        ThermalProfileKind profile);
};

} // namespace tpfan
