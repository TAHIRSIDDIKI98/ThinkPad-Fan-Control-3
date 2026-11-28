#pragma once

#include "../core/Types.hpp"
#include "../hal/DynamicEcPortTransport.hpp"

#include <memory>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace tpfan {

struct SetupWizardInput {
    ThinkPadModelProfile model;
    AppConfig config;
    std::string layoutVerdict;
    std::string pawnioStatus;
    bool pawnioPresent = false;
    bool watchdogAlive = false;
};

struct SetupWizardResult {
    bool completed = false;
    bool allowUnverifiedWrites = false;
    ThermalProfileKind selectedProfile = ThermalProfileKind::Balanced;
    bool startWithWindows = false;
    bool openConsole = true;
};

#ifdef _WIN32
SetupWizardResult RunSetupWizardModal(
    HINSTANCE hInstance,
    HWND parentHwnd,
    const SetupWizardInput& input,
    std::shared_ptr<DynamicEcPortTransport> probeEc);
#else
inline SetupWizardResult RunSetupWizardModal(
    void*, void*, const SetupWizardInput&, std::shared_ptr<DynamicEcPortTransport>) {
    return {};
}
#endif

} // namespace tpfan
