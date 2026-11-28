#pragma once

#include "Types.hpp"

#include <array>
#include <string>
#include <vector>

namespace tpfan {

// ============================================================================
// W8.1: Anti-Yoyo Temperature Smoothing DSP & Dwell State
// ============================================================================
struct SmoothingState {
    double emaTempC = 0.0;
    bool initialized = false;
    int pendingHigherTempC = 0;
    int dwellElapsedSec = 0;
};

// Computes smoothed control temperature using EMA (alpha in [0.1, 1.0]) and
// rising-edge dwell gating. Critical raw temperature (rawTempC >= criticalTempC)
// ALWAYS bypasses smoothing immediately so S3/emergency safety never lags.
[[nodiscard]] int StepTemperatureSmoothing(
    SmoothingState& state,
    int rawTempC,
    double alpha,
    int rampUpDwellSec,
    int cycleSec,
    int criticalTempC);

// ============================================================================
// W8.2: Auto Fan Calibration State Machine (Hardware S1-S8 Gated by Caller)
// ============================================================================
class FanCalibrator {
public:
    enum class Phase { Idle, Stepping, Settling, Done, Aborted };

    void Start(bool fan2Active);
    void Abort(const std::string& reason);

    // Advances calibration using current settled cycle telemetry.
    // Returns desired discrete stop to hold this cycle, or -1 if finished/idle.
    int Tick(
        int elapsedMs,
        bool telemetryValid,
        bool cpuValid,
        bool overheatAlert,
        int fan1Rpm,
        int fan2Rpm);

    Phase CurrentPhase() const noexcept { return phase_; }
    bool IsActive() const noexcept { return phase_ == Phase::Stepping || phase_ == Phase::Settling; }
    int ProgressPct() const noexcept;
    int CurrentStopValue() const noexcept;
    const std::array<int, 10>& ResultsFan1() const noexcept { return rpm1_; }
    const std::array<int, 10>& ResultsFan2() const noexcept { return rpm2_; }
    const std::string& StatusMessage() const noexcept { return statusMessage_; }

private:
    Phase phase_ = Phase::Idle;
    bool fan2Active_ = false;
    size_t stepIndex_ = 0;
    int stepElapsedMs_ = 0;
    std::array<int, 10> rpm1_{};
    std::array<int, 10> rpm2_{};
    std::string statusMessage_;
};

// ============================================================================
// W8.3: Fan Health Drift Monitor
// ============================================================================
[[nodiscard]] int FindFanStopArrayIndex(int level) noexcept;

// Checks whether measured RPM deviates more than warnPct% below calibrated baseline
// for an active steady stop (1..7 or 64). Returns empty string when healthy.
[[nodiscard]] std::string EvaluateFanDrift(
    int level,
    int measuredRpm,
    const std::array<int, 10>& calibratedRpm,
    int warnPct);

// ============================================================================
// W9.1: Per-App Auto Profile Switching Rules
// ============================================================================
struct ProcessRule {
    std::string exeNameLower;   // e.g., "blender.exe"
    std::string targetAction;   // "whisper", "balanced", "performance", "bios", "smart", "manual"
};

[[nodiscard]] std::vector<ProcessRule> ParseProcessRules(const std::vector<std::string>& rawRules);
[[nodiscard]] std::string EvaluateMatchedProcessRule(
    const std::vector<ProcessRule>& rules,
    const std::vector<std::string>& runningExeNamesLower);

// ============================================================================
// W11.1: Global Hotkey String Parser (Platform-Neutral)
// ============================================================================
struct ParsedHotkey {
    bool valid = false;
    bool ctrl = false;
    bool alt = false;
    bool shift = false;
    bool win = false;
    unsigned int vkCode = 0;
};

[[nodiscard]] ParsedHotkey ParseHotkeySpec(const std::string& spec);

} // namespace tpfan
