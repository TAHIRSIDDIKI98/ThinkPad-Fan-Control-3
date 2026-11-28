#include "VirtualEcTransport.hpp"
#include "../core/EcMemoryMap.hpp"

#include <algorithm>
#include <cmath>

namespace tpfan {

VirtualEcTransport::VirtualEcTransport(const ThinkPadModelProfile& profile)
    : profile_(profile) {}

bool VirtualEcTransport::Initialize() {
    return true;
}

void VirtualEcTransport::Shutdown() {
    fan1Ctrl_ = 0x80;
    fan2Ctrl_ = 0x80;
}

void VirtualEcTransport::SetModelProfile(const ThinkPadModelProfile& profile) {
    profile_ = profile;
}

void VirtualEcTransport::SetWorkload(int cpuLoadPct, int gpuLoadPct, int ambientC) {
    cpuLoadPct_ = std::clamp(cpuLoadPct, 0, 100);
    gpuLoadPct_ = std::clamp(gpuLoadPct, 0, 100);
    ambientC_ = std::clamp(ambientC, 15, 40);
}

void VirtualEcTransport::InjectReadError(bool failNextRead) {
    failNextRead_ = failNextRead;
}

void VirtualEcTransport::InjectFanFault(bool stallFan1) {
    fan1Stalled_ = stallFan1;
}

int VirtualEcTransport::LevelToRpm(int level, int maxRpm, int tempC) {
    if (maxRpm <= 0) return 0;
    if (level == 0x80) {
        if (tempC < 52) return 0;
        const double ratio = std::clamp((tempC - 48.0) / 42.0, 0.2, 0.95);
        return static_cast<int>(std::round(maxRpm * ratio));
    }
    if (level == 0) return 0;
    if (level == 64) return maxRpm;
    constexpr double kRatios[8] = {0.0, 0.34, 0.44, 0.54, 0.64, 0.74, 0.84, 0.94};
    const int idx = std::clamp(level, 0, 7);
    return static_cast<int>(std::round(maxRpm * kRatios[idx]));
}

bool VirtualEcTransport::ReadTelemetry(EcRawState& outState) {
    outState = EcRawState{};
    if (failNextRead_) {
        failNextRead_ = false;
        outState.valid = false;
        return false;
    }

    const int fan1Rpm = fan1Stalled_ ? 0 : LevelToRpm(fan1Ctrl_, profile_.maxSafeRpm1, static_cast<int>(cpuTempC_));
    const int fan2Rpm = (profile_.fanCount >= 2)
                            ? LevelToRpm(fan2Ctrl_, profile_.maxSafeRpm2, static_cast<int>(gpuTempC_))
                            : 0;

    const double cooling1 = (profile_.maxSafeRpm1 > 0)
                                ? (static_cast<double>(fan1Rpm) / profile_.maxSafeRpm1) * 28.0
                                : 0.0;
    const double cooling2 = (profile_.fanCount >= 2 && profile_.maxSafeRpm2 > 0)
                                ? (static_cast<double>(fan2Rpm) / profile_.maxSafeRpm2) * 24.0
                                : cooling1 * 0.5;

    const double targetCpu = ambientC_ + 16.0 + (cpuLoadPct_ * 0.58) - cooling1;
    const double targetGpu = ambientC_ + 14.0 + (gpuLoadPct_ * 0.50) - cooling2;

    cpuTempC_ += (targetCpu - cpuTempC_) * 0.35;
    gpuTempC_ += (targetGpu - gpuTempC_) * 0.35;

    const int cpuInt = std::clamp(static_cast<int>(std::round(cpuTempC_)), 20, 105);
    const int gpuInt = std::clamp(static_cast<int>(std::round(gpuTempC_)), 20, 102);

    outState.fan1Ctrl = fan1Ctrl_;
    outState.fan2Ctrl = (profile_.fanCount >= 2) ? fan2Ctrl_ : fan1Ctrl_;
    outState.fan1Rpm = fan1Rpm;
    outState.fan2Rpm = fan2Rpm;
    outState.rawSensors = {
        cpuInt,
        std::max(28, cpuInt - 14),
        std::max(30, (cpuInt + gpuInt) / 2 - 10),
        gpuInt,
        1, // classic phantom no5 sensor on 0x7C
        0,
        std::max(26, ambientC_ + 8),
        0,
        std::max(30, cpuInt - 18),
        std::max(32, cpuInt - 16),
        std::max(34, (cpuInt + gpuInt) / 2 - 8),
        0
    };
    outState.valid = true;
    return true;
}

bool VirtualEcTransport::WriteFanLevel(int fanIndex, int level) {
    if (!IsWritableFanLevel(level)) {
        return false;
    }
    const uint8_t target = static_cast<uint8_t>(level);
    if (fanIndex == 0 || !profile_.independentDualFanControl) {
        fan1Ctrl_ = target;
        if (!profile_.independentDualFanControl) {
            fan2Ctrl_ = target;
        }
    } else {
        fan2Ctrl_ = target;
    }
    return true;
}

bool VirtualEcTransport::RestoreBiosControl(int fanCount) {
    bool ok = WriteFanLevel(0, 0x80);
    if (fanCount >= 2 && profile_.fanCount >= 2) {
        ok = WriteFanLevel(1, 0x80) && ok;
    }
    return ok;
}

bool VirtualEcTransport::ToggleBluetooth(bool /*edr*/) {
    btEnabled_ = !btEnabled_;
    return btEnabled_;
}

} // namespace tpfan
