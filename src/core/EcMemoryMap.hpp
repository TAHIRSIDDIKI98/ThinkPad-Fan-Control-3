#pragma once

#include "Types.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

namespace tpfan {

// Discrete EC fan level stops supported by ThinkPad EC register 0x2F:
// 0..7 = PWM steps, 64 = Disengaged/Full, 128 (0x80) = BIOS firmware control
inline constexpr std::array<int, 10> kDiscreteFanStops = {0, 1, 2, 3, 4, 5, 6, 7, 64, 128};

// S1 allowlist: only these 10 values may ever be written to ThinkPad EC fan control.
[[nodiscard]] constexpr bool IsWritableFanLevel(int level) noexcept {
    return (level >= 0 && level <= 7) || level == 64 || level == 128;
}

[[nodiscard]] EcMemoryMap GetMemoryMapForProfile(const ThinkPadModelProfile& profile);

[[nodiscard]] constexpr int DecodeTachometerRpm(
    uint8_t lowByte,
    uint8_t highByte,
    int lastValidRpm,
    int glitchThreshold = 0x3FFF) noexcept {
    const int rpm = (static_cast<int>(highByte) << 8) | static_cast<int>(lowByte);
    if (rpm == 0xFFFF || rpm > glitchThreshold) {
        return std::max(0, lastValidRpm);
    }
    return rpm;
}

[[nodiscard]] constexpr int SnapToDiscreteFanStop(int rawLevel) noexcept {
    if (rawLevel >= 96) return 128;
    if (rawLevel >= 32) return 64;
    return std::clamp(rawLevel, 0, 7);
}

[[nodiscard]] constexpr int StepDiscreteFanStop(int currentLevel, int delta) noexcept {
    const int snapped = SnapToDiscreteFanStop(currentLevel);
    size_t idx = 0;
    for (size_t i = 0; i < kDiscreteFanStops.size(); ++i) {
        if (kDiscreteFanStops[i] == snapped) {
            idx = i;
            break;
        }
    }
    const int nextIdx = std::clamp(static_cast<int>(idx) + delta, 0, static_cast<int>(kDiscreteFanStops.size()) - 1);
    return kDiscreteFanStops[static_cast<size_t>(nextIdx)];
}

[[nodiscard]] std::string FormatFanStopLabel(int level);

} // namespace tpfan
