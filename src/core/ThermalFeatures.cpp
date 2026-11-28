#include "ThermalFeatures.hpp"
#include "EcMemoryMap.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>
#include <utility>

namespace tpfan {

namespace {

std::string LowerAscii(std::string s) {
    std::ranges::transform(s, s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

std::string TrimAscii(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

} // namespace

int StepTemperatureSmoothing(
    SmoothingState& state,
    int rawTempC,
    double alpha,
    int rampUpDwellSec,
    int cycleSec,
    int criticalTempC) {
    if (rawTempC <= 0) {
        return 0;
    }

    // Safety invariant: critical thermal excursion immediately bypasses smoothing & dwell.
    if (criticalTempC > 0 && rawTempC >= criticalTempC) {
        state.emaTempC = static_cast<double>(rawTempC);
        state.initialized = true;
        state.pendingHigherTempC = 0;
        state.dwellElapsedSec = 0;
        return rawTempC;
    }

    const bool wasInitialized = state.initialized;
    const double clampedAlpha = std::clamp(alpha, 0.1, 1.0);
    if (!state.initialized || clampedAlpha >= 0.999) {
        state.emaTempC = static_cast<double>(rawTempC);
        state.initialized = true;
    } else {
        state.emaTempC = clampedAlpha * static_cast<double>(rawTempC) +
                         (1.0 - clampedAlpha) * state.emaTempC;
    }

    const int candidate = static_cast<int>(std::round(state.emaTempC));
    if (!wasInitialized || rampUpDwellSec <= 0) {
        state.pendingHigherTempC = candidate;
        state.dwellElapsedSec = 0;
        return candidate;
    }

    if (candidate > state.pendingHigherTempC) {
        state.dwellElapsedSec += std::max(1, cycleSec);
        if (state.dwellElapsedSec >= rampUpDwellSec) {
            state.pendingHigherTempC = candidate;
            state.dwellElapsedSec = 0;
        }
    } else {
        state.pendingHigherTempC = candidate;
        state.dwellElapsedSec = 0;
    }

    return state.pendingHigherTempC;
}

// Calibration sweeps discrete stops: 0, 1..7, 64 (9 stops; BIOS 128 excluded from curve table).
static constexpr std::array<int, 9> kCalibrationStops = {0, 1, 2, 3, 4, 5, 6, 7, 64};

void FanCalibrator::Start(bool fan2Active) {
    phase_ = Phase::Stepping;
    fan2Active_ = fan2Active;
    stepIndex_ = 0;
    stepElapsedMs_ = 0;
    rpm1_.fill(0);
    rpm2_.fill(0);
    statusMessage_ = "Calibrating Fan stop L0 (settling 3s)...";
}

void FanCalibrator::Abort(const std::string& reason) {
    phase_ = Phase::Aborted;
    statusMessage_ = reason;
}

int FanCalibrator::CurrentStopValue() const noexcept {
    if (stepIndex_ < kCalibrationStops.size()) {
        return kCalibrationStops[stepIndex_];
    }
    return 128;
}

int FanCalibrator::ProgressPct() const noexcept {
    if (phase_ == Phase::Done) return 100;
    if (phase_ == Phase::Idle || phase_ == Phase::Aborted) return 0;
    return static_cast<int>((stepIndex_ * 100) / kCalibrationStops.size());
}

int FanCalibrator::Tick(
    int elapsedMs,
    bool telemetryValid,
    bool cpuValid,
    bool overheatAlert,
    int fan1Rpm,
    int fan2Rpm) {
    if (!IsActive()) return -1;

    if (!telemetryValid || !cpuValid || overheatAlert) {
        Abort(overheatAlert
            ? "Calibration aborted: critical thermal threshold reached; restoring BIOS 0x80."
            : "Calibration aborted: telemetry or CPU temperature unavailable; restoring BIOS 0x80.");
        return 128;
    }

    stepElapsedMs_ += std::max(100, elapsedMs);
    if (stepElapsedMs_ < 2500) {
        phase_ = Phase::Settling;
        return CurrentStopValue();
    }

    const int stop = CurrentStopValue();
    const int arrIdx = FindFanStopArrayIndex(stop);
    if (arrIdx >= 0 && arrIdx < 10) {
        rpm1_[static_cast<size_t>(arrIdx)] = std::max(0, fan1Rpm);
        rpm2_[static_cast<size_t>(arrIdx)] = fan2Active_ ? std::max(0, fan2Rpm) : 0;
    }

    stepIndex_++;
    stepElapsedMs_ = 0;
    if (stepIndex_ >= kCalibrationStops.size()) {
        phase_ = Phase::Done;
        statusMessage_ = "Auto-calibration complete across all 9 discrete fan stops.";
        return -1;
    }

    phase_ = Phase::Stepping;
    statusMessage_ = "Calibrating " + FormatFanStopLabel(CurrentStopValue()) + " (settling 3s)...";
    return CurrentStopValue();
}

int FindFanStopArrayIndex(int level) noexcept {
    for (size_t i = 0; i < kDiscreteFanStops.size(); ++i) {
        if (kDiscreteFanStops[i] == level) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::string EvaluateFanDrift(
    int level,
    int measuredRpm,
    const std::array<int, 10>& calibratedRpm,
    int warnPct) {
    if (level <= 0 || level == 128 || !IsWritableFanLevel(level)) {
        return {};
    }
    const int idx = FindFanStopArrayIndex(level);
    if (idx < 0 || idx >= 10) return {};
    const int baseline = calibratedRpm[static_cast<size_t>(idx)];
    if (baseline < 600) return {};

    const int clampedPct = std::clamp(warnPct, 5, 60);
    const int minExpected = (baseline * (100 - clampedPct)) / 100;
    if (measuredRpm < minExpected) {
        const int deficitPct = ((baseline - measuredRpm) * 100) / baseline;
        return "FAN DRIFT (" + FormatFanStopLabel(level) + "): " +
               std::to_string(measuredRpm) + " RPM vs " + std::to_string(baseline) +
               " baseline (-" + std::to_string(deficitPct) + "%) — check dust/bearing";
    }
    return {};
}

std::vector<ProcessRule> ParseProcessRules(const std::vector<std::string>& rawRules) {
    std::vector<ProcessRule> out;
    for (const auto& raw : rawRules) {
        const size_t sep = raw.find('|');
        if (sep == std::string::npos) continue;
        std::string exe = LowerAscii(TrimAscii(raw.substr(0, sep)));
        std::string action = LowerAscii(TrimAscii(raw.substr(sep + 1)));
        if (exe.empty() || action.empty()) continue;
        if (action == "whisper" || action == "balanced" || action == "performance" ||
            action == "bios" || action == "smart" || action == "manual") {
            out.push_back({std::move(exe), std::move(action)});
        }
    }
    return out;
}

std::string EvaluateMatchedProcessRule(
    const std::vector<ProcessRule>& rules,
    const std::vector<std::string>& runningExeNamesLower) {
    for (const auto& rule : rules) {
        for (const auto& proc : runningExeNamesLower) {
            if (proc == rule.exeNameLower) {
                return rule.targetAction;
            }
        }
    }
    return {};
}

ParsedHotkey ParseHotkeySpec(const std::string& spec) {
    ParsedHotkey out;
    std::stringstream ss(spec);
    std::string tok;
    while (std::getline(ss, tok, '+')) {
        const std::string lower = LowerAscii(TrimAscii(tok));
        if (lower.empty()) continue;
        if (lower == "ctrl" || lower == "control") out.ctrl = true;
        else if (lower == "alt" || lower == "menu") out.alt = true;
        else if (lower == "shift") out.shift = true;
        else if (lower == "win" || lower == "super") out.win = true;
        else if (lower.size() == 1 && lower[0] >= 'a' && lower[0] <= 'z') {
            out.vkCode = static_cast<unsigned int>('A' + (lower[0] - 'a'));
        } else if (lower.size() == 1 && lower[0] >= '0' && lower[0] <= '9') {
            out.vkCode = static_cast<unsigned int>(lower[0]);
        } else if (lower.size() >= 2 && lower[0] == 'f') {
            int fn = 0;
            bool digits = true;
            for (size_t i = 1; i < lower.size(); ++i) {
                if (!std::isdigit(static_cast<unsigned char>(lower[i]))) {
                    digits = false;
                    break;
                }
                fn = fn * 10 + (lower[i] - '0');
            }
            if (digits && fn >= 1 && fn <= 24) {
                out.vkCode = static_cast<unsigned int>(0x70 + (fn - 1)); // VK_F1..VK_F24
            }
        }
    }
    out.valid = (out.vkCode != 0) && (out.ctrl || out.alt || out.shift || out.win);
    return out;
}

} // namespace tpfan
